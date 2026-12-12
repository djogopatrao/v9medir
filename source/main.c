// V9MEDIR: medidas do V9990 no turbo R. Programa do MSX-DOS 2.
//
// Grava os resultados em V9MEDIR.TXT (ou no primeiro V9MEDnn.TXT livre, se
// ele já existir) e os mostra no console. Grupos:
//   1. Gravações da CPU na VRAM (P#0): bytes perdidos e taxa, no R800 e no
//      Z80, dentro da imagem e no retraço, sem carga, com 125 sprites e com
//      125 sprites mais o blitter, com OUTI seguidos e com o padrão de
//      laço de tiles de um jogo (sem espera, 2 NOP, 2 e 4 EX (SP),HL depois
//      de cada OUT).
//   2. BMLL com o byte baixo da contagem igual a 0: bytes gravados além do
//      destino, por metade da VRAM, e o tempo.
//   3. Tempo do blitter (LMMM, LMMV, BMLL) com a imagem desligada, dentro
//      da imagem e no retraço, com e sem sprites.
//   4. Paleta: última linha em que a interrupção de linha dispara, e o
//      chuvisco da gravação da paleta em cada momento do quadro (perguntado
//      ao usuário com S/N).
//   5. Teste dos 512 KiB da VRAM: cada byte gravado e lido de volta com
//      0x00, 0xFF, 0x55, 0xAA, um padrão que depende do endereço e o
//      complemento dele, e a retenção (o padrão do endereço lido de novo
//      depois de 10 s com a imagem ligada).
//
// Argumentos (opcionais) substituem as perguntas digitadas no início:
//   V9MEDIR /M:modelo /C:cartucho /D:AAAA-MM-DD HH:MM
// /V roda só o grupo 5, em rodadas seguidas até segurar o espaço (para
// deixar a máquina esquentar testando).
// O valor vai até o próximo " /" ou o fim (o MSX-DOS 2 tira as aspas da
// linha de comando, então um valor não pode conter " /").
// /D sem valor aceita o relógio do MSX. /? mostra a ajuda.
//
// O tempo vem do temporizador do sistema do turbo R (portas E6h/E7h, 3,911 µs
// por passo). O programa não confia na versão da BIOS: confere se o contador
// anda no ritmo certo durante 4 quadros do V9990, e assim usa o temporizador
// também em máquinas que o imitam (como alguns firmwares do SM-X). As medidas rodam com as interrupções da CPU desligadas e as do
// V9990 desligadas; a sincronia com o feixe é feita lendo P#5 (VR) e P#6 (HI).
#include "msxgl.h"
#include "v9990.h"
#include "version.h"   // gerado pelo build.sh: V9MEDIR_VERSION

#define P_VRAM      0x60
#define P_PALETTE   0x61
#define P_REG_DATA  0x63
#define P_REG_SEL   0x64
#define P_STATUS    0x65
#define P_INT_FLAG  0x66

#define OP_LMMV     0x20
#define OP_LMMM     0x40
#define OP_BMLL     0xA0

#define R8_BASE     0x02
#define R8_DISP     0x80
#define R8_SPD      0x40

// Área das gravações da CPU (grupo 1): metade baixa, longe das tabelas.
#define WRITE_ADDR  0x20000
#define WRITE_MAX   1024
// BMLL (grupos 2 e 3): origem e destino em endereços físicos da metade baixa;
// a metade alta fica 0x40000 acima. O endereço do BMLL é o dobro.
#define BMLL_SRC    0x30000
#define BMLL_DST    0x31000
#define BMLL_WINDOW 1024
#define SRC_BYTE    0x3C
#define MARK_BYTE   0xA5

// Variáveis lidas pelas rotinas em assembly.
const u8* g_src;
u8 g_chunks;    // blocos de 256 bytes (rotinas do laço do jogo)
u8 g_blocks;    // blocos de 16 bytes (OUTI)
u8 g_port;
u8 g_opcode;
u16 g_ticks;
// Nome do arquivo de resultados. Fica antes de g_txt para não cair na página 1
// (4000h–7FFFh): o Nextor trava com buffers do DOS ali (ver FileWrite).
static c8 g_name[13];
// Linha de comando (copiada de 0080h no início) e os valores dos argumentos,
// apontando para dentro dela; 0 = não informado.
static c8 g_args[128];
static c8* g_opt_model;
static c8* g_opt_card;
static c8* g_opt_date;
static bool g_opt_date_set;
static bool g_opt_vram;   // /V: só o teste da VRAM, em rodadas

static u8 g_buf[WRITE_MAX];
static u8 g_back[BMLL_WINDOW];
static u8 g_pal[192];
c8 g_txt[16384];
u16 g_txt_len;
static bool g_turbo_r;   // troca de CPU (R800/Z80) pela BIOS
static bool g_timer;     // temporizador E6h/E7h no ritmo de 3,911 µs
static bool g_v9_ready;   // texto do V9990 pronto (depois de Setup())

//=============================================================================
// Assembly
//=============================================================================

// Temporizador do turbo R: gravar em E6h zera; E6h é o byte baixo e E7h o
// alto. A leitura repete se o byte alto mudou no meio.
static void TimerReset(void) __naked
{
    __asm
    out  (0xE6), a
    ret
    __endasm;
}

static u16 TimerRead(void) __naked
{
    __asm
00001$:
    in   a, (0xE7)
    ld   d, a
    in   a, (0xE6)
    ld   e, a
    in   a, (0xE7)
    cp   a, d
    jr   nz, 00001$
    ret
    __endasm;
}

// Espera a subida de VR (início do retraço vertical, IL 212).
static void SyncVR(void) __naked
{
    __asm
00001$:
    in   a, (P_STATUS)
    and  a, #0x40
    jr   nz, 00001$
00002$:
    in   a, (P_STATUS)
    and  a, #0x40
    jr   z, 00002$
    ret
    __endasm;
}

// Espera o flag da interrupção de linha (R#10–11 já gravados), com a
// interrupção desabilitada em R#9: o flag de P#6 sobe assim mesmo.
static void SyncLine(void) __naked
{
    __asm
    ld   a, #0x02
    out  (P_INT_FLAG), a
00001$:
    in   a, (P_INT_FLAG)
    and  a, #0x02
    jr   z, 00001$
    ret
    __endasm;
}

// OUTI seguidos, 16 por volta, na porta g_port.
static void BurstOUTI(void) __naked
{
    __asm
    ld   hl, (_g_src)
    ld   a, (_g_port)
    ld   c, a
    ld   a, (_g_blocks)
    ld   e, a
00001$:
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    outi
    dec  e
    jr   nz, 00001$
    ret
    __endasm;
}

// O laço que grava os nomes dos tiles num jogo real, sem e com esperas.
static void BurstGame0(void) __naked
{
    __asm
    ld   hl, (_g_src)
    ld   a, (_g_chunks)
    ld   e, a
00001$:
    ld   b, #128
00002$:
    ld   a, (hl)
    out  (P_VRAM), a
    inc  hl
    ld   a, (hl)
    out  (P_VRAM), a
    inc  hl
    djnz 00002$
    dec  e
    jr   nz, 00001$
    ret
    __endasm;
}

static void BurstGame1(void) __naked
{
    __asm
    ld   hl, (_g_src)
    ld   a, (_g_chunks)
    ld   e, a
00001$:
    ld   b, #128
00002$:
    ld   a, (hl)
    out  (P_VRAM), a
    nop
    nop
    inc  hl
    ld   a, (hl)
    out  (P_VRAM), a
    nop
    nop
    inc  hl
    djnz 00002$
    dec  e
    jr   nz, 00001$
    ret
    __endasm;
}

static void BurstGame2(void) __naked
{
    __asm
    ld   hl, (_g_src)
    ld   a, (_g_chunks)
    ld   e, a
00001$:
    ld   b, #128
00002$:
    ld   a, (hl)
    out  (P_VRAM), a
    ex   (sp), hl
    ex   (sp), hl
    inc  hl
    ld   a, (hl)
    out  (P_VRAM), a
    ex   (sp), hl
    ex   (sp), hl
    inc  hl
    djnz 00002$
    dec  e
    jr   nz, 00001$
    ret
    __endasm;
}

