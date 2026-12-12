# V9MEDIR: medidas do V9990 no MSX real

*English summary below.*

O V9MEDIR é um programa do MSX-DOS 2 que mede, num MSX de verdade com um
cartucho de V9990 (GFX9000, Video9000, TRH9000, PowerGraph...), o que os
emuladores ainda não simulam ou simulam sem medida no aparelho:

- se o V9990 perde bytes quando a CPU grava na VRAM depressa (R800 e Z80,
  com a imagem ligada, no retraço, com sprites e com o blitter rodando), e
  quanto tempo cada gravação leva;
- o que o BMLL faz quando o byte baixo da contagem é 0;
- quanto tempo o blitter (LMMM, LMMV, BMLL) leva com a imagem desligada,
  dentro da imagem e no retraço, com e sem sprites;
- a última linha em que a interrupção de linha (HIRQ) dispara;
- onde gravar a paleta faz aparecer "chuvisco" na imagem;
- se a VRAM inteira (512 KiB) guarda o que foi gravado, inclusive depois de
  10 s com a imagem ligada (desde a versão 1.6). Com `/V`, o teste da VRAM
  roda sozinho, em rodadas seguidas, para pegar falhas que só aparecem com o
  aparelho quente.

Quanto mais máquinas e cartuchos forem medidos, melhor ficam os emuladores
e os jogos para o V9990. **Rode no seu MSX e mande o resultado!**

**O que já foi medido:** [FINDINGS.md](FINDINGS.md) (em inglês) resume as
diferenças entre o aparelho e o openMSX, com os números e o que fazer em
programas e emuladores. A principal: um BMLL com o byte baixo da contagem
igual a 0 copia 256 bytes a mais.

## Como rodar

Precisa de:

- um MSX com o MSX-DOS 2 ou o Nextor. O turbo R já traz o MSX-DOS 2;
  num MSX2 ou MSX2+, use um cartucho com o MSX-DOS 2 ou o Nextor (cartão SD
  etc.);
- um cartucho com o V9990;
- um disco (disquete ou cartão) com uns 10 KiB livres e sem proteção contra
  gravação.

Passos:

1. Copie [`bin/V9MEDIR.COM`](bin/V9MEDIR.COM) para o disco, de preferência
   numa pasta só dele, porque o resultado é gravado na pasta atual.
2. Dê o boot sem apertar nenhuma tecla (no turbo R, ele começa no R800) e,
   no prompt do MSX-DOS, rode `V9MEDIR`.
3. Responda, na saída de vídeo do MSX, o que o programa não detecta: o
   modelo da máquina, o cartucho do V9990 e a data e a hora (se o relógio do
   MSX estiver certo, basta Enter). Essas respostas também podem ir como
   argumentos, e aí o programa não pergunta (veja abaixo).
4. O programa pede, então, para mudar o monitor para a **saída do V9990**.
   Daqui em diante, todas as mensagens aparecem lá (e também na saída do MSX,
   para quem tem dois monitores). Aperte Enter e troque o monitor.
5. Na saída do V9990, aperte **espaço** para começar. As medidas levam cerca
   de dois minutos; não aperte nada enquanto elas rodam. A imagem vai apagar e
   piscar.
6. No fim, o programa grava a paleta a cada quadro, em cinco momentos
   diferentes, uma etapa de cada vez. Olhe a imagem (fundo azul, quadrados
   brancos) e procure pontinhos piscando na imagem ou na borda. Aperte **S**
   se viu e **N** se não viu. A primeira etapa é o controle: ali o chuvisco
   deve aparecer.
7. Aperte espaço para sair e volte o monitor para a saída do MSX. O
   resultado fica em `V9MEDIR.TXT`, na pasta atual. Desde a versão 1.4, se
   esse arquivo já existir, o programa usa o primeiro nome livre entre
   `V9MED02.TXT` e `V9MED99.TXT`, e nenhuma rodada apaga a anterior. O nome
   usado aparece na tela no fim e na segunda linha do arquivo (`Arquivo:`).

### Argumentos

Desde a versão 1.5, os argumentos substituem as perguntas do início:

```
V9MEDIR /M:modelo /C:cartucho /D:AAAA-MM-DD HH:MM
```

- `/M:texto`: modelo da máquina. Inclua o estado do turbo, se houver
  (por exemplo, `/M:SM-X HB SETSMART -41`).
- `/C:texto`: cartucho do V9990.
- `/D:texto`: data e hora; `/D` sem valor aceita o relógio do MSX.
- `/V`: roda só o teste da VRAM (grupo 5), em rodadas seguidas, até você
  segurar o **espaço** (a rodada em curso para no fim da passada). O arquivo
  é regravado depois de cada rodada; uma rodada sem erro ocupa uma linha.
  Cada rodada leva cerca de 50 s no R800 (no openMSX), 10 deles com lixo na imagem (a
  retenção).
