#ifndef V9MEDIR_MSXGL_CONFIG_H
#define V9MEDIR_MSXGL_CONFIG_H

#define V9_USE_MODE_P1 TRUE
#define V9_USE_MODE_P2 FALSE
#define V9_USE_MODE_B0 FALSE
#define V9_USE_MODE_B1 FALSE
#define V9_USE_MODE_B2 FALSE
#define V9_USE_MODE_B3 FALSE
#define V9_USE_MODE_B4 FALSE
#define V9_USE_MODE_B5 FALSE
#define V9_USE_MODE_B6 FALSE
#define V9_USE_MODE_B7 FALSE
// TRUE, como no MSXgl: as rotinas da biblioteca ficam protegidas. As medidas
// usam Reg() (main.c), que não religa as interrupções dentro dos trechos com DI.
#define V9_INT_PROTECT TRUE
#define V9_PALETTE_MODE V9_PALETTE_RGB_24

#endif