static void BurstGame4(void) __naked
{
    __asm
    ld   hl, (_g_src)
    ld   a, (_g_chunks)
    ld   e, a
00001$:
    ld   b, #128
00002$:
    ld   a, (hl)
    out  (P_VRAM), a
    ex   (sp), hl
    ex   (sp), hl
    ex   (sp), hl
    ex   (sp), hl
    inc  hl
    ld   a, (hl)
    out  (P_VRAM), a
    ex   (sp), hl
    ex   (sp), hl
    ex   (sp), hl
    ex   (sp), hl
    inc  hl
    djnz 00002$
    dec  e
    jr   nz, 00001$
    ret
    __endasm;
}

// Lança o comando g_opcode com o temporizador zerado e espera CE descer;
// o tempo fica em g_ticks.
static void TimedCommand(void) __naked
{
    __asm
    ld   a, #52
    out  (P_REG_SEL), a
    ld   a, (_g_opcode)
    out  (0xE6), a
    out  (P_REG_DATA), a
00001$:
    in   a, (P_STATUS)
    rrca
    jr   c, 00001$
    call _TimerRead
    ld   (_g_ticks), de
    ret
    __endasm;
}

static void WaitCommand(void) __naked
{
    __asm
00001$:
    in   a, (P_STATUS)
    rrca
    jr   c, 00001$
    ret
    __endasm;
}

// CHGCPU (0180h) e GETCPU (0183h) pela BIOS, com CALSLT.
static void SetCpu(u8 mode) __naked
{
    mode;
    __asm
    push ix
    ld   iy, (0xFCC0)
    ld   ix, #0x0180
    call 0x001C
    pop  ix
    ei
    ret
    __endasm;
}

static u8 GetCpu(void) __naked
{
    __asm
    push ix
    ld   iy, (0xFCC0)
    ld   ix, #0x0183
    call 0x001C
    pop  ix
    ei
    ret
    __endasm;
}

// MSXVER (002Dh) da ROM principal, com RDSLT.
static u8 MsxVersion(void) __naked
{
    __asm
    ld   a, (0xFCC1)
    ld   hl, #0x002D
    call 0x000C
    ei
    ret
    __endasm;
}

static void PutConsole(c8 c) __naked
{
    c;
    __asm
    push ix
    ld   e, a
    ld   c, #0x02
    call 0x0005
    pop  ix
    ret
    __endasm;
}

// Linha da matriz do teclado (0 = apertada).
static u8 KeyRow(u8 row) __naked
{
    row;
    __asm
    ld   b, a
    in   a, (0xAA)
    and  a, #0xF0
    or   a, b
    out  (0xAA), a
    in   a, (0xA9)
    ret
    __endasm;
}


// Byte da ROM principal, com RDSLT.
u16 g_rom_addr;
static u8 RomByte(void) __naked
{
    __asm
    push ix
    ld   a, (0xFCC1)
    ld   hl, (_g_rom_addr)
    call 0x000C
    pop  ix
    ei
    ret
    __endasm;
}

// Data e hora do MSX-DOS 2 (_GDATE 2Ah, _GTIME 2Ch).
u16 g_year;
u8 g_month, g_day, g_hour, g_minute, g_second;
static void ReadClock(void) __naked
{
    __asm
    push ix
    ld   c, #0x2A
    call 0x0005
    ld   (_g_year), hl
    ld   a, d
    ld   (_g_month), a
    ld   a, e
    ld   (_g_day), a
    ld   c, #0x2C
    call 0x0005
    ld   a, h
    ld   (_g_hour), a
    ld   a, l
    ld   (_g_minute), a
    ld   a, d
    ld   (_g_second), a
    pop  ix
    ret
    __endasm;
}

// Linha digitada (_BUFIN 0Ah): g_line[0] = máximo, [1] = tamanho, depois o
// texto.
u8 g_line[2 + 40];
static void ReadLine(void) __naked
{
    __asm
    push ix
    ld   a, #40
    ld   (_g_line), a
    xor  a, a
    ld   (_g_line + 1), a
    ld   de, #_g_line
    ld   c, #0x0A
    call 0x0005
    pop  ix
    ret
    __endasm;
}

// Voltas de 35 ciclos (com a espera do M1) em 8 quadros do V9990, cada
// metade do quadro contada num laço igual. Devolve as voltas em DE.
static u16 CountLoops(void) __naked
{
    __asm
    di
    ld   b, #0x40
    ld   c, #9
    ld   de, #0
    ; Sincronia: espera a subida de VR.
00001$:
    in   a, (P_STATUS)
    and  a, b
    jp   nz, 00001$
00002$:
    in   a, (P_STATUS)
    and  a, b
    jp   z, 00002$
    ld   de, #0
    dec  c
00003$:
    inc  de
    in   a, (P_STATUS)
    and  a, b
    jp   nz, 00003$
00004$:
    inc  de
    in   a, (P_STATUS)
    and  a, b
    jp   z, 00004$
    dec  c
    jp   nz, 00003$
    ei
    ret
    __endasm;
}

// KILBUF (0156h) pela BIOS: esvazia o buffer do teclado (o espaço segurado
// para parar o grupo 5 com as interrupções ligadas).
static void KillBuffer(void) __naked
{
    __asm
    push ix
    ld   iy, (0xFCC0)
    ld   ix, #0x0156
    call 0x001C
    pop  ix
    ei
    ret
    __endasm;
}

//=============================================================================
// Texto
//=============================================================================

static void PutC(c8 c)
{
    if (g_txt_len < sizeof(g_txt))
        g_txt[g_txt_len++] = c;
    if (c == '\n')
        PutConsole('\r');
    PutConsole(c);
}

static void PutS(const c8* s)
{
    while (*s)
        PutC(*s++);
}

static void PutU(u32 value)
{
    c8 digits[11];
    u8 n = 0;
    do
    {
        digits[n++] = '0' + (u8)(value % 10);
        value /= 10;
    } while (value);
    while (n)
        PutC(digits[--n]);
}

static void PutHex(u32 value, u8 width)
{
    while (width)
    {
        --width;
        const u8 nibble = (u8)(value >> (width * 4)) & 15;
        PutC(nibble < 10 ? '0' + nibble : 'A' + nibble - 10);
    }
}

// Passos do temporizador em µs.
static u32 Micro(u16 ticks)
{
    return (u32)ticks * 3911 / 1000;
}

// Arquivo pelo MSX-DOS 2 (_OPEN 43h, _CREATE 44h, _WRITE 49h, _CLOSE 45h),
// salvando o IX, que o SDCC exige preservado e o DOS pode destruir.
// O nome é escolhido no início por ChooseName(): V9MEDIR.TXT ou, se ele já
// existir, o primeiro livre entre V9MED02.TXT e V9MED99.TXT.
static u8 g_handle;

// 1 se g_name já existe (abre só para leitura e fecha logo).
static u8 FileExists(void) __naked
{
    __asm
    push ix
    ld   de, #_g_name
    ld   a, #1
    ld   c, #0x43
    call 0x0005
    pop  ix
    or   a, a
    jr   nz, 00001$
    push ix
    ld   c, #0x45
    call 0x0005
    pop  ix
    ld   a, #1
    ret
00001$:
    xor  a, a
    ret
    __endasm;
}

static void ChooseName(void)
{
    static const c8 FIRST[] = "V9MEDIR.TXT";
    static const c8 NEXT[] = "V9MED00.TXT";
    for (u8 i = 0; i < sizeof(FIRST); ++i)
        g_name[i] = FIRST[i];
    for (u8 n = 2; n < 100 && FileExists(); ++n)
    {
        for (u8 i = 0; i < sizeof(NEXT); ++i)
            g_name[i] = NEXT[i];
        g_name[5] = '0' + n / 10;
        g_name[6] = '0' + n % 10;
    }
}

