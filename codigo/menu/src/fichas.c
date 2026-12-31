// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// Favourites and cheats, kept on the card by the Saturn itself: they need no adapter and no Internet.
//   /SAROO/saturnet.dat  ours: 16 bytes of heading ("SNJU", version), then a 160-byte record a game
//   /SAROO/trucos.bin    every list of cheats, made on a computer by trucos.py: "SNTR", how many lists; 80 bytes a
//                        list (name 64, offset, length, cheats, 0); a list: name 44, codes, and 8 bytes a code
// This file runs from the space after the fonts (ldscript: .fuera), not from the menu's 128 KB.
#include "main.h"
#include "fichas.h"
int sd_escribe(char *name, int offset, int size, void *buf);  // link_menu.c

#define DAT "/SAROO/saturnet.dat"
#define LISTAS "/SAROO/trucos.bin"
#define SOBRES "/SAROO/sobre.dat"  // ours: 4096 bytes a game (name 64, language, title 64, text), Wikipedia's words
#define FICHAS_MAX 400
// Free cartridge memory (the FPGA's "8 MB free space"), read and written past the cache: the SAROO's MCU uses it too.
#define F ((struct ficha *)0x22B00010)
#define F_CAB ((u32 *)0x22B00000)
#define PRUEBA ((u8 *)0x22B10000)
#define INDICE ((u8 *)0x22B20000)
#define INDICE_MAX 0x8000
#define LISTA ((u8 *)0x22B30000)
#define LISTA_MAX 0x10000
#define UNO ((u8 *)0x22B40000)
#define SOBRE 4096

struct ficha { char juego[64], lista[64]; u8 puesto[16]; u32 fav, n, sobre, idioma; };  // sobre: its place in SOBRES + 1
// fichas.ps1's, made on a computer: what each folder of the card is, and what its owner says of that copy
#define DISCOS "/SAROO/discos.dat"
#define DD ((struct disco *)0x22B90000)
struct disco { char juego[64], id[16], nombre[64], nota[96]; u32 estado, libre[3]; };
_Static_assert(sizeof(struct disco) == 256, "as fichas.ps1 writes it");
struct lista { char nombre[64]; u32 donde, largo, trucos, cero; };
_Static_assert(sizeof(struct ficha) == 160 && sizeof(struct lista) == 80, "as they are on the card");

static int fichas, listas, leido, discos;
static int elegidas[LISTAS_MAX], n_elegidas;
static struct ficha *esta;          // trucos_de's game, 0: none kept
static u8 *cual[TRUCOS_MAX];        // its cheats in LISTA
static int n_trucos;

static int igual(const char *a, const char *b, int n)
{
	while (n-- && *a == *b) if (!*a++) return 1; else b++;
	return n < 0;
}
static void pon(char *d, const char *s, int n) { while (--n > 0 && *s) *d++ = *s++; while (n-- >= 0) *d++ = 0; }

void fichas_lee(void)
{
	leido = 1, fichas = listas = 0;
	int n = read_file(DAT, 0, 16 + FICHAS_MAX * sizeof(struct ficha), F_CAB);
	if (n >= 16 && F_CAB[0] == 0x534E4A55 && F_CAB[1] == 1) fichas = (n - 16) / sizeof(struct ficha);
	for (int i = 0; i < fichas; i++) F[i].juego[63] = F[i].lista[63] = 0;
	n = read_file(DISCOS, 0, FICHAS_MAX * sizeof(struct disco), DD);
	discos = n < 0 ? 0 : n / (int)sizeof(struct disco);
	for (int i = 0; i < discos; i++) DD[i].juego[63] = DD[i].nombre[63] = DD[i].nota[95] = 0;
	n = read_file(LISTAS, 0, INDICE_MAX, INDICE);
	if (n < 8 || *(u32 *)INDICE != 0x534E5452) return;
	listas = *(u32 *)(INDICE + 4);
	if (listas > (INDICE_MAX - 8) / (int)sizeof(struct lista) || 8 + listas * (int)sizeof(struct lista) > n) listas = 0;
}
static struct lista *la(int i) { return (struct lista *)(INDICE + 8) + i; }

static struct ficha *busca(const char *juego)
{
	if (!leido) fichas_lee();
	for (int i = 0; i < fichas; i++) if (igual(F[i].juego, juego, 63)) return &F[i];
	return 0;
}

