// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// The menu's settings kept by the Saturn itself in the SAROO's saroocfg.txt, with no ESP32 (see ajustes_sd.c).
int cfg_abre(void);                           // reads the file: 0, or why not (CFG_*)
int cfg_valor(const char *key, int fallback);  // a number of [global], as last read or written
int cfg_pon(const char *key, int value);       // changes it on the card, and reads it back: 0 or CFG_*
int sd_hay(char *name);                        // is there such a file, with something in it?
const unsigned char *sd_textos(int lang);      // /SAROO/idiomas/<lang>.bin, or 0
enum { CFG_LEER = 1, CFG_GRANDE, CFG_COPIA, CFG_ESCRIBIR, CFG_PERDIDO };
int cfg_exmem(const char *id);                 // the RAM cartridge a game gets: 0 none, 1 1 MB, 2 4 MB, 3 4 MB and the rest of the SAROO's; < 0: not read
int cfg_pon_exmem(const char *id, const char *juego, int v);  // 0 or CFG_*. id: the disc's, 16 characters