static u8 FileCreate(void) __naked
{
    __asm
    push ix
    ld   de, #_g_name
    xor  a, a
    ld   b, a
    ld   c, #0x44
    call 0x0005
    pop  ix
    ld   c, a
    ld   a, b
    ld   (_g_handle), a
    ld   a, c
    ret
    __endasm;
}

// _WRITE (49h) de g_wr_len bytes a partir de g_wr_ptr.
const u8* g_wr_ptr;
u16 g_wr_len;
static void FileWriteChunk(void) __naked
{
    __asm
    push ix
    ld   a, (_g_handle)
    ld   b, a
    ld   de, (_g_wr_ptr)
    ld   hl, (_g_wr_len)
    ld   c, #0x49
    call 0x0005
    pop  ix
    ret
    __endasm;
}

static void FileClose(void) __naked
{
    __asm
    push ix
    ld   a, (_g_handle)
    ld   b, a
    ld   c, #0x45
    call 0x0005
    pop  ix
    ret
    __endasm;
}

// Grava g_txt em pedaços de 256 bytes copiados para a pilha (página 3): o
// buffer fica em 3000h–7000h e cruza a página 1, onde o Nextor põe a ROM da
// interface durante o acesso ao disco. Gravar direto de lá travava o MSX.
static void FileWrite(void)
{
    u8 chunk[256];
    for (u16 done = 0; done < g_txt_len; )
    {
        u16 n = g_txt_len - done;
        if (n > sizeof(chunk))
            n = sizeof(chunk);
        for (u16 i = 0; i < n; ++i)
            chunk[i] = (u8)g_txt[done + i];
        g_wr_ptr = chunk;
        g_wr_len = n;
        FileWriteChunk();
        done += n;
    }
    FileClose();
}

static bool g_save_error;
static void V9Status(const c8* str);

static void SaveFile(void)
{
    c8 status[32];
    static const c8 SAVING[] = "Gravando ";
    u8 k = 0;
    for (u8 i = 0; SAVING[i]; ++i)
        status[k++] = SAVING[i];
    for (u8 i = 0; g_name[i]; ++i)
        status[k++] = g_name[i];
    status[k++] = '.';
    status[k++] = '.';
    status[k++] = '.';
    status[k] = 0;
    V9Status(status);
    if (FileCreate())
    {
        PutS("ERRO: nao consegui criar o arquivo\n");
        g_save_error = TRUE;
        return;
    }
    FileWrite();
    V9Status("");
}

//=============================================================================
// V9990
//=============================================================================

// Registrador do V9990 sem mudar o estado das interrupções: com DI durante a
// gravação, mas sem religar (EI) se elas já estavam desligadas, como dentro
// das medidas. LD A,I copia o IFF2 para o flag P/V.
static void Reg(u8 reg, u8 value) __naked
{
    reg; value;
    __asm
    ld   e, a
    ld   a, i
    di
    ld   a, e
    out  (P_REG_SEL), a
    ld   a, l
    out  (P_REG_DATA), a
    ret  po
    ei
    ret
    __endasm;
}

static void SetR8(bool display, bool sprites)
{
    Reg(8, R8_BASE | (display ? R8_DISP : 0) | (sprites ? 0 : R8_SPD));
}

static void SetLine(u16 line)
{
    Reg(10, (u8)line);
    Reg(11, (u8)(line >> 8) & 0x03);
}

// As mudanças de R#8 valem a partir do quadro seguinte: espera um quadro
// inteiro depois de gravá-lo.
static void Settle(void)
{
    SyncVR();
    SyncVR();
}

static void WritePalette(void)
{
    Reg(14, 0);
    g_src = g_pal;
    g_port = P_PALETTE;
    g_blocks = 12;
    BurstOUTI();
}

// Fonte da ROM do MSX (CGTABL em 0004h), caracteres 20h–7Fh, nos padrões
// 1–96 da camada B, na cor 2 (branco). O padrão 0 continua vazio.
#define V9_TEXT_ROW0 18
#define V9_TEXT_ROWS 8
static void PutConsoleS(const c8* str);

static void MakeFont(void)
{
    g_rom_addr = 0x0004;
    u16 font = RomByte();
    g_rom_addr = 0x0005;
    font |= (u16)RomByte() << 8;
    for (u8 c = 0; c < 96; ++c)
    {
        const u8 n = c + 1;
        for (u8 row = 0; row < 8; ++row)
        {
            g_rom_addr = font + 0x100 + c * 8 + row;
            u8 bits = RomByte();
            V9_SetWriteAddress(V9_P1_PGT_B + (u32)(n >> 5) * 1024 + (n & 31) * 4 + row * 128);
            for (u8 k = 0; k < 4; ++k)
            {
                V9_SetPort(P_VRAM, ((bits & 0x80) ? 0x20 : 0) | ((bits & 0x40) ? 0x02 : 0));
                bits <<= 2;
            }
        }
    }
}

static void Setup(void)
{
    V9_SetPort(0x6F, 0);
    V9_SetScreenMode(V9_MODE_P1);
    V9_SetInterrupt(V9_INT_NONE);
    SetR8(FALSE, TRUE);
    V9_SetWriteAddress(0);
    for (u8 i = 0; i < 16; ++i)
        V9_FillVRAM_CurrentAddr(0, 0x8000);
    // Preto, azul (fundo e borda) e branco no resto.
    for (u8 i = 0; i < 192; ++i)
        g_pal[i] = i < 3 ? 0 : 31;
    g_pal[3] = 0;
    g_pal[4] = 0;
    g_pal[5] = 20;
    WritePalette();
    Reg(15, 1);
    Reg(13, 0);
    V9_SetSpritePatternAddr(V9_P1_SGT_08000);
    // Padrão 0 dos sprites (0x08000, linhas de 128 bytes) na cor 2.
    for (u8 y = 0; y < 16; ++y)
    {
        V9_SetWriteAddress(0x08000 + (u32)y * 128);
        V9_FillVRAM_CurrentAddr(0x22, 8);
    }
    // 125 sprites, 16 por linha nas linhas 8–135 (13 na última faixa).
    V9_SetWriteAddress(V9_P1_SPAT);
    for (u8 i = 0; i < 125; ++i)
    {
        V9_SetPort(P_VRAM, 8 + (i >> 4) * 16);
        V9_SetPort(P_VRAM, 0);
        V9_SetPort(P_VRAM, (i & 15) * 16);
        V9_SetPort(P_VRAM, 0);
    }
    for (u8 i = 0; i < 12; ++i)
        V9_SetPort(P_VRAM, 0xD8);
    MakeFont();
    EnableInterrupt();
    g_v9_ready = TRUE;
}

//=============================================================================
// Mensagens na imagem do V9990 (nem sempre há um segundo monitor)
//=============================================================================

// Linha de texto na camada B, abaixo dos sprites (linhas 144–207 da imagem);
// a última linha fica para V9Status().
// O texto também vai para o console do MSX, mas não para o arquivo.
static u8 g_v9_row;

static void V9Clear(void)
{
    for (u8 row = 0; row < V9_TEXT_ROWS; ++row)
    {
        V9_SetWriteAddress(V9_P1_PNT_B + (u32)(V9_TEXT_ROW0 + row) * 128);
        V9_FillVRAM_CurrentAddr(0, 64);
    }
    EnableInterrupt();
    g_v9_row = 0;
    PutConsoleS("\n");
}

static void V9Line(const c8* str)
{
    PutConsoleS(str);
    PutConsoleS("\n");
    if (g_v9_row >= V9_TEXT_ROWS)
        return;
    V9_SetWriteAddress(V9_P1_PNT_B + (u32)(V9_TEXT_ROW0 + g_v9_row) * 128);
    for (u8 col = 0; col < 32 && *str; ++col, ++str)
    {
        const u8 c = (u8)*str;
        V9_SetPort(P_VRAM, c >= 0x20 && c < 0x80 ? c - 0x20 + 1 : 1);
        V9_SetPort(P_VRAM, 0);
    }
    EnableInterrupt();
    ++g_v9_row;
}