// A record on the card, and read back. A new one goes at the end; the first of all makes the file.
static int guarda(struct ficha *f)
{
	int i = f - F, nueva = i == fichas, k = sizeof *f;
	int todo = 16 + (fichas + nueva) * k;  // the whole of it, as the settings
	if (!fichas) F_CAB[0] = 0x534E4A55, F_CAB[1] = 1, F_CAB[2] = F_CAB[3] = 0;
	if (sd_escribe(DAT, -1, todo, F_CAB) != todo) return 1;
	for (int b = 0; b < k; b++) PRUEBA[b] = ~((u8 *)f)[b];
	if (read_file(DAT, 16 + i * k, k, PRUEBA) != k || memcmp(PRUEBA, f, k)) return 1;
	if (nueva) fichas++;
	return 0;
}
static struct ficha *nueva(const char *juego)
{
	if (fichas >= FICHAS_MAX) return 0;
	struct ficha *f = &F[fichas];
	memset(f, 0, sizeof *f);
	pon(f->juego, juego, 64);
	return f;
}

int ficha_fav(const char *juego) { struct ficha *f = busca(juego); return f && f->fav == 1; }
int ficha_pon_fav(const char *juego, int si)
{
	struct ficha *f = busca(juego);
	if (!f && !(f = nueva(juego))) return 1;
	u32 antes = f->fav;
	f->fav = si;
	if (!guarda(f)) return 0;
	f->fav = antes;
	return 1;
}

void fichas_marca(volatile u8 *bits)
{
	int *lugar = (int *)(IMGINFO_ADDR + 4), total = LE32((u8 *)IMGINFO_ADDR);
	if (!leido) fichas_lee();
	for (int i = 0; i < 256; i++) bits[i] = 0;
	for (int k = 0; k < fichas; k++) {
		if (F[k].fav != 1) continue;
		int n = 0;
		while (F[k].juego[n]) n++;
		for (int i = 0; i < total && i < 2048; i++) {
			const char *s = (const char *)IMGINFO_ADDR + LE32(&lugar[i]);
			if (igual(s, F[k].juego, n) && (!s[n] || s[n] == '/' || n == 63)) bits[i / 8] |= 1 << (i & 7);
		}
	}
}

// ---------------------------------------------------------------- what the game is

int sobre_lee(const char *juego, int idioma, char *titulo, char *texto)
{
	struct ficha *f = busca(juego);
	if (!f || !f->sobre || f->sobre > FICHAS_MAX || f->idioma != (u32)idioma) return 0;
	if (read_file(SOBRES, (f->sobre - 1) * SOBRE, SOBRE, UNO) != SOBRE) return 0;
	UNO[63] = UNO[131] = UNO[SOBRE - 1] = 0;
	if (!igual((char *)UNO, juego, 63) || *(u32 *)(UNO + 64) != (u32)idioma || !UNO[132]) return 0;
	pon(titulo, (char *)UNO + 68, 64);
	pon(texto, (char *)UNO + 132, 3840);
	return 1;
}
void sobre_guarda(const char *juego, int idioma, const char *titulo, const char *texto)
{
	struct ficha *f = busca(juego);
	u32 sitio = f && f->sobre && f->sobre <= FICHAS_MAX ? f->sobre : 0;
	if (!sitio) for (int i = 0; i < fichas; i++) if (F[i].sobre > sitio && F[i].sobre <= FICHAS_MAX) sitio = F[i].sobre;
	if (!(f && f->sobre)) sitio++;
	if (sitio > FICHAS_MAX || (!f && !(f = nueva(juego)))) return;
	memset(UNO, 0, SOBRE);
	pon((char *)UNO, juego, 64);
	*(u32 *)(UNO + 64) = idioma;
	pon((char *)UNO + 68, titulo, 64);
	pon((char *)UNO + 132, texto, 3840);
	if (sd_escribe(SOBRES, (sitio - 1) * SOBRE, SOBRE, UNO) != SOBRE) return;
	u32 s = f->sobre, l = f->idioma;
	f->sobre = sitio, f->idioma = idioma;
	if (guarda(f)) f->sobre = s, f->idioma = l;
}

// ---------------------------------------------------------------- the cheats

static int carga(const char *nombre)  // a list into LISTA, by its name: its cheats
{
	n_trucos = 0;
	for (int i = 0; i < listas; i++) {
		struct lista *l = la(i);
		if (!igual(l->nombre, nombre, 63)) continue;
		int largo = l->largo, at = 0;
		if (largo > LISTA_MAX || read_file(LISTAS, l->donde, largo, LISTA) != largo) return 0;
		while (n_trucos < TRUCOS_MAX && at + 48 <= largo) {
			u32 codigos = *(u32 *)(LISTA + at + 44);
			if (codigos > CODIGOS_MAX || at + 48 + (int)codigos * 8 > largo) break;
			LISTA[at + 43] = 0;
			cual[n_trucos++] = LISTA + at;
			at += 48 + codigos * 8;
		}
		return n_trucos;
	}
	return 0;
}

