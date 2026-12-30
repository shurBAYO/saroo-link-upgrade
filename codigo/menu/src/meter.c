// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// Which .BUP files the card has, and of which game: partidas.ps1 looks on a computer (a Saturn cannot see a folder of the
// card), and each copy made on the TV is added here.
#include "main.h"
int sd_escribe(char *name, int offset, int size, void *buf);  // link_menu.c
#include "meter.h"

#define LISTA "/SAROO/partidas.dat"
#define B ((struct bup *)0x22C00000)  // free cartridge memory
#define MAX 1024
_Static_assert(sizeof(struct bup) == 256, "as partidas.ps1 writes it");

static int n = -1, suyas[128], hay;

static void lee(void)
{
	n = read_file(LISTA, 0, MAX * sizeof(struct bup), B);
	n = n < 0 ? 0 : n / (int)sizeof(struct bup);
	for (int i = 0; i < n; i++) B[i].ruta[143] = B[i].nombre[11] = B[i].nota[11] = 0;
}

int bups_de(const char *id)
{
	if (n < 0) lee();
	hay = 0;
	if (id[0] <= ' ') return 0;
	for (int i = 0; i < n && hay < 128; i++) if (!strncmp(B[i].id, id, 8)) suyas[hay++] = i;  // the SAROO itself goes by 8
	return hay;
}
struct bup *bup(int i) { return &B[suyas[i]]; }

void bup_apunta(const char *ruta, const char *id, const char *nombre, const char *nota, unsigned int fecha, unsigned int largo)
{
	if (n < 0) lee();
	if (n >= MAX || id[0] <= ' ') return;
	for (int i = 0; i < n; i++) if (!strncmp(B[i].ruta, ruta, 143)) return;
	struct bup *b = &B[n];
	memset(b, 0, sizeof *b);
	strcpy(b->ruta, ruta);
	memcpy(b->id, (void *)id, 16), memcpy(b->nombre, (void *)nombre, 11), memcpy(b->nota, (void *)nota, 10);
	b->fecha = fecha, b->largo = largo;
	if (sd_escribe(LISTA, -1, (n + 1) * (int)sizeof *b, B) == (n + 1) * (int)sizeof *b) n++;
}