// Passo em andamento na última linha do texto, com a imagem ligada, para
// saber onde o programa parou se travar. Só no console e no V9990.
static void V9Status(const c8* str)
{
    if (*str)
    {
        PutConsoleS(str);
        PutConsoleS("\n");
    }
    if (!g_v9_ready)
        return;
    SetR8(TRUE, TRUE);
    V9_SetWriteAddress(V9_P1_PNT_B + (u32)(V9_TEXT_ROW0 + V9_TEXT_ROWS - 1) * 128);
    u8 col = 0;
    for (; col < 32 && *str; ++col, ++str)
    {
        V9_SetPort(P_VRAM, (u8)*str - 0x20 + 1);
        V9_SetPort(P_VRAM, 0);
    }
    for (; col < 32; ++col)
    {
        V9_SetPort(P_VRAM, 0);
        V9_SetPort(P_VRAM, 0);
    }
    EnableInterrupt();
}

// Espera o espaço ser apertado e solto (linha 8, bit 0), com a imagem ligada.
static void WaitSpace(void)
{
    SetR8(TRUE, TRUE);
    DisableInterrupt();
    while (!(KeyRow(8) & 0x01))
        ;
    while (KeyRow(8) & 0x01)
        ;
    while (!(KeyRow(8) & 0x01))
        ;
    EnableInterrupt();
}

// Aviso no começo de cada grupo de medidas.
static void V9Group(const c8* title)
{
    V9Clear();
    V9Line(title);
    V9Line("");
    V9Line("Medindo. Nao aperte nada.");
    V9Line("A imagem pode apagar e piscar.");
    SetR8(TRUE, TRUE);
    Settle();
}

//=============================================================================
// Grupo 1: gravações da CPU
//=============================================================================

static const c8* const KERNEL_NAMES[] = { "outi     ", "jogo     ", "jogo+2nop", "jogo+2ex ", "jogo+4ex " };
static const c8* const LOAD_NAMES[] = { "nada        ", "125spr      ", "125spr+blit " };

static void RunBurst(u8 kernel)
{
    switch (kernel)
    {
    case 0: BurstOUTI(); break;
    case 1: BurstGame0(); break;
    case 2: BurstGame1(); break;
    case 3: BurstGame2(); break;
    default: BurstGame4(); break;
    }
}

static void Group1(u8 cpu)
{
    for (u8 where = 0; where < 2; ++where)
    {
        const u16 len = where ? 256 : 1024;
        for (u8 load = 0; load < 3; ++load)
        {
            for (u8 kernel = 0; kernel < 5; ++kernel)
            {
                u16 errors = 0;
                u16 first = 0xFFFF;
                u8 got = 0;
                u8 want = 0;
                u16 best = 0xFFFF;
                for (u8 rep = 0; rep < 4; ++rep)
                {
                    const u8 seed = rep * 37 + kernel * 11 + load * 5 + where;
                    for (u16 i = 0; i < len; ++i)
                        g_buf[i] = (u8)(i * 7 + seed * 13 + (i >> 8) * 3);
                    // Destino com o complemento, com a imagem desligada.
                    SetR8(FALSE, TRUE);
                    for (u16 i = 0; i < len; ++i)
                        g_back[i] = ~g_buf[i];
                    V9_WriteVRAM(WRITE_ADDR, g_back, len);
                    SetR8(TRUE, load != 0);
                    Settle();
                    V9_SetWriteAddress(WRITE_ADDR);
                    if (load == 2)
                    {
                        // LMMV de 256×256 com zeros nas linhas 0–255 da camada A.
                        Reg(45, 0x0C);
                        Reg(46, 0xFF);
                        Reg(47, 0x00);
                        Reg(36, 0); Reg(37, 0); Reg(38, 0); Reg(39, 0);
                        Reg(40, 0); Reg(41, 1); Reg(42, 0); Reg(43, 1);
                        Reg(44, 0); Reg(48, 0); Reg(49, 0);
                        Reg(52, OP_LMMV);
                    }
                    g_src = g_buf;
                    g_port = P_VRAM;
                    g_blocks = (u8)(len / 16);
                    g_chunks = (u8)(len / 256);
                    DisableInterrupt();
                    if (where)
                        SyncVR();
                    else
                    {
                        SetLine(10);
                        SyncLine();
                    }
                    TimerReset();
                    RunBurst(kernel);
                    const u16 ticks = TimerRead();
                    EnableInterrupt();
                    if (ticks < best)
                        best = ticks;
                    WaitCommand();
                    SetR8(FALSE, TRUE);
                    V9_ReadVRAM(WRITE_ADDR, g_back, len);
                    for (u16 i = 0; i < len; ++i)
                    {
                        if (g_back[i] != g_buf[i])
                        {
                            if (first == 0xFFFF)
                            {
                                first = i;
                                got = g_back[i];
                                want = g_buf[i];
                            }
                            ++errors;
                        }
                    }
                }
                PutS("G1 ");
                PutS(cpu ? "R800 " : "Z80  ");
                PutS(where ? "retraco " : "imagem  ");
                PutS(LOAD_NAMES[load]);
                PutS(KERNEL_NAMES[kernel]);
                PutS(" bytes=");
                PutU((u32)len * 4);
                PutS(" erros=");
                PutU(errors);
                if (errors)
                {
                    PutS(" primeiro=");
                    PutU(first);
                    PutS(" lido=");
                    PutHex(got, 2);
                    PutS(" certo=");
                    PutHex(want, 2);
                }
                if (g_timer)
                {
                    const u32 us = Micro(best);
                    PutS(" us=");
                    PutU(us);
                    PutS(" ns/byte=");
                    PutU(us * 1000 / len);
                }
                PutC('\n');
            }
        }
    }
}

//=============================================================================
// Grupos 2 e 3: blitter
//=============================================================================

// BMLL de n bytes de BMLL_SRC para BMLL_DST, como em PumpCopies().
static void SetupBmll(u16 n, u16 mask)
{
    const u32 src = (u32)BMLL_SRC << 1;
    const u32 dst = (u32)BMLL_DST << 1;
    Reg(45, 0x0C);
    Reg(46, (u8)mask);
    Reg(47, (u8)(mask >> 8));
    Reg(32, (u8)src); Reg(34, (u8)(src >> 8)); Reg(35, (u8)(src >> 16));
    Reg(36, (u8)dst); Reg(38, (u8)(dst >> 8)); Reg(39, (u8)(dst >> 16));
    Reg(40, (u8)n); Reg(41, 0); Reg(42, (u8)(n >> 8)); Reg(43, 0);
    Reg(44, 0);
    g_opcode = OP_BMLL;
}

static void PrepareBmll(void)
{
    for (u8 half = 0; half < 2; ++half)
    {
        const u32 base = half ? 0x40000 : 0;
        V9_FillVRAM(base + BMLL_SRC, SRC_BYTE, BMLL_WINDOW);
        V9_FillVRAM(base + BMLL_DST, MARK_BYTE, BMLL_WINDOW);
    }
}

// Bytes mudados em [from, to) da janela lida.
static u16 Changed(u16 from, u16 to)
{
    u16 count = 0;
    for (u16 i = from; i < to; ++i)
        if (g_back[i] != MARK_BYTE)
            ++count;
    return count;
}

static const u16 BMLL_COUNTS[] = { 255, 256, 257, 512, 1023, 1024 };
static const u16 BMLL_MASKS[] = { 0xFF00, 0x00FF, 0xFFFF };