int trucos_de(const char *juego, int *puestos)
{
	*puestos = n_trucos = 0;
	esta = busca(juego);
	if (!esta || !esta->lista[0] || !carga(esta->lista) || esta->n != (u32)n_trucos) {
		esta = 0;  // none, or the card's lists changed since: which was on is not known any more
		return n_trucos = 0;
	}
	for (int i = 0; i < n_trucos; i++) *puestos += esta->puesto[i / 8] >> (i & 7) & 1;
	return n_trucos;
}
const char *truco(int i, int *puesto)
{
	*puesto = esta->puesto[i / 8] >> (i & 7) & 1;
	return (const char *)cual[i];
}
int truco_cambia(int i)
{
	if (!esta || i < 0 || i >= n_trucos) return 1;
	esta->puesto[i / 8] ^= 1 << (i & 7);
	if (!guarda(esta)) return 0;
	esta->puesto[i / 8] ^= 1 << (i & 7);
	return 1;
}

int trucos_hay(void) { if (!leido) fichas_lee(); return listas; }
const char *trucos_lista(int i) { return la(elegidas[i])->nombre; }

static int letra(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : 0; }
static const char *palabra(const char *s, char *p)  // the next word of s, outside brackets, into p; 0: no more
{
	int n = 0, dentro = 0;
	for (; *s; s++) {
		if (*s == '(' || *s == '[') dentro++;
		int c = dentro || *s == '\'' ? 0 : letra(*s);
		if ((*s == ')' || *s == ']') && dentro) dentro--;
		if (c && n < 23) p[n++] = c;
		else if (!c && n && *s != '\'') break;
	}
	p[n] = 0;
	return n ? s : 0;
}
static int tiene(const char *s, const char *q)
{
	char p[24];
	while ((s = palabra(s, p))) if (igual(p, q, 24)) return 1;
	return 0;
}

int trucos_busca(const char *juego)
{
	int nota[LISTAS_MAX];
	n_elegidas = 0;
	if (!leido) fichas_lee();
	for (int i = 0; i < listas; i++) {
		char p[24];
		int van = 0, estan = 0, sobran = 0;
		const char *s = juego;
		la(i)->nombre[63] = 0;
		while ((s = palabra(s, p))) {
			int peso = p[1] && p[2] ? 3 : 1;  // "the" counts, a loose letter hardly
			van += peso;
			if (tiene(la(i)->nombre, p)) estan += peso;
		}
		for (s = la(i)->nombre; (s = palabra(s, p));) sobran += !tiene(juego, p);
		if (!estan || estan * 2 < van || estan < 3) continue;
		int n = estan * 16 - sobran, at = n_elegidas;
		const char *a = juego, *b = la(i)->nombre;  // the same region first: another's addresses do not serve
		while (*a && *a != '(') a++;
		while (*b && *b != '(') b++;
		int r = 0;
		while (a[r] && a[r] == b[r] && a[r] != ')') r++;
		if (a[r] == ')' && b[r] == ')') n += 8;
		while (at && nota[at - 1] < n) at--;
		if (at >= LISTAS_MAX) continue;
		if (n_elegidas < LISTAS_MAX) n_elegidas++;
		for (int k = n_elegidas - 1; k > at; k--) nota[k] = nota[k - 1], elegidas[k] = elegidas[k - 1];
		nota[at] = n, elegidas[at] = i;
	}
	return n_elegidas;
}

int trucos_coge(const char *juego, int i)
{
	struct ficha *f = busca(juego), antes;
	if (i < 0 || i >= n_elegidas || !carga(la(elegidas[i])->nombre)) return 1;
	if (!f && !(f = nueva(juego))) return 1;
	memcpy(&antes, f, sizeof antes);
	pon(f->lista, la(elegidas[i])->nombre, 64);
	memset(f->puesto, 0, 16);
	f->n = n_trucos;
	if (!guarda(f)) return 0;
	memcpy(f, &antes, sizeof antes);
	return 1;
}

// The agent's list (ss-agent/agent.S: cheats): (type << 28 | address, value) pairs, 0 ends it. Only what it can do: 16
// bits (1, an even address) and 8 (3), in the console's work RAM. trucos.py left the rest out; the card is not trusted.
int trucos_prepara(const char *juego, volatile unsigned *donde)
{
	int n = 0, puestos;
	donde[0] = 0;
	for (int i = 0, k = trucos_de(juego, &puestos); puestos && i < k; i++) {
		if (!(esta->puesto[i / 8] >> (i & 7) & 1)) continue;
		u32 *c = (u32 *)(cual[i] + 48), m = *(u32 *)(cual[i] + 44);
		for (; m--; c += 2) {
			u32 tipo = c[0] >> 28, a = c[0] & 0x0fffffff;
			int ram = (a >= 0x200000 && a < 0x300000) || (a >= 0x6000000 && a < 0x6100000);
			if (!ram || !(tipo == 3 || (tipo == 1 && !(a & 1))) || n >= CODIGOS_MAX) continue;
			donde[n * 2] = c[0], donde[n * 2 + 1] = c[1], n++;
			donde[n * 2] = 0;
		}
	}
	return n;
}

