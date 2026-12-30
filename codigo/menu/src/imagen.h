// SATURNET - Copyright (C) 2026 shurBAYO. SPDX-License-Identifier: GPL-3.0-only
// A .jpg or .png into a cover (imagen.c): 256 colours (b, g, r, 0: cover.bin's) and w x h points, w a multiple of 8.
#ifndef IMAGEN_H
#define IMAGEN_H
#define IMG_W 128
#define IMG_H 192
#define IMG_SALE (1024 + IMG_W * IMG_H)
enum { IMG_CORTADA = -1, IMG_ROTA = -2, IMG_RARA = -3, IMG_GRANDE = -4, IMG_PARADA = -5 };
typedef int img_lee(int donde, int n, unsigned char *a);  // how many it read
typedef int img_sigue(void);                              // 0: leave it
// buf: where the file is read, in pieces of trozo (whole sectors); mem: to work in, the faster the better
int imagen(img_lee *lee, img_sigue *sigue, unsigned char *buf, int trozo, unsigned char *mem, int cabe, unsigned char *sale, int *w, int *h);
#endif