static void Group2(void)
{
    SetR8(FALSE, TRUE);
    Settle();
    for (u8 m = 0; m < 3; ++m)
    {
        for (u8 c = 0; c < 6; ++c)
        {
            const u16 n = BMLL_COUNTS[c];
            PrepareBmll();
            SetupBmll(n, BMLL_MASKS[m]);
            DisableInterrupt();
            TimedCommand();
            EnableInterrupt();
            const u16 low_n = (n + 1) / 2;
            const u16 high_n = n / 2;
            PutS("G2 BMLL n=");
            PutU(n);
            PutS(" mascara=");
            PutHex(BMLL_MASKS[m], 4);
            V9_ReadVRAM(BMLL_DST, g_back, BMLL_WINDOW);
            PutS(" baixa: gravados=");
            PutU(Changed(0, low_n));
            PutS("/");
            PutU(low_n);
            PutS(" alem=");
            PutU(Changed(low_n, BMLL_WINDOW));
            V9_ReadVRAM(0x40000 + BMLL_DST, g_back, BMLL_WINDOW);
            PutS(" alta: gravados=");
            PutU(Changed(0, high_n));
            PutS("/");
            PutU(high_n);
            PutS(" alem=");
            PutU(Changed(high_n, BMLL_WINDOW));
            if (g_timer)
            {
                PutS(" us=");
                PutU(Micro(g_ticks));
            }
            PutC('\n');
        }
    }
}

static const c8* const COND_NAMES[] = {
    "desligada        ",
    "imagem sem spr   ",
    "imagem 125spr    ",
    "retraco sem spr  ",
    "retraco 125spr   ",
};

static const c8* const CMD_NAMES[] = {
    "LMMM 16x16 ",
    "LMMM 256x4 ",
    "LMMV 256x4 ",
    "BMLL 255   ",
    "BMLL 256   ",
    "BMLL 257   ",
    "BMLL 1023  ",
    "BMLL 1024  ",
};

static void SetupCommand(u8 cmd)
{
    if (cmd >= 3)
    {
        static const u16 COUNTS[] = { 255, 256, 257, 1023, 1024 };
        SetupBmll(COUNTS[cmd - 3], 0xFF00);
        return;
    }
    // Camada A: SX/SY (0, 1200), DX/DY (32, 1300).
    Reg(45, 0x0C);
    Reg(46, 0xFF);
    Reg(47, 0x00);
    Reg(32, 0); Reg(33, 0); Reg(34, (u8)1200); Reg(35, 1200 >> 8);
    Reg(36, 32); Reg(37, 0); Reg(38, (u8)1300); Reg(39, 1300 >> 8);
    if (cmd == 0)
    {
        Reg(40, 16); Reg(41, 0); Reg(42, 16); Reg(43, 0);
    }
    else
    {
        Reg(36, 0);
        Reg(40, 0); Reg(41, 1); Reg(42, 4); Reg(43, 0);
    }
    Reg(44, 0);
    Reg(48, 0x55); Reg(49, 0x55);
    g_opcode = cmd == 2 ? OP_LMMV : OP_LMMM;
}

static void Group3(void)
{
    for (u8 cond = 0; cond < 5; ++cond)
    {
        const bool display = cond != 0;
        const bool sprites = cond == 2 || cond == 4;
        const bool retrace = cond >= 3;
        SetR8(display, sprites);
        Settle();
        for (u8 cmd = 0; cmd < 8; ++cmd)
        {
            u16 lo = 0xFFFF;
            u16 hi = 0;
            for (u8 rep = 0; rep < 3; ++rep)
            {
                SetupCommand(cmd);
                DisableInterrupt();
                if (retrace)
                    SyncVR();
                else if (display)
                {
                    SetLine(20);
                    SyncLine();
                }
                TimedCommand();
                EnableInterrupt();
                if (g_ticks < lo)
                    lo = g_ticks;
                if (g_ticks > hi)
                    hi = g_ticks;
            }
            PutS("G3 ");
            PutS(COND_NAMES[cond]);
            PutS(CMD_NAMES[cmd]);
            PutS(" us=");
            PutU(Micro(lo));
            PutS("..");
            PutU(Micro(hi));
            PutC('\n');
        }
    }
    SetR8(FALSE, TRUE);
}

//=============================================================================
// Grupo 4: paleta
//=============================================================================

static void Group4Lines(void)
{
    SetR8(TRUE, TRUE);
    Settle();
    PutS("G4 HIRQ dispara:");
    for (u16 line = 220; line <= 240; ++line)
    {
        SetLine(line);
        DisableInterrupt();
        V9_SetPort(P_INT_FLAG, 0x02);
        TimerReset();
        bool fired = FALSE;
        // Até 3 quadros (cerca de 50 ms = 12.800 passos).
        while (TimerRead() < 12800)
        {
            if (V9_GetPort(P_INT_FLAG) & 0x02)
            {
                fired = TRUE;
                break;
            }
        }
        EnableInterrupt();
        PutC(' ');
        PutU(line);
        PutC(fired ? '+' : '-');
    }
    PutC('\n');
}

// Constantes: o crt0 do MSX-DOS não copia o valor inicial das variáveis.
static const c8* const SNOW_TITLES[] = {
    "Paleta: etapa 1 de 5",
    "Paleta: etapa 2 de 5",
    "Paleta: etapa 3 de 5",
    "Paleta: etapa 4 de 5",
    "Paleta: etapa 5 de 5",
};

static const c8* const SNOW_SHORT[] = {
    "linha 100 (deve chuviscar)",
    "inicio do VBlank (VR)",
    "interrupcao de linha 226",
    "interrupcao de linha 229",
    "VR + 16 linhas",
};

static const c8* const SNOW_NAMES[] = {
    "linha 100 (meio da imagem; deve chuviscar)",
    "inicio do VBlank (VR, borda de baixo)",
    "interrupcao de linha 226",
    "interrupcao de linha 229",
    "VR + 16 linhas",
};

// S (linha 5, bit 0) ou N (linha 4, bit 3); devolve 'S', 'N' ou 0.
static c8 ReadAnswer(void)
{
    if (!(KeyRow(5) & 0x01))
        return 'S';
    if (!(KeyRow(4) & 0x08))
        return 'N';
    return 0;
}

static void Group4Snow(void)
{
    SetR8(TRUE, TRUE);
    Settle();
    for (u8 stage = 0; stage < 5; ++stage)
    {
        V9Clear();
        V9Line(SNOW_TITLES[stage]);
        V9Line(SNOW_SHORT[stage]);
        V9Line("");
        V9Line("Procure pontinhos piscando na");
        V9Line("imagem ou na borda.");
        V9Line("");
        V9Line("S = vi chuvisco   N = nao vi");
        c8 answer = 0;
        DisableInterrupt();
        while (ReadAnswer())
            ;
        while (!answer)
        {
            switch (stage)
            {
            case 0: SetLine(100); SyncLine(); break;
            case 1: SyncVR(); break;
            case 2: SetLine(226); SyncLine(); break;
            case 3: SetLine(229); SyncLine(); break;
            default:
                SyncVR();
                TimerReset();
                while (TimerRead() < 260)
                    ;
                break;
            }
            WritePalette();
            answer = ReadAnswer();
        }
        // Espera soltar com as interrupções desligadas: senão o BIOS guarda a
        // tecla e ela aparece no prompt do MSX-DOS no fim.
        while (ReadAnswer())
            ;
        EnableInterrupt();
        PutS("G4 chuvisco ");
        PutS(SNOW_NAMES[stage]);
        PutS(": ");
        PutC(answer);
        PutC('\n');
    }
}

//=============================================================================
// Grupo 5: teste da VRAM
//=============================================================================

// Toda a VRAM (512 KiB, endereços da CPU 0x00000–0x7FFFF), em blocos de
// 1 KiB, com a imagem desligada: grava o padrão inteiro e depois lê e
// compara. Um bloco com erro é lido de novo: o erro que se repete está na
// VRAM ("fixos"); o que some na releitura foi da leitura (barramento, RAM do
// MSX). A retenção grava o padrão do endereço, liga a imagem com os sprites
// (o V9990 lendo a VRAM e fazendo o refresh, como num jogo) por 10 s e só
// então lê.
static void Put2(u8 value);

#define VRAM_SIZE   0x80000UL
#define VRAM_BLOCK  1024
#define VRAM_BLOCKS (VRAM_SIZE / VRAM_BLOCK)

static const c8* const VRAM_NAMES[] = {
    "00      ", "FF      ", "55      ", "AA      ",
    "endereco", "~ender. ", "retencao",
};
#define VRAM_PASSES 7