- `/?`: mostra a ajuda.

Cada argumento é opcional: o que faltar, o programa pergunta. O valor vai
até o próximo ` /` ou o fim da linha, então pode ter espaços, mas não pode
ter ` /` (o MSX-DOS 2 tira as aspas da linha de comando). Exemplo, sem
nenhuma pergunta:

```
V9MEDIR /M:SM-X HB SETSMART -0A40 /C:TRH9000 /D
```

O programa ainda espera o Enter para mudar o monitor, o espaço para começar
e as respostas S/N do teste da paleta, que são parte da medida.

O arquivo é regravado depois de cada grupo de medidas: se algo travar, o que
já foi medido fica salvo. A última linha da saída do V9990 mostra o passo em
andamento (gravando o arquivo, trocando de CPU): se o programa travar, anote
o que estava escrito ali e na saída do MSX. O programa usa o R800 e o Z80 (troca pela BIOS) e
volta à CPU do início ao terminar. Fora do turbo R, roda só no Z80.

Os tempos precisam do temporizador do turbo R (portas E6h/E7h). Desde a
versão 1.3, o programa não olha a versão da BIOS: no começo, confere se o
contador anda no ritmo certo durante 4 quadros do V9990 e anota o resultado
na linha `Temporizador E6h/E7h`. Se andar (num turbo R ou numa máquina que o
imita, como alguns firmwares do SM-X), roda tudo. Se não, roda só os grupos
1 e 2, sem tempos.

## Como mandar o resultado

O jeito mais fácil é abrir uma
[issue com o formulário de resultado](../../issues/new?template=resultado.yml)
e colar ou anexar o `V9MEDIR.TXT` (ou `V9MEDnn.TXT`). Também vale um pull request que acrescente
o arquivo em `resultados/`, com um nome como
`<máquina>_<cartucho>_<CPU>_<seu-apelido>.txt`.

Conte também o que o arquivo não diz: modificações na máquina (turbo, mais
memória), onde o V9990 estava encaixado (slot, expansor), a versão do Nextor
e, se puder, rode duas vezes para ver se os números se repetem.

Em `resultados/` estão os resultados já recebidos e a saída do openMSX
(`openmsx-...txt`), para comparar. Nela, as respostas da paleta (S/N) vêm de
um script, não de alguém olhando a tela.

## O que cada linha diz

A primeira linha traz a versão do programa e o commit do código-fonte que
gerou o executável (por exemplo, `V9MEDIR 1.1-1a2b3c4`; o sufixo `-mod`
indica um executável compilado com mudanças sem commit). O resto do
cabeçalho traz a geração do MSX (MSXVER e os bytes 002Bh/002Ch da BIOS), o
modelo digitado, a CPU no início, a velocidade do Z80 (voltas de um laço de
35 ciclos, contando a espera do M1, em 8 quadros do V9990), o cartucho
digitado e a data e a hora.

Os tempos (`us`) vêm do temporizador do sistema do turbo R (portas E6h/E7h,
3,911 µs por passo); por isso têm uma incerteza de ±4 µs.

- `G1`: gravações da CPU na VRAM (P#0). CPU, momento (dentro da imagem, a
  partir da linha 10, ou no início do retraço), carga do V9990 (nada, 125
  sprites, 125 sprites mais um LMMV rodando) e o laço:
  - `outi`: OUTI seguidos;
  - `jogo`: o laço que grava os nomes dos tiles num jogo real (LD A,(HL),
    OUT, INC HL);
  - `jogo+2nop`: o mesmo laço com 2 NOP depois de cada OUT;
  - `jogo+2ex`: com 2 EX (SP),HL depois de cada OUT;
  - `jogo+4ex`: com 4.

  Cada caso grava 4 vezes (1024 bytes na imagem, 256 no retraço) e lê de
  volta com a imagem desligada. `erros` é o total de bytes errados (deve ser
  0). `primeiro`, `lido` e `certo` mostram o primeiro byte errado. `us` é o
  tempo da rajada mais rápida, e `ns/byte` a taxa.
- `G2`: BMLL de n bytes, com a imagem desligada. Para cada metade da VRAM
  (endereços pares e ímpares do BMLL), `gravados` diz quantos bytes do
  destino mudaram dentre os esperados, e `alem` quantos mudaram depois do
  fim. Se `alem` não for 0 com n = 256, 512 ou 1024, o chip copia bytes a
  mais (256 bytes extras aparecem como `alem=128` em cada metade).
- `G3`: tempo de cada comando, mínimo e máximo de 3, com a imagem desligada,
  dentro da imagem (a partir da linha 20) e no início do retraço, com e sem
  os 125 sprites.