// ---------------------------------------------------------------- the disc's number

#define SERIES "/SAROO/series.dat"   // ours: 80 bytes a game (name 64, number 16), of those that were started
#define CUE ((u8 *)0x22B44000)
#define VISTA ((volatile u32 *)0x22B46000)  // "VISA", name, number: written as a game starts, lives through a reset
#define SYS(n) (*(volatile u8 *)(SYSINFO_ADDR + (n)))

static int cabeza(char *ruta, char *id)  // the first sector of a disc's file
{
	if (read_file(ruta, 0, 256, CUE + 0x1000) != 256) return 0;
	u8 *p = CUE + 0x1000;
	if (memcmp(p, "SEGA SEGASATURN ", 16)) p += 16;  // 2352-byte sectors
	if (memcmp(p, "SEGA SEGASATURN ", 16)) return 0;
	memcpy(id, p + 0x20, 16);
	id[16] = 0;
	return 1;
}

static struct disco *disco(const char *juego)
{
	if (!leido) fichas_lee();
	for (int i = 0; i < discos; i++) if (igual(DD[i].juego, juego, 63)) return &DD[i];
	return 0;
}

static int en_carpeta(const char *dir, const char *juego, char *id)
{
	char ruta[300], fich[128];
	int d = 0, j = 0, n, k = 0;
	while (dir[d]) d++;
	while (juego[j]) j++;
	if (d + j * 2 + 24 > 230) return 0;  // the SAROO's box for a name
	snprintf(ruta, sizeof ruta, "/SAROO/ISO/%s%s/%s.cue", dir, juego, juego);
	n = read_file(ruta, 0, 2048, CUE);
	if (n > 0) {
		CUE[n < 2048 ? n : 2047] = 0;
		for (char *p = (char *)CUE; *p; p++) {
			if (memcmp(p, "FILE \"", 6)) continue;
			for (p += 6; *p && *p != '"' && k < 127; p++) fich[k++] = *p;
			fich[k] = 0;
			if (d + j + k + 16 > 230) return 0;
			snprintf(ruta, sizeof ruta, "/SAROO/ISO/%s%s/%s", dir, juego, fich);
			return cabeza(ruta, id);
		}
	}
	snprintf(ruta, sizeof ruta, "/SAROO/ISO/%s%s/%s.iso", dir, juego, juego);
	return cabeza(ruta, id);
}

int serie_de(const char *juego, char *id)
{
	char dir[40];
	int n;
	id[0] = 0;
	if (VISTA[0] == 0x56495341) {  // the last game started: onto the card, if it is not there
		u8 *v = (u8 *)(VISTA + 1);
		v[63] = 0;
		void sd_ya(void);
		sd_ya();  // read to be written back: with the music stopped
		n = read_file(SERIES, 0, 0x4000, CUE);
		n = n < 0 ? 0 : n / 80;
		int i = 0;
		while (i < n && !igual((char *)CUE + i * 80, (char *)v, 63)) i++;
		if (i < 200 && (i == n || memcmp(CUE + i * 80 + 64, v + 64, 16))) {
			for (int k = 0; k < 80; k++) CUE[i * 80 + k] = v[k];
			sd_escribe(SERIES, -1, (n + (i == n)) * 80, CUE);
		}
		VISTA[0] = 0;
	}
	struct disco *q = disco(juego);
	if (q && q->id[0] > ' ') {
		memcpy(id, q->id, 16);
		id[16] = 0;
		return 1;
	}
	if (SYS(0x0c)) {
		for (int c = 0; c < SYS(0x0c) && c < 12; c++) {
			pon(dir, (const char *)(SYSINFO_ADDR + 0x0e80 + c * 32), 32);
			int k = 0;
			while (dir[k]) k++;
			dir[k] = '/', dir[k + 1] = 0;
			if (en_carpeta(dir, juego, id)) return 1;
		}
	} else if (en_carpeta("", juego, id)) return 1;
	n = read_file(SERIES, 0, 0x4000, CUE) / 80;  // its files have another name: as it was seen when it started
	for (int i = 0; i < n; i++) {
		if (!igual((char *)CUE + i * 80, juego, 63)) continue;
		memcpy(id, CUE + i * 80 + 64, 16);
		id[16] = 0;
		return id[0] > ' ';
	}
	return 0;
}