// Padrão do endereço: byte baixo XOR byte do meio XOR (bits 16–18 × 47h).
// Trocar qualquer bit do endereço muda o byte, então um endereço que cai
// noutro (linha de endereço solta ou em curto) aparece como erro.
static u8 g_vram_pass;
static u8 VramChunkKey(u32 addr)
{
    return (u8)(addr >> 8) ^ (u8)((u8)(addr >> 16) * 0x47);
}

// 256 bytes em g_fill_ptr: o índice (0–255) XOR g_fill_key.
u8* g_fill_ptr;
u8 g_fill_key;
static void FillXor(void) __naked
{
    __asm
    ld   hl, (_g_fill_ptr)
    ld   a, (_g_fill_key)
    ld   c, a
    ld   e, #0
00001$:
    ld   a, e
    xor  a, c
    ld   (hl), a
    inc  hl
    inc  e
    jr   nz, 00001$
    ret
    __endasm;
}

// O bloco de 1 KiB em g_buf com g_fill_key.
static void FillConst(void) __naked
{
    __asm
    ld   hl, #_g_buf
    ld   a, (_g_fill_key)
    ld   (hl), a
    ld   de, #_g_buf + 1
    ld   bc, #1023
    ldir
    ret
    __endasm;
}

// Bytes diferentes entre g_back e g_buf (1 KiB).
u16 g_cmp;
static u16 VramCompare(void) __naked
{
    __asm
    ld   hl, #0
    ld   (_g_cmp), hl
    ld   hl, #_g_back
    ld   de, #_g_buf
    ld   c, #4
    ld   b, #0
00001$:
    ld   a, (de)
    cp   a, (hl)
    jr   nz, 00003$
00002$:
    inc  hl
    inc  de
    djnz 00001$
    dec  c
    jr   nz, 00001$
    ld   de, (_g_cmp)
    ret
00003$:
    push hl
    ld   hl, (_g_cmp)
    inc  hl
    ld   (_g_cmp), hl
    pop  hl
    jr   00002$
    __endasm;
}

static void VramExpected(u32 addr)
{
    static const u8 CONSTS[] = { 0x00, 0xFF, 0x55, 0xAA };
    if (g_vram_pass < 4)
    {
        g_fill_key = CONSTS[g_vram_pass];
        FillConst();
        return;
    }
    const u8 flip = g_vram_pass == 5 ? 0xFF : 0x00;
    for (u16 i = 0; i < VRAM_BLOCK; i += 256)
    {
        g_fill_key = VramChunkKey(addr + i) ^ flip;
        g_fill_ptr = g_buf + i;
        FillXor();
    }
}

// Resultado de uma passada.
static u32 g_vram_errors;
static u32 g_vram_fixed;
static u32 g_vram_first;
static u8 g_vram_got, g_vram_want;
static u8 g_vram_bits;      // OU dos bits errados
static u8 g_vram_regions;   // bit n = erro em 0xn0000–0xnFFFF
static u32 g_vram_total;    // erros de todas as passadas da rodada

static void VramWriteAll(void)
{
    for (u16 b = 0; b < VRAM_BLOCKS; ++b)
    {
        const u32 addr = (u32)b * VRAM_BLOCK;
        VramExpected(addr);
        V9_WriteVRAM(addr, g_buf, VRAM_BLOCK);
    }
}

static void VramCheckAll(void)
{
    g_vram_errors = 0;
    g_vram_fixed = 0;
    g_vram_bits = 0;
    g_vram_regions = 0;
    for (u16 b = 0; b < VRAM_BLOCKS; ++b)
    {
        const u32 addr = (u32)b * VRAM_BLOCK;
        VramExpected(addr);
        V9_ReadVRAM(addr, g_back, VRAM_BLOCK);
        const u16 n = VramCompare();
        if (!n)
            continue;
        for (u16 i = 0; i < VRAM_BLOCK; ++i)
        {
            if (g_back[i] == g_buf[i])
                continue;
            if (!g_vram_errors)
            {
                g_vram_first = addr + i;
                g_vram_got = g_back[i];
                g_vram_want = g_buf[i];
            }
            ++g_vram_errors;
            g_vram_bits |= g_back[i] ^ g_buf[i];
        }
        g_vram_regions |= 1 << (u8)(addr >> 16);
        V9_ReadVRAM(addr, g_back, VRAM_BLOCK);
        g_vram_fixed += VramCompare();
    }
    g_vram_total += g_vram_errors;
}

// Espaço apertado (linha 8, bit 0).
static bool SpaceDown(void)
{
    return !(KeyRow(8) & 0x01);
}

static bool g_vram_stop;

// Uma rodada: as 7 passadas, uma linha G5 por passada (no modo /V, uma
// linha só se tudo estiver certo). Para no fim da passada em que o espaço
// estiver apertado.
static void Group5(u8 cpu, u16 round)
{
    const u16 line_start = g_txt_len;
    g_vram_total = 0;
    ReadClock();
    PutS("G5 ");
    PutS(cpu ? "R800 " : "Z80  ");
    if (round)
    {
        PutS("rodada ");
        PutU(round);
        PutC(' ');
    }
    Put2(g_hour); PutC(':'); Put2(g_minute); PutC(':'); Put2(g_second);
    PutC('\n');
    u8 done = 0;
    for (u8 pass = 0; pass < VRAM_PASSES; ++pass)
    {
        g_vram_pass = pass < 6 ? pass : 4;
        SetR8(FALSE, TRUE);
        Settle();
        VramWriteAll();
        if (pass == 6)
        {
            SetR8(TRUE, TRUE);
            DisableInterrupt();
            for (u16 f = 0; f < 600; ++f)
                SyncVR();
            EnableInterrupt();
            SetR8(FALSE, TRUE);
            Settle();
        }
        VramCheckAll();
        ++done;
        PutS("G5 ");
        PutS(VRAM_NAMES[pass]);
        PutS(" erros=");
        PutU(g_vram_errors);
        if (g_vram_errors)
        {
            PutS(" fixos=");
            PutU(g_vram_fixed);
            PutS(" primeiro=");
            PutHex(g_vram_first, 5);
            PutS(" lido=");
            PutHex(g_vram_got, 2);
            PutS(" certo=");
            PutHex(g_vram_want, 2);
            PutS(" bits=");
            PutHex(g_vram_bits, 2);
            PutS(" regioes(64K)=");
            PutHex(g_vram_regions, 2);
        }
        PutC('\n');
        if (SpaceDown())
        {
            g_vram_stop = TRUE;
            break;
        }
    }
    if (round && !g_vram_total && done == VRAM_PASSES)
    {
        // Rodada sem erros: só uma linha no arquivo.
        g_txt_len = line_start;
        PutS("G5 ");
        PutS(cpu ? "R800 " : "Z80  ");
        PutS("rodada ");
        PutU(round);
        PutC(' ');
        Put2(g_hour); PutC(':'); Put2(g_minute); PutC(':'); Put2(g_second);
        PutS(" sem erros\n");
    }
    else if (done < VRAM_PASSES)
        PutS("G5 rodada interrompida pelo espaco\n");
}


//=============================================================================
// Identificação: máquina, CPU, V9990, data e hora
//=============================================================================

static void PutConsoleS(const c8* str)
{
    while (*str)
    {
        if (*str == '\n')
            PutConsole('\r');
        PutConsole(*str++);
    }
}

// Pergunta no console; devolve o tamanho da resposta (em g_line + 2).
static u8 Ask(const c8* question)
{
    PutConsoleS(question);
    ReadLine();
    PutConsoleS("\n");
    return g_line[1];
}

static void PutAnswer(void)
{
    for (u8 i = 0; i < g_line[1]; ++i)
        PutC(g_line[2 + i]);
}

static void Put2(u8 value)
{
    PutC('0' + value / 10);
    PutC('0' + value % 10);
}

static void PutCpuMode(u8 mode)
{
    switch (mode & 0x03)
    {
    case 0: PutS("Z80"); break;
    case 1: PutS("R800 ROM"); break;
    default: PutS("R800 DRAM"); break;
    }
}

