// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// The card's saves on the TV: seen, copied to the card as .BUP files (the format of Pseudo Saturn Kai and SatSaver) and
// deleted. Part of game_save.c (ajustes.py puts it at its end): the SAROO's own routines do the work, on its own files.
//   SS_SAVE.BIN: 64 KB a game (the console's memory, one each), the games' numbers in the first 64 KB, 16 bytes each.
//   SS_MEMS.BIN: 8 MB for all of them (the memory cartridge), 448 names after the first KB.
#include "partidas.h"
#include "meter.h"
#define LEJOS __attribute__((section(".lejos")))  // ajustes.py: after the fonts, there is room

#define P_DATOS ((u8 *)0x22800000)  // free cartridge memory: a .BUP (64 bytes and up to 480 KB),
#define P_OTRA  ((u8 *)0x22900000)  // the same read back,
#define P_HUECO ((u8 *)0x22A00000)  // a game's 64 KB
#define P_INDICE ((u8 *)0x22A10000)  // the first 64 KB of SS_SAVE.BIN
#define MAXIMO (480 * 1024)
#define SAVES "/SAROO/SS_SAVE.BIN"
#define MEMSF "/SAROO/SS_MEMS.BIN"

static struct partida quitada;  // the last one deleted: its data stays in P_DATOS
static int hay_quitada;

static void p_apunta(struct partida *p, const u8 *b, int hueco, int bloque)
{
	memcpy(p->nombre, (void *)b, 11);
	memcpy(p->nota, (void *)(b + 0x10), 10);
	p->nombre[11] = p->nota[10] = 0;
	p->idioma = b[0x1b];
	p->fecha = *(u32 *)(b + 0x1c);
	p->largo = *(u32 *)(b + 0x0c);
	p->hueco = hueco, p->bloque = bloque;
}

int par_lista(void)  // how many, into partidas; < 0: a file could not be read
{
	int n = 0, k;
	if (read_file(SAVES, 0, 0x10000, P_INDICE) != 0x10000 || memcmp(P_INDICE, "Saroo Save File", 15)) return -1;
	for (int h = 1; h < 4096 && *(u32 *)(P_INDICE + h * 16) && n < PARTIDAS; h++) {
		if (read_file(SAVES, h * 0x10000, 0x10000, P_HUECO) != 0x10000) break;
		if (*(u32 *)P_HUECO != 0x5361726f) continue;  // a game that has not saved yet
		int b = *(u16 *)(P_HUECO + 0x3e);
		for (k = 0; b && b < 512 && k < 256 && n < PARTIDAS; k++) {
			struct partida *p = &partidas[n++];
			p_apunta(p, P_HUECO + b * 128, h, b);
			memcpy(p->juego, P_INDICE + h * 16, 16);
			p->juego[16] = 0;
			b = *(u16 *)(P_HUECO + b * 128 + 0x3e);
		}
	}
	if (read_file(MEMSF, 0, 0x2000, P_HUECO) != 0x2000 || memcmp(P_HUECO, "SaroMems", 8)) return n;
	for (k = 0; k < 448 && n < PARTIDAS; k++) {
		u8 *e = P_HUECO + 1024 + k * 16;
		int b = *(u16 *)(e + 14);
		if (!e[0] || b < 8 || b >= 8064 || read_file(MEMSF, b * 1024, 64, P_HUECO + 0x3000) != 64) continue;
		struct partida *p = &partidas[n++];
		p_apunta(p, P_HUECO + 0x3000, 0, b);
		p->juego[0] = 0;
	}
	return n;
}

// The game's 64 KB where the SAROO keeps them, and its next write goes there too. True: the save is where it was seen.
static int p_abre(struct partida *p)
{
	u8 *b;
	bup_dev = p->hueco ? 0 : 1;
	msav_blk = mblk_start = mblk_end = mblk_bmp[0] = mblk_bmp[1] = 0;
	if (p->hueco) {
		strcpy((void *)(TMPBUFF_ADDR + 0x10), p->juego);
		SS_ARG = 0, SS_CMD = SSCMD_LSAVE;
		while (SS_CMD);
		if (SS_ARG || *(u32 *)BUP_MEM_ADDR != 0x5361726f) return 0;
	}
	if (!p->bloque) return 1;  // only the place
	b = get_block_addr(START_BLOCK | p->bloque);
	return !strncmp((char *)b, p->nombre, 11) && *(u32 *)(b + 0x0c) == p->largo && p->largo && p->largo <= (p->hueco ? 0x10000 : MAXIMO);
}

static void p_cierra(void)
{
	msav_blk = mblk_start = mblk_end = 0;  // the game starts from nothing read
}

// The save's data and its .BUP header into P_DATOS.
static int p_carga(struct partida *p)
{
	u8 *h = P_DATOS;
	if (!p_abre(p)) return 0;
	memset(h, 0, 64);
	memcpy(h, "Vmem", 4);
	memcpy(h + 0x10, p->nombre, 11);
	memcpy(h + 0x1c, p->nota, 10);
	h[0x27] = p->idioma;
	*(u32 *)(h + 0x28) = p->fecha;
	*(u32 *)(h + 0x2c) = p->largo;
	*(u16 *)(h + 0x30) = (p->largo + 63) / 64;
	*(u32 *)(h + 0x34) = p->fecha;
	access_data(p->bloque, P_DATOS + 64, 0);
	return 1;
}