void serie_apunta(const char *juego, const char *id)
{
	u8 *v = (u8 *)(VISTA + 1);
	pon((char *)v, juego, 64);
	for (int i = 0; i < 16; i++) v[64 + i] = id[i];
	VISTA[0] = juego[0] ? 0x56495341 : 0;
}

// ---------------------------------------------------------------- its name, and which copy it is

#define NOMBRES "/SAROO/nombres.bin"  // discos.py: "SNNO", how many, then key 12 and name 68, in order
#define NN ((u8 *)0x22B50000)
#define NN_MAX 0x38000

static void clave(const char *id, char *k)  // as discos.py: letters and numbers of the number, no version; MK goes, GS SG are G
{
	char g[20];
	int n = 0, v = -1, i;
	for (i = 0; i < 16 && id[i]; i++) if (id[i] == 'V') v = i;
	for (i = 0; i < 16 && i != v && id[i]; i++) {
		int c = id[i];
		if (c >= 'a' && c <= 'z') c -= 32;
		if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) g[n++] = c;
	}
	g[n] = 0;
	const char *p = g;
	if (g[0] == 'M' && g[1] == 'K') p += 2;
	else if ((g[0] == 'G' && g[1] == 'S') || (g[0] == 'S' && g[1] == 'G')) p += 2, *k++ = 'G';
	pon(k, p, 11);
}

int nombre_por_id(const char *id, char *es)  // 68 letters; 0: not known
{
	static int hay = -1;
	char k[14];
	if (hay < 0) {
		int n = read_file(NOMBRES, 0, NN_MAX, NN);
		hay = n >= 8 && *(u32 *)NN == 0x534E4E4F ? *(u32 *)(NN + 4) : 0;
		if (hay * 80 + 8 > n) hay = 0;
	}
	clave(id, k);
	for (int a = 0, b = hay; a < b;) {
		int m = (a + b) / 2, i = 0;
		const char *x = (const char *)NN + 8 + m * 80;
		while (i < 11 && x[i] && x[i] == k[i]) i++;
		if (x[i] == k[i] || i == 11) {
			pon(es, x + 12, 68);
			return 1;
		}
		if (x[i] < k[i]) a = m + 1;
		else b = m;
	}
	return 0;
}

const char *nombre_de(const char *juego)
{
	static char de[64], es[72];
	char id[20];
	struct disco *q = disco(juego);
	if (q && !memcmp(q->id, "T-99901", 7)) return juego + (memcmp(juego, "SATURNET - ", 11) ? 0 : 11);  // the ports' number, all of them the same: the folder knows better
	if (q && q->nombre[0]) return q->nombre;
	if (de[0] && igual(de, juego, 63)) return es;
	pon(de, juego, 64);
	pon(es, juego, 64);
	if (serie_de(juego, id)) nombre_por_id(id, es);
	if (!q && discos < FICHAS_MAX) {  // known from now on, until the power is off: the list asks for it at every step
		q = &DD[discos++];
		memset(q, 0, sizeof *q);
		pon(q->juego, juego, 64), pon(q->nombre, es, 64), memcpy(q->id, id, id[0] ? 16 : 1);
	}
	return es;
}
const char *nombre_ya(const char *juego) { struct disco *q = disco(juego); return q && q->nombre[0] ? nombre_de(juego) : 0; }  // without the card
const char *nota_de(const char *juego) { struct disco *q = disco(juego); return q ? q->nota : ""; }
int estado_de(const char *juego) { struct disco *q = disco(juego); return q ? q->estado : 0; }

static int anade(char *t, int k, const char *s) { while (*s) t[k++] = *s++; t[k++] = 10; return k; }  // a line more

