# Resultados

Um arquivo por rodada, com o nome `<máquina>_<cartucho>_<CPU>_<apelido>.txt`.

- `openmsx-22.0-345-pr2298_FS-A1ST_TRH9000.txt`: o openMSX 22.0-345 com o
  PR #2298 (tempo do blitter medido no aparelho), no `Panasonic_FS-A1ST` com
  `-ext gfx9000`. As respostas da paleta (S/N) vieram de um script, não de
  alguém olhando a tela. É a referência do emulador: o que interessa é a
  diferença para o aparelho.
- `Panasonic-FS-A1ST_TRH9000_turboR_djogopatrao.txt`: FS-A1ST sem
  modificações, TRH9000, Nextor num cartão, V9MEDIR 1.2-79b8d01
  (2026-12-10). Diferenças para o openMSX: nenhum byte perdido; com a
  imagem ligada, o R800 grava na VRAM 11% mais devagar sem sprites e 43%
  mais devagar com 125 sprites; o BMLL com o byte baixo da contagem igual a
  0 copia 256 bytes a mais; o tempo do blitter e a HIRQ batem.
- `SM-X-HB_TRH9000_Z80-3.58MHz_djogopatrao.txt`, `..._Z80-5.37MHz_...` e
  `..._Z80-8.06MHz_...`: SM-X HB (firmware OCM-PLD), TRH9000, Nextor num
  cartão CF (Carnivore2), V9MEDIR 1.5-fa001cd (2026-12-10). A velocidade foi
  ajustada antes de cada rodada com o `SETSMART` do KdL: `-3F03`, `-3F41`
  (Turbo Pana) e `-3F0A` (o padrão ao ligar, com o barramento dos cartuchos
  a 10,74 MHz). O SM-X imita o temporizador do turbo R. Nenhum byte perdido
  em nenhuma velocidade; a 3,58 MHz, os tempos de gravação são os do Z80 do
  FS-A1ST; o BMLL copia os mesmos 256 bytes a mais; o chuvisco no início do
  retraço vertical não apareceu (no FS-A1ST, que rodou esse teste no R800,
  apareceu). `SETSMART -40` (barramento a 3,58 MHz) travou o MSX com o
  DOS na Carnivore2.
- `SM-X-HB_TRH9000_Z80-8.06MHz-bus3.58MHz_djogopatrao.txt`: o mesmo SM-X,
  com `SETSMART -400A` (CPU a 8,06 MHz, barramento dos cartuchos a 3,58 MHz)
  e o DOS no cartão SD interno, sem a Carnivore2 (que trava nessa troca).
  Todos os números iguais aos da rodada de 8,06 MHz com o barramento a
  10,74 MHz, dentro de um ou dois passos do temporizador. O relógio do MSX
  estava em 1980.