// A copy on the card, read back. The file's name into donde (48); 0: could not. Never over another one.
int par_copia(struct partida *p, char *donde)
{
	int n, i, largo = 64 + p->largo;
	hay_quitada = 0;  // its data goes
	if (!p_carga(p)) return 0;
	for (n = 1; n < 100; n++) {
		snprintf(donde, 48, n == 1 ? "/SAROO/partidas/%s.BUP" : "/SAROO/partidas/%s_%d.BUP", p->nombre, n);
		for (i = 16; donde[i] != '.' && donde[i]; i++) {
			int c = donde[i];
			if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) donde[i] = '_';
		}
		if (read_file(donde, 0, largo, P_OTRA) == largo && !memcmp(P_OTRA, P_DATOS, largo)) return 1;  // this very one is there
		if (read_file(donde, 0, 4, P_OTRA) < 0) break;
	}
	if (n == 100 || sd_escribe(donde, -1, largo, P_DATOS) != largo) return 0;
	memset(P_OTRA, 0x55, largo);
	if (read_file(donde, 0, largo, P_OTRA) != largo || memcmp(P_OTRA, P_DATOS, largo)) return 0;
	if (p->hueco) bup_apunta(donde, p->juego, p->nombre, p->nota, p->fecha, p->largo);  // it can go back in from the game's options
	return 1;
}

// After par_copia of the same one: its data is in P_DATOS. 0: nothing was deleted.
int par_borra(struct partida *p)
{
	int ok, last;
	// The SAROO deletes by the name's beginning: "SAVE" could take "SAVE2" with it. Only when it finds this very one.
	ok = p_abre(p) && find_save(p->nombre, 0, &last) == p->bloque && !sro_bup_delete(bup_dev, p->nombre);
	p_cierra();
	if (ok) quitada = *p, hay_quitada = 1;
	return ok;
}

int par_deshaz(void)  // the last one deleted, back
{
	BUPDIR d;
	struct partida p = quitada;
	int ok;
	if (!hay_quitada) return 0;
	p.bloque = 0;
	memset(&d, 0, sizeof d);
	memcpy(d.file_name, quitada.nombre, 11);
	memcpy(d.comment, quitada.nota, 10);
	d.language = quitada.idioma, d.date = quitada.fecha, d.data_size = quitada.largo;
	ok = p_abre(&p) && !sro_bup_write(bup_dev, &d, P_DATOS + 64, 1);
	p_cierra();
	if (ok) hay_quitada = 0;
	return ok;
}

void par_dia(u32 minutos, char *s)  // "27/12/26" from the minutes since 1980
{
	static const u8 meses[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	int d = minutos / 1440, a = 1980, m = 0, n;
	for (;; a++, d -= n) if (d < (n = a & 3 ? 365 : 366)) break;
	for (;; m++, d -= n) if (d < (n = meses[m] + (m == 1 && !(a & 3)))) break;
	snprintf(s, 12, "%02d/%02d/%02d", d + 1, m + 1, a % 100);
}

// A .BUP of the card into a game's memory, where the SAROO keeps it. One of that name already there is copied to the card
// first, and comes back if the new one does not go in.
LEJOS int par_mete(const char *ruta, const char *id, char *copia)
{
	BUPDIR d;
	struct partida p, v;
	int b, r, last, largo, tenia = 0;
	copia[0] = 0;
	if (read_file((char *)ruta, 0, 64, P_OTRA) != 64 || memcmp(P_OTRA, "Vmem", 4)) return METE_ARCHIVO;
	largo = *(u32 *)(P_OTRA + 0x2c);
	if (largo <= 0 || largo > MAXIMO || P_OTRA[0x10] <= ' ' || read_file((char *)ruta, 0, 64 + largo, P_OTRA) != 64 + largo) return METE_ARCHIVO;
	memset(&d, 0, sizeof d);
	memcpy(d.file_name, P_OTRA + 0x10, 11);
	memcpy(d.comment, P_OTRA + 0x1c, 10);
	d.language = P_OTRA[0x27], d.date = *(u32 *)(P_OTRA + 0x28), d.data_size = largo;
	memset(&p, 0, sizeof p);
	memcpy(p.juego, (void *)id, 16);
	memcpy(p.nombre, d.file_name, 11);
	p.hueco = largo <= 0xf000;  // else it can only be the memory cartridge's
	if (!p_abre(&p)) {  // a game that never saved: its memory is made here
		if (SS_ARG || *(u32 *)BUP_MEM_ADDR) { p_cierra(); return METE_MAL; }
		sro_bup_format(0);
		memcpy((u8 *)BUPMEM->gameid, p.juego, 16);
		bup_update(BUPSAVE);
	}
	if (!p.hueco && (MEMS->magic0 != 0x5361726f || MEMS->magic1 != 0x4d656d73)) { p_cierra(); return METE_MAL; }
	b = find_save(p.nombre, 0, &last);
	if (b > 0) {
		u8 *q = get_block_addr(START_BLOCK | b);
		if (strncmp((char *)q, p.nombre, 11)) { p_cierra(); return METE_NOMBRE; }  // the SAROO would take one for the other
		v = p;
		p_apunta(&v, q, p.hueco, b);
		if (!par_copia(&v, copia) || !par_borra(&v)) { p_cierra(); return METE_COPIA; }
		tenia = 1;
	}
	r = -1;
	if (read_file((char *)ruta, 0, 64 + largo, P_OTRA) == 64 + largo && p_abre(&p)) r = sro_bup_write(bup_dev, &d, P_OTRA + 64, 1);
	if (!r) {  // read back from the card
		p_cierra();
		r = !p_abre(&p) || (b = find_save(p.nombre, 0, &last)) <= 0 || access_data(b, P_OTRA + 64, 1) ? -1 : 0;
	}
	p_cierra();
	if (r) {
		if (tenia) par_deshaz();
		return r == BUP_NOT_ENOUGH_MEMORY ? METE_SITIO : METE_MAL;
	}
	hay_quitada = 0;  // its name is taken again: what was there is in its copy
	return METE_BIEN;
}