- `G4 HIRQ`: para cada linha de 220 a 240, `+` se a interrupção de linha
  disparou e `-` se não.
- `G4 chuvisco`: a resposta (S/N) de cada etapa da paleta.
- `G5`: teste da VRAM. A primeira linha traz a CPU, a rodada (com `/V`) e a
  hora. Cada passada grava os 512 KiB inteiros (endereços da CPU
  `00000`–`7FFFF`) com a imagem desligada e depois lê e compara: `00`, `FF`,
  `55`, `AA`, `endereco` (o byte depende de todos os bits do endereço, para
  pegar uma linha de endereço solta ou em curto), `~ender.` (o complemento) e
  `retencao` (o padrão do endereço, lido depois de 10 s com a imagem e os
  sprites ligados). `erros` é o total de bytes errados (deve ser 0). Com
  erro: `fixos`, quantos continuam errados numa segunda leitura do bloco (os
  que somem foram da leitura, não da VRAM); `primeiro`, `lido` e `certo`, o
  primeiro byte errado; `bits`, o OU dos bits errados (um bit só aponta para
  um chip ou uma trilha); `regioes(64K)`, um bit por bloco de 64 KiB com
  erro (bit 0 = `00000`–`0FFFF`, ..., bit 7 = `70000`–`7FFFF`).

## Como compilar

Com o [MSXgl](https://github.com/aoineko-fr/MSXgl) (o binário publicado foi
feito com o commit 9f72749 e o SDCC 4.6.0):

```sh
export MSXGL_ROOT=/caminho/do/MSXgl
./build.sh
```

O programa sai em `out/v9medir.com`. O `build.sh` grava no programa a versão
e o commit atual (`source/version.h`). Para publicar um executável: faça o
commit do código, compile com a árvore limpa e faça um segundo commit só com
o `bin/V9MEDIR.COM`.

## Créditos e licença

As medidas de referência do tempo do blitter e do chuvisco da paleta são do
trabalho do Ricardo Bittencourt (ricbit) com o V9990, que gerou as melhorias
recentes do openMSX. O V9MEDIR mede no aparelho o que ainda falta confirmar.

Código e binário sob a licença
[CC BY-SA 4.0](LICENSE), a mesma do MSXgl, que vai compilado junto no
`V9MEDIR.COM`.

---

## English summary

**Findings so far:** see [FINDINGS.md](FINDINGS.md). The main one: a BMLL
whose count has a low byte of 0 copies 256 extra bytes on real hardware.

V9MEDIR is an MSX-DOS 2 program that measures the V9990 (GFX9000,
Video9000, TRH9000, PowerGraph...) on real MSX hardware: lost bytes and
timing of fast CPU writes to VRAM, the BMLL behaviour when the low byte of
the count is 0, blitter command timing (display off, active display,
retrace; with and without sprites), the last line where the line interrupt
fires, and where palette writes cause visible "snow". Since version 1.6 it
also tests the whole 512 KiB VRAM (fixed patterns, an address pattern and its
complement, and retention after 10 s with the display on); `V9MEDIR /V` runs
only that test, round after round until you hold space, to catch faults that
show up once the hardware is warm.

To run it: copy [`bin/V9MEDIR.COM`](bin/V9MEDIR.COM) to an MSX-DOS 2 or
Nextor disk and run `V9MEDIR` (the prompts are in Portuguese):

1. On the MSX video output, type the machine model, the V9990 cartridge and
   the date (Enter keeps the clock's date). Since version 1.5 these can be
   given as arguments instead, and the program won't ask:
   `V9MEDIR /M:model /C:cartridge /D:YYYY-MM-DD HH:MM` (`/D` alone keeps
   the clock's date, `/?` shows help). A value runs until the next ` /`, so
   it may contain spaces, e.g. `V9MEDIR /M:SM-X HB SETSMART -41 /C:TRH9000 /D`.
2. Press Enter and switch your monitor to the **V9990 output**. From then on
   every message is shown there.
3. Press **space** to start. Do not press anything for about a minute.
4. Palette test, five stages: press **S** if you see flickering dots in the
   image or border, **N** if you don't. Stage 1 is the control and should
   show snow.
5. Press space to exit. Results are in `V9MEDIR.TXT` in the current
   directory. Since version 1.4, if that file already exists, the program
   uses the first free name from `V9MED02.TXT` to `V9MED99.TXT`, so no run
   overwrites another; the name is shown at the end and on the file's
   second line.

Please send the file through an
[issue with the result form](../../issues/new?template=resultado.yml) or a
pull request adding it to `resultados/`. Timing needs the turbo R system
timer (ports E6h/E7h). Since version 1.3 the program checks that the timer
counts at the right rate over 4 V9990 frames instead of trusting the BIOS
version, so it also times on machines that emulate it. Without it, only the
write-error test and the BMLL test run.
