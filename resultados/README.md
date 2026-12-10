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
