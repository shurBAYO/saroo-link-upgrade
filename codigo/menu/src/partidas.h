// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
#ifndef PARTIDAS_H
#define PARTIDAS_H
#define PARTIDAS 250
struct partida {
	char nombre[12], nota[11], juego[17];
	unsigned char idioma;
	unsigned short hueco, bloque;  // hueco: the game's place in SS_SAVE.BIN; 0: the memory cartridge
	unsigned int fecha, largo;
};
#define partidas ((struct partida *)0x22A20000)  // free cartridge memory, past partidas.c's own
int par_lista(void), par_copia(struct partida *p, char *donde), par_borra(struct partida *p), par_deshaz(void);
void par_dia(unsigned int minutos, char *s);
#endif
