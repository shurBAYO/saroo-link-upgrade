// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// The .BUP files of the card that go into a game (meter.c), and putting one in (partidas.c).
struct bup { char ruta[144], id[16], nombre[12], nota[12]; unsigned int fecha, largo, libre[16]; };
int bups_de(const char *id);                 // how many are of this game, by its disc's number
struct bup *bup(int i);                      // of the game bups_de was last asked about
void bup_apunta(const char *ruta, const char *id, const char *nombre, const char *nota, unsigned int fecha, unsigned int largo);
enum { METE_BIEN, METE_ARCHIVO, METE_SITIO, METE_NOMBRE, METE_COPIA, METE_MAL };
int par_mete(const char *ruta, const char *id, char *copia);  // copia (48): where the one that was there is kept, "" none