int ficha_texto(const char *juego, char *t, int n)
{
	char id[20], ruta[300];
	const char *nombre = nombre_de(juego), *nota = nota_de(juego);
	int k = 0, d = 0;
	if (!igual(nombre, juego, 63)) k = anade(t, k, nombre);
	if (serie_de(juego, id)) {
		int f = 15;
		while (f && id[f] == ' ') f--;
		for (int i = 0; i <= f; i++) if (id[i] != ' ' || id[i + 1] != ' ') t[k++] = id[i];
		t[k++] = 10;
	}
	// The folder's own nota.txt, the maker's or yours, whole; fichas.ps1's line if there is none
	while (juego[d]) d++;
	int leidas = -1;
	if (d < 200) {
		snprintf(ruta, sizeof ruta, "/SAROO/ISO/%s/nota.txt", juego);
		leidas = read_file(ruta, 0, 2000, CUE);
		for (int c = 0; leidas < 0 && c < SYS(0x0c) && c < 12; c++) {
			snprintf(ruta, sizeof ruta, "/SAROO/ISO/%s/%s/nota.txt", (const char *)(SYSINFO_ADDR + 0x0e80 + c * 32), juego);
			leidas = read_file(ruta, 0, 2000, CUE);
		}
	}
	if (leidas > 0) {
		int i = CUE[0] == 0xEF && CUE[1] == 0xBB ? 3 : 0;  // Notepad's mark
		while (leidas > i && CUE[leidas - 1] <= ' ') leidas--;
		if (leidas == 2000) while (leidas > i && (CUE[leidas] & 0xC0) == 0x80) leidas--;  // not half a letter
		for (; i < leidas && k < n - 4; i++) if (CUE[i] >= ' ' || CUE[i] == 10) t[k++] = CUE[i];
		t[k++] = 10;
	} else if (nota[0]) k = anade(t, k, nota);
	t[k] = 0;
	return k;
}

// ---------------------------------------------------------------- the cover

// cover.bin's first 64 KB: 32 bytes a cover (the disc's number without its version 12, a sum, where, size). The SAROO keeps
// them at MCASA, and at CUALES which of them each game of the list has: 0 not looked for, -1 none, or its address. Taken
// away: '~' in the place of its first letter, which goes to the twelfth byte, so it can come back. Nothing is lost.
#define COVER "/SAROO/cover.bin"
#define MCASA ((u8 *)0x224F0000)
#define CUALES ((int *)0x224E0000)

static u8 *apartada(const char *id)
{
	char g[20];
	int n = 0, v = -1;
	if (!id[0]) return 0;
	for (; n < 16 && id[n]; n++) if (g[n] = id[n], id[n] == 'V') v = n;  // as the SAROO cuts it: the last V, then a space
	g[v >= 0 ? v : n] = 0;
	for (n = 0; g[n] && g[n] != ' '; n++);
	g[n] = 0;
	for (int i = 0; i < 2048 && MCASA[i * 32]; i++) {
		u8 *h = MCASA + i * 32;
		if (h[0] == '~' && h[11] == (u8)g[0] && igual((char *)h + 1, g + 1, 10)) return h;
	}
	return 0;
}
static u8 *suya(int index)
{
	if (SYS(0x0c) || index >= 2560) return 0;  // with categories the SAROO keeps a table for each, and does not say where
	u32 p = LE32((u8 *)&CUALES[index]);
	return (p & 0xffff001f) == 0x614f0000 ? MCASA + (p & 0xffff) : 0;
}

// caratulas.ps1's, made on a computer: the covers each folder may have, by where they are in cover.bin, and which it has.
// The SAROO goes by the disc's number, one cover for all the copies of a game; told here, each folder has its own.
#define CARAS "/SAROO/caratulas.dat"
#define CC ((struct caras *)0x22BE0000)
struct caras { char juego[64]; u8 n, cual, mano, mia; u32 donde[14]; u32 nada; };
_Static_assert(sizeof(struct caras) == 128, "as caratulas.ps1 writes it");
static int caras = -1;
static struct caras *caras_rec(const char *juego, int nueva)  // its record, or a new one
{
	if (caras < 0) {
		int n = read_file(CARAS, 0, CARAS_MAX * sizeof(struct caras), CC);
		caras = n < 0 ? 0 : n / (int)sizeof(struct caras);
		for (int i = 0; i < caras; i++) { CC[i].juego[63] = 0; if (CC[i].n > 14) CC[i].n = 0; }
	}
	for (int i = 0; i < caras; i++) if (igual(CC[i].juego, juego, 63)) return &CC[i];
	if (!nueva || caras >= CARAS_MAX) return 0;
	struct caras *c = &CC[caras];
	for (int i = 0; i < (int)sizeof *c; i++) ((u8 *)c)[i] = 0;
	pon(c->juego, juego, 63);
	c->cual = 255;
	return c;
}
static struct caras *caras_de(const char *juego)
{
	struct caras *c = caras_rec(juego, 0);
	return c && c->n ? c : 0;
}
int caratulas_de(const char *juego, int *cual)  // how many it may have; which: from 1, 0 none
{
	struct caras *c = caras_de(juego);
	if (!c) return 0;
	*cual = c->cual < c->n ? c->cual + 1 : 0;
	return c->n;
}
void caratula_fija(int index, const char *juego)  // the SAROO is told which, before it is asked for it
{
	struct caras *c = caras_de(juego);
	if (!c || SYS(0x0c) || index < 0 || index >= 2560) return;
	u32 v = 0xffffffff;
	if (c->cual < c->n) {
		int i = 0;
		while (i < 2048 && MCASA[i * 32] && LE32(MCASA + i * 32 + 16) != c->donde[c->cual]) i++;
		if (i == 2048 || !MCASA[i * 32]) return;  // not there: as the SAROO finds it
		v = 0x614f0000 + i * 32;
	}
	CUALES[index] = v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24;
}
// Which one was chosen, on the card. mia: 0 nobody chose (the folder's own, and then cover.bin's), CARA_BIN cover.bin's, at k
// of its list, CARA_NADA none at all, or the folder's own number + 1. The whole list is written, as the settings are: a write
// into the middle of a file did not go on the console (30/12/2026). 0, or not written.
int caratula_mia(const char *juego) { struct caras *c = caras_rec(juego, 0); return c ? c->mia : 0; }
int caratula_pon(int index, const char *juego, int mia, int k)
{
	struct caras *c = caras_rec(juego, 1);
	if (!c) return 1;
	u8 cual = c->cual, mano = c->mano, era = c->mia;
	int nueva = c == &CC[caras], n = (caras + nueva) * (int)sizeof(struct caras);
	c->mia = mia;
	if (mia == CARA_BIN && k >= 0 && k < c->n) c->cual = k, c->mano = 1;
	if (sd_escribe(CARAS, -1, n, CC) != n) { c->cual = cual, c->mano = mano, c->mia = era; return 2; }
	caras += nueva;
	caratula_fija(index, juego);
	return 0;
}