// MHz × 100 do Z80, pelos quadros do V9990 (cristal de 21,477 MHz, 1368
// ciclos por linha; 262 linhas no NTSC, 313 no PAL).
static void PutZ80Speed(void)
{
    const bool pal = (V9_GetRegister(7) & 0x08) != 0;
    const u32 frame_ns = pal ? 19936612 : 16688154;
    const u16 loops = CountLoops();
    // MHz × 1000 = voltas × 35 / (8 × quadro em µs) × 1000, arredondado
    // para centésimos.
    const u32 mhz100 = ((u32)loops * 35000 / (8 * (frame_ns / 1000)) + 5) / 10;
    PutU(mhz100 / 100);
    PutC(',');
    Put2((u8)(mhz100 % 100));
    PutS(" MHz (");
    PutU(loops);
    PutS(" voltas de 35 ciclos em 8 quadros ");
    PutS(pal ? "PAL" : "NTSC");
    PutS(" do V9990)");
}

// Temporizador E6h/E7h: passos em 4 quadros do V9990 (NTSC 17.068, PAL
// 20.390, com 3,911 µs por passo). Aceita até 2% de diferença; sem o
// temporizador, as portas leem um valor fixo (em geral FFFFh).
static u16 g_timer_ticks;
static u16 g_timer_want;

static void CheckTimer(void)
{
    const bool pal = (V9_GetRegister(7) & 0x08) != 0;
    g_timer_want = pal ? 20390 : 17068;
    DisableInterrupt();
    SyncVR();
    TimerReset();
    for (u8 i = 0; i < 4; ++i)
        SyncVR();
    g_timer_ticks = TimerRead();
    EnableInterrupt();
    const u16 tol = g_timer_want / 50;
    g_timer = g_timer_ticks > g_timer_want - tol && g_timer_ticks < g_timer_want + tol;
}

static void PutUsage(void)
{
    PutConsoleS(
        "Uso: V9MEDIR [/M:modelo] [/C:cartucho] [/D[:data]] [/V]\n"
        "  /M:texto  modelo da maquina (e o turbo,\n"
        "            se houver)\n"
        "  /C:texto  cartucho do V9990\n"
        "  /D:texto  data e hora (AAAA-MM-DD HH:MM)\n"
        "  /D        aceita o relogio do MSX\n"
        "  /V        so o teste da VRAM, em rodadas\n"
        "            ate segurar o ESPACO\n"
        "O valor vai ate o proximo \" /\". Sem\n"
        "argumento, o programa pergunta.\n"
        "Ex.: V9MEDIR /M:SM-X HB SETSMART -41\n"
        "     /C:TRH9000 /D\n");
}

// Lê a linha de comando. Devolve FALSE (e mostra a ajuda) se pediu ajuda ou
// se um argumento não foi entendido.
static bool ReadArgs(void)
{
    const u8 n = *(const u8*)0x0080;
    for (u8 i = 0; i < n && i < sizeof(g_args) - 1; ++i)
        g_args[i] = *(const c8*)(0x0081 + i);
    g_args[n < sizeof(g_args) - 1 ? n : sizeof(g_args) - 1] = 0;
    g_opt_model = 0;
    g_opt_card = 0;
    g_opt_date = 0;
    g_opt_date_set = FALSE;
    g_opt_vram = FALSE;
    c8* p = g_args;
    c8* start;
    for (;;)
    {
        while (*p == ' ' || *p == '\t')
            ++p;
        if (!*p)
            return TRUE;
        start = p;
        if (*p != '/')
            break;
        ++p;
        c8 key = *p;
        if (key >= 'a' && key <= 'z')
            key -= 'a' - 'A';
        if (key)
            ++p;
        c8* value = 0;
        if (*p == ':' || *p == '=')
        {
            ++p;
            value = p;
            while (*p && !(*p == '/' && (p[-1] == ' ' || p[-1] == '\t')))
                ++p;
            c8* end = p;
            while (end > value && (end[-1] == ' ' || end[-1] == '\t'))
                --end;
            // Se parou num " /", o espaço vira o fim do valor.
            *end = 0;
        }
        else if (*p && *p != ' ' && *p != '\t')
            break;   // ex.: /MX sem ':'
        if (value && !*value)
            value = 0;
        switch (key)
        {
        case 'M': if (!value) goto bad; g_opt_model = value; break;
        case 'C': if (!value) goto bad; g_opt_card = value; break;
        case 'D': g_opt_date = value; g_opt_date_set = TRUE; break;
        case 'V': if (value) goto bad; g_opt_vram = TRUE; break;
        case '?':
        case 'H':
            PutUsage();
            return FALSE;
        default:
            goto bad;
        }
    }
bad:
    PutConsoleS("Argumento nao entendido: ");
    PutConsoleS(start);
    PutConsoleS("\n");
    PutUsage();
    return FALSE;
}

static void Identify(u8 version, u8 cpu_at_start)
{
    static const c8* const GENERATIONS[] = { "MSX1", "MSX2", "MSX2+", "MSX turbo R" };
    g_rom_addr = 0x002B;
    const u8 id1 = RomByte();
    g_rom_addr = 0x002C;
    const u8 id2 = RomByte();

    PutS("Geracao: ");
    PutS(GENERATIONS[version > 3 ? 3 : version]);
    PutS(" (MSXVER=");
    PutU(version);
    PutS(", 002B=");
    PutHex(id1, 2);
    PutS(", 002C=");
    PutHex(id2, 2);
    PutS(", BIOS em ");
    PutS(id1 & 0x80 ? "50 Hz" : "60 Hz");
    PutS(")\n");

    u8 model = 0;
    if (!g_opt_model)
    {
        PutConsoleS("\nNao da para saber o modelo exato pela ROM.\n");
        model = Ask("Modelo da maquina (ex.: Panasonic FS-A1ST): ");
    }
    PutS("Modelo: ");
    if (g_opt_model)
        PutS(g_opt_model);
    else if (model)
        PutAnswer();
    else
        PutS("nao informado");
    PutC('\n');

    PutS("CPU no inicio: ");
    if (g_turbo_r)
        PutCpuMode(cpu_at_start);
    else
        PutS("Z80");
    PutC('\n');
    PutS("Velocidade do Z80: ");
    if (g_turbo_r)
        SetCpu(0x80);
    PutZ80Speed();
    if (g_turbo_r)
        SetCpu(cpu_at_start);
    PutC('\n');
    if (g_turbo_r)
        PutS("R800: 7,16 MHz (fixo); os testes usam o modo DRAM\n");
    PutS("Temporizador E6h/E7h: ");
    PutS(g_timer ? "sim (" : "nao (");
    PutU(g_timer_ticks);
    PutS(" passos em 4 quadros; o certo e ");
    PutU(g_timer_want);
    PutS(")\n");

    u8 card = 0;
    if (!g_opt_card)
    {
        PutConsoleS("\nO programa nao identifica o cartucho do V9990.\n");
        card = Ask("Cartucho do V9990 (ex.: TRH9000, GFX9000, Video9000, PowerGraph): ");
    }
    PutS("V9990: ");
    if (g_opt_card)
        PutS(g_opt_card);
    else if (card)
        PutAnswer();
    else
        PutS("nao informado");
    PutC('\n');

    ReadClock();
    PutConsoleS("\nRelogio do MSX: ");
    {
        // Mostra no console sem gravar no arquivo.
        const u16 len = g_txt_len;
        PutU(g_year); PutC('-'); Put2(g_month); PutC('-'); Put2(g_day);
        PutC(' '); Put2(g_hour); PutC(':'); Put2(g_minute);
        g_txt_len = len;
    }
    PutConsoleS("\n");
    const bool clock_ok = g_year >= 2025 && g_month >= 1 && g_month <= 12 && g_day >= 1;
    const c8* question = clock_ok
        ? "Enter se a data e a hora estao certas, ou digite (AAAA-MM-DD HH:MM): "
        : "O relogio parece errado. Digite a data e a hora (AAAA-MM-DD HH:MM): ";
    const u8 typed = g_opt_date_set ? 0 : Ask(question);
    PutS("Data do teste: ");
    if (g_opt_date)
    {
        PutS(g_opt_date);
        PutS(" (argumento)");
    }
    else if (typed)
    {
        PutAnswer();
        PutS(" (digitada)");
    }
    else
    {
        PutU(g_year); PutC('-'); Put2(g_month); PutC('-'); Put2(g_day);
        PutC(' '); Put2(g_hour); PutC(':'); Put2(g_minute);
        if (g_opt_date_set)
            PutS(clock_ok ? " (relogio do MSX, aceito por argumento)" : " (relogio do MSX, aceito por argumento; parece errado)");
        else
            PutS(clock_ok ? " (relogio do MSX, confirmada)" : " (relogio do MSX, nao confirmada)");
    }
    PutC('\n');
}