// The images of a game's own folder, as they come out of a camera or a web page (imagen.c makes them small, once: the .sat
// beside each). The menu cannot list a folder, so the names are these.
static void carpeta_de(char *dir, const char *juego)  // the category it is in ("" none), found by its .cue or a cover in it
{
	char id[20];
	dir[0] = 0;
	if (!SYS(0x0c)) return;
	for (int c = 0; c < SYS(0x0c) && c < 12; c++) {
		pon(dir, (const char *)(SYSINFO_ADDR + 0x0e80 + c * 32), 32);
		int k = 0;
		while (dir[k]) k++;
		dir[k] = '/', dir[k + 1] = 0;
		if (en_carpeta(dir, juego, id)) return;
	}
	dir[0] = 0;
}
static const char *const propias[] = {"caratula", "portada", "cover", "trasera", "back", "cd", "disc", "lomo", "spine", "manual",
	"extra", "extra2", "extra3", "extra4", "extra5", "extra6", "extra7", "extra8", "extra9"};
const char *propia_nombre(int k) { return k < (int)(sizeof propias / sizeof *propias) ? propias[k] : 0; }
int propia_hay(const char *juego, int k, char *ruta, unsigned *suma)  // is that one there? ruta: 200 letters
{
	static const char *const ext[] = {"jpg", "png", "jpeg"};
	static char dir[40], de[64];
	int n = 0;
	if (!igual(de, juego, 63)) carpeta_de(dir, juego), pon(de, juego, 64);
	for (int e = 0; e < 3; e++) {
		snprintf(ruta, 200, "/SAROO/ISO/%s%s/%s.%s", dir, juego, propias[k], ext[e]);
		if ((n = read_file(ruta, 0, 512, PRUEBA)) < 64) continue;
		int m = PRUEBA[0] << 8 | PRUEBA[1];
		if (m != 0xffd8 && m != 0x8950) continue;
		int o = read_file(ruta, 0x2000, 512, PRUEBA + 512);
		if (o < 0) o = 0;
		u32 a = n + o;
		for (int i = 0; i < n; i++) a = (a << 5 | a >> 27) + PRUEBA[i];
		for (int i = 0; i < o; i++) a = (a << 5 | a >> 27) + PRUEBA[512 + i];
		*suma = a;
		return 1;
	}
	return 0;
}
static void sat(char *o, const char *ruta)  // the .sat of a picture
{
	int n = 0, p = 0;
	for (; ruta[n]; n++) if (o[n] = ruta[n], ruta[n] == '.') p = n;
	memcpy(o + p, ".sat", 5);
}
// The small picture: 256 colours and the points. In the 4th byte of the first colours: what it is, its size and what it was made of.
int propia_lista(const char *ruta, unsigned suma, u8 *b, int *w, int *h)
{
	char r[204];
	sat(r, ruta);
	int n = read_file(r, 0, 1024 + 128 * 192, b);
	if (n < 1024 || b[3] != 'S' || b[7] != 'V' || b[11] != 1) return 0;
	*w = b[15], *h = b[19];
	return n == 1024 + *w * *h && *w <= 128 && !(*w & 7) && *h <= 192 && b[23] == suma >> 24 && b[27] == (suma >> 16 & 255) && b[31] == (suma >> 8 & 255) && b[35] == (suma & 255);
}
void propia_guarda(const char *ruta, unsigned suma, u8 *b, int w, int h)
{
	char r[204];
	sat(r, ruta);
	b[3] = 'S', b[7] = 'V', b[11] = 1, b[15] = w, b[19] = h, b[23] = suma >> 24, b[27] = suma >> 16, b[31] = suma >> 8, b[35] = suma;
	sd_escribe(r, -1, 1024 + w * h, b);
}
int caratula_i(const char *juego, int i, unsigned *donde, int *w, int *h)  // the one at i: its place in cover.bin
{
	struct caras *c = caras_de(juego);
	if (!c || i >= c->n) return 0;
	for (int k = 0; k < 2048 && MCASA[k * 32]; k++) {
		u8 *p = MCASA + k * 32;
		if (LE32(p + 16) != c->donde[i]) continue;
		*donde = c->donde[i], *w = p[20] | p[21] << 8, *h = p[22] | p[23] << 8;
		return *w > 0 && *w <= 128 && !(*w & 7) && *h > 0 && *h <= 192;
	}
	return 0;
}
int caratula_puede(int index, const char *juego)
{
	static int hay = -1;
	struct caras *cc = caras_de(juego);
	char g[20];
	int n = 0, v = -1;
	if (hay < 0) hay = read_file(COVER, 0, 16, PRUEBA) == 16;
	if (!hay) return 0;
	if (cc) return cc->cual < cc->n;
	if (!SYS(0x0c) && index < 2560 && (int)LE32((u8 *)&CUALES[index]) == -1) return 0;
	struct disco *q = disco(juego);
	if (!q || q->id[0] <= ' ') return 1;
	for (; n < 16; n++) if (g[n] = q->id[n], g[n] == 'V') v = n;  // as the SAROO cuts it
	g[v >= 0 ? v : n] = 0;
	for (n = 0; g[n] && g[n] != ' '; n++);
	g[n] = 0;
	for (int i = 0; i < 2048 && MCASA[i * 32]; i++) if (igual((char *)MCASA + i * 32, g, 12)) return 1;
	return 0;
}
// Its place in cover.bin and its size, for the menu to draw it by itself. False: it has none.
int caratula_donde(int index, const char *juego, unsigned *donde, int *w, int *h)
{
	struct caras *c = caras_de(juego);
	u8 *p = 0;
	char g[20];
	int n = 0, v = -1, i = 0;
	if (c && c->cual >= c->n) return 0;
	if (c) {
		while (i < 2048 && MCASA[i * 32] && LE32(MCASA + i * 32 + 16) != c->donde[c->cual]) i++;
		if (i < 2048 && MCASA[i * 32]) p = MCASA + i * 32;
	}
	if (!p) p = suya(index);
	struct disco *q = p ? 0 : disco(juego);
	if (q && q->id[0] > ' ') {
		for (; n < 16; n++) if (g[n] = q->id[n], g[n] == 'V') v = n;
		g[v >= 0 ? v : n] = 0;
		for (n = 0; g[n] && g[n] != ' '; n++);
		g[n] = 0;
		for (i = 0; !p && i < 2048 && MCASA[i * 32]; i++) if (igual((char *)MCASA + i * 32, g, 12)) p = MCASA + i * 32;
	}
	if (!p) return 0;
	*donde = LE32(p + 16), *w = p[20] | p[21] << 8, *h = p[22] | p[23] << 8;
	return *w > 0 && *w <= 128 && !(*w & 7) && *h > 0 && *h <= 255;
}
int caratula(int index, const char *id) { return suya(index) ? 1 : apartada(id) ? 2 : 0; }

int caratula_cambia(int index, const char *id)
{
	u8 *h = suya(index), b[12], c[12];
	int quita = h != 0;
	if (!h && !(h = apartada(id))) return 1;
	memcpy(b, h, 12);
	if (quita) {
		if (b[11] || b[0] == '~') return 1;
		b[11] = b[0], b[0] = '~';
	} else b[0] = b[11], b[11] = 0;
	int at = h - MCASA;
	if (sd_escribe(COVER, at, 12, b) != 12 || read_file(COVER, at, 12, c) != 12 || memcmp(b, c, 12)) {
		sd_escribe(COVER, at, 12, h);  // as it was
		return 1;
	}
	memcpy(h, b, 12);
	CUALES[index] = 0;  // the SAROO looks for it again
	return 0;
}