// /V: rodadas do grupo 5 até segurar o espaço, com o arquivo regravado
// depois de cada uma; entre as rodadas, o resumo na saída do V9990.
static void RunVramRounds(u8 cpu)
{
    V9Clear();
    V9Line("V9MEDIR - teste da VRAM");
    V9Line("Versao " V9MEDIR_VERSION);
    V9Line("");
    V9Line("Rodadas seguidas. A imagem fica");
    V9Line("apagada (e com lixo por 10 s).");
    V9Line("Para parar, segure ESPACO.");
    V9Line("Aperte ESPACO para comecar.");
    WaitSpace();
    PutS("== Grupo 5: teste da VRAM (512 KiB), rodadas\n");
    SaveFile();
    g_vram_stop = FALSE;
    u32 total = 0;
    u16 bad_rounds = 0;
    u16 round = 1;
    for (; ; ++round)
    {
        V9Status("Testando a VRAM...");
        Group5(cpu, round);
        total += g_vram_total;
        if (g_vram_total)
            ++bad_rounds;
        Setup();
        SaveFile();
        V9Clear();
        c8 line[40];
        u8 k = 0;
        // "Rodada n: sem erros" ou "Rodada n: ERROS".
        static const c8 ROUND[] = "Rodada ";
        for (u8 i = 0; ROUND[i]; ++i)
            line[k++] = ROUND[i];
        {
            c8 digits[6];
            u8 n = 0;
            u16 v = round;
            do { digits[n++] = '0' + v % 10; v /= 10; } while (v);
            while (n)
                line[k++] = digits[--n];
        }
        static const c8 OK[] = ": sem erros";
        static const c8 BAD[] = ": ERROS (ver arquivo)";
        const c8* tail = g_vram_total ? BAD : OK;
        for (u8 i = 0; tail[i]; ++i)
            line[k++] = tail[i];
        line[k] = 0;
        V9Line(line);
        V9Line(bad_rounds ? "Houve rodadas com erro." : "Nenhuma rodada com erro.");
        V9Line("Segure ESPACO para parar.");
        if (g_vram_stop || g_txt_len > sizeof(g_txt) - 1024)
            break;
        // Um segundo para ler o resumo (e soltar ou segurar o espaço).
        SetR8(TRUE, TRUE);
        DisableInterrupt();
        for (u8 f = 0; f < 60 && !SpaceDown(); ++f)
            SyncVR();
        EnableInterrupt();
        if (SpaceDown())
            break;
    }
    PutS("G5 fim: ");
    PutU(round);
    PutS(" rodadas, ");
    PutU(bad_rounds);
    PutS(" com erro, ");
    PutU(total);
    PutS(" bytes errados no total\n");
    if (g_txt_len > sizeof(g_txt) - 1024)
        PutS("G5 parou: o arquivo encheu\n");
    // Espera soltar o espaço e esvazia o buffer do teclado.
    DisableInterrupt();
    while (SpaceDown())
        ;
    EnableInterrupt();
    KillBuffer();
}

//=============================================================================

void main(void)
{
    // O crt0 do MSX-DOS do MSXgl não zera as globais.
    g_txt_len = 0;
    g_handle = 0;
    g_save_error = FALSE;
    g_v9_ready = FALSE;
    if (!ReadArgs())
        return;
    ChooseName();
    PutS("V9MEDIR " V9MEDIR_VERSION " - medidas do V9990\n");
    PutS("Arquivo: ");
    PutS(g_name);
    PutC('\n');
    if (!V9_Detect())
    {
        PutS("ERRO: V9990 nao encontrado\n");
        return;
    }
    const u8 version = MsxVersion();
    g_turbo_r = version >= 3;
    const u8 cpu_at_start = g_turbo_r ? GetCpu() : 0;
    CheckTimer();
    Identify(version, cpu_at_start);
    if (!g_turbo_r)
        PutS("Sem turbo R: so Z80\n");
    if (!g_timer)
        PutS("Sem temporizador: sem tempos, sem os grupos 3 e 4\n");
    SaveFile();

    PutConsoleS("\nAperte Enter e mude o monitor para a\nsaida do V9990: daqui em diante, as\nmensagens aparecem la.\n");
    ReadLine();
    Setup();
    if (g_opt_vram)
    {
        RunVramRounds(g_turbo_r && (GetCpu() & 0x03) ? 1 : 0);
        goto finish;
    }
    V9Clear();
    V9Line("V9MEDIR - medidas do V9990");
    V9Line("Versao " V9MEDIR_VERSION);
    V9Line("");
    V9Line("Leva cerca de dois minutos. Nao");
    V9Line("aperte nada: a imagem vai");
    V9Line("apagar e piscar.");
    V9Line("Aperte ESPACO para comecar.");
    WaitSpace();

    V9Group(g_timer ? "Grupo 1 de 5: gravacoes da CPU" : "Grupo 1 de 3: gravacoes da CPU");
    PutS("== Grupo 1: gravacoes da CPU na VRAM (4 repeticoes)\n");
    if (g_turbo_r)
    {
        V9Status("Trocando para o R800...");
        SetCpu(0x82);
        V9Status("");
        Group1(1);
        SaveFile();
        V9Status("Trocando para o Z80...");
        SetCpu(0x80);
        V9Status("");
    }
    Group1(0);
    if (g_turbo_r)
    {
        V9Status("Trocando para o R800...");
        SetCpu(0x82);
        V9Status("");
    }
    SaveFile();

    V9Group(g_timer ? "Grupo 2 de 5: BMLL" : "Grupo 2 de 3: BMLL");
    PutS("== Grupo 2: BMLL e o byte baixo da contagem\n");
    Group2();
    SaveFile();

    if (g_timer)
    {
        V9Group("Grupo 3 de 5: tempo do blitter");
        PutS("== Grupo 3: tempo do blitter (min..max de 3)\n");
        Group3();
        SaveFile();
        V9Group("Grupo 4 de 5: paleta");
        PutS("== Grupo 4: paleta\n");
        Group4Lines();
        SaveFile();
        Group4Snow();
        SaveFile();
    }

    V9Group(g_timer ? "Grupo 5 de 5: teste da VRAM" : "Grupo 3 de 3: teste da VRAM");
    V9Line("A imagem fica apagada (e, no");
    V9Line("fim, com lixo por 10 s).");
    Settle();
    PutS("== Grupo 5: teste da VRAM (512 KiB)\n");
    g_vram_stop = FALSE;
    Group5(g_turbo_r ? 1 : 0, 0);
    Setup();
finish:
    SaveFile();
    V9Clear();
    if (g_save_error)
    {
        V9Line("ERRO: nao consegui gravar o");
        V9Line("arquivo. O disco esta cheio");
        V9Line("ou protegido?");
    }
    else
    {
        V9Line("Fim. Resultados gravados em");
        V9Line(g_name);
    }
    V9Line("");
    V9Line("Aperte ESPACO para sair e volte");
    V9Line("o monitor para a saida do MSX.");
    WaitSpace();
    SetR8(FALSE, TRUE);
    if (g_turbo_r)
        SetCpu(cpu_at_start);
    PutS(g_save_error ? "ERRO ao gravar " : "Fim. Resultados em ");
    PutS(g_name);
    PutC('\n');
}
