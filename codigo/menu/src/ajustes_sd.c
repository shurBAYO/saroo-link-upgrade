// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// SAROO Link's settings are written by its ESP32, over the SAROO's USB. SATURNET's hangs from a controller port and
// cannot reach the card, but the Saturn can: the SAROO's own FILERD and FILEWR. The rules for saroocfg.txt are those
// of SAROO Link's files.cpp: only [global], the other lines as they were, and what was written is read back.
#include "main.h"
int sd_escribe(char *name, int offset, int size, void *buf);  // link_menu.c
#include "ajustes_sd.h"

#define CFG "/SAROO/saroocfg.txt"
#define COPIA "/SAROO/saroocfg.bak"
#define TAM 6144
#define TEXTOS 0x4000
// The SAROO's MCU writes this memory behind the SH-2's cache: only by the address that does not go through it.
#define SIN_CACHE(p) ((char *)((u32)(p) | 0x20000000))

static char a_[TAM] __attribute__((aligned(16))), b_[TAM] __attribute__((aligned(16)));
static unsigned char t_[TEXTOS] __attribute__((aligned(16)));
static int largo = -1;  // of the text in a_; -1: not read

static int igual(const char *p, const char *q, int n)
{
	while (n--) if (*p++ != *q++) return 0;
	return 1;
}

static int lon(const char *s) { int n = 0; while (s[n]) n++; return n; }

static int lee(char *name, void *buf, int max)  // the bytes read; < 0: could not
{
	return read_file(name, 0, max, SIN_CACHE(buf));
}

static int guarda(char *name, int n)  // a_'s n bytes, and then the same bytes back in b_
{
	char *a = SIN_CACHE(a_), *b = SIN_CACHE(b_);
	if (sd_escribe(name, -1, n, a) != n) return 0;
	for (int i = 0; i < n; i++) b[i] = ~a[i];
	return lee(name, b_, TAM) == n && igual(a, b, n);
}

int cfg_abre(void)
{
	int n = lee(CFG, a_, TAM);
	largo = -1;
	if (n <= 0) return CFG_LEER;
	if (n >= TAM) return CFG_GRANDE;
	largo = n;
	return 0;
}

static int linea(int i)  // where the line after i's starts
{
	const char *a = SIN_CACHE(a_);
	while (i < largo && a[i] != '\n') i++;
	return i < largo ? i + 1 : largo;
}

// [global]: its first line, or -1
static int global(void)
{
	const char *a = SIN_CACHE(a_);
	for (int i = 0; i < largo; i = linea(i))
		if (a[i] == '[') return largo - i >= 8 && igual(a + i, "[global]", 8) ? linea(i) : -1;  // the SAROO wants it first
	return -1;
}

static int clave(const char *key)  // its line, or -1
{
	const char *a = SIN_CACHE(a_);
	int k = lon(key), i = largo < 0 ? -1 : global();
	if (i < 0) return -1;
	for (; i < largo && a[i] != '['; i = linea(i))
		if (i + k < largo && igual(a + i, key, k) && (a[i + k] == ' ' || a[i + k] == '\t' || a[i + k] == '=')) return i;
	return -1;
}

int cfg_valor(const char *key, int fallback)
{
	const char *a = SIN_CACHE(a_);
	int i = clave(key), v = 0, fin, d = 0;
	if (i < 0) return fallback;
	fin = linea(i);
	while (i < fin && a[i] != '=') i++;
	for (i++; i < fin && (a[i] == ' ' || a[i] == '\t'); i++);
	for (; i < fin && a[i] >= '0' && a[i] <= '9'; i++) v = v * 10 + a[i] - '0', d = 1;
	return d ? v : fallback;
}

// k bytes at at become the n of p
static void cambia(int at, int k, const char *p, int n)
{
	char *a = SIN_CACHE(a_);
	if (n > k) for (int i = largo - 1; i >= at + k; i--) a[i + n - k] = a[i];
	else for (int i = at + k; i < largo; i++) a[i + n - k] = a[i];
	for (int i = 0; i < n; i++) a[at + i] = p[i];
	largo += n - k;
}

int cfg_pon(const char *key, int value)
{
	char *a = SIN_CACHE(a_), nueva[40];
	int e = cfg_abre(), at, fin = 0, n;
	if (e) return e;
	at = clave(key);
	if (at < 0 && (fin = global()) < 0) return CFG_LEER;  // not a file this understands: it stays as it is
	if (at >= 0 && cfg_valor(key, -1) == value) return 0;
	if (!sd_hay(COPIA)) {  // as it was before SATURNET touched it, once
		if (!guarda(COPIA, largo)) {
			sd_escribe(COPIA, -1, 0, SIN_CACHE(b_));  // empty: half a copy must not pass for one the next time
			return CFG_COPIA;
		}
	}
	snprintf(nueva, sizeof nueva, "%s = %d", key, value);  // the SAROO's counts the ending zero: not its result
	n = lon(nueva);
	if (at >= 0) {
		fin = linea(at);
		while (fin > at && (a[fin - 1] == '\n' || a[fin - 1] == '\r')) fin--;
	} else at = fin, nueva[n++] = '\r', nueva[n++] = '\n';
	if (largo + n >= TAM) return CFG_GRANDE;
	char vieja[128];
	int antes = largo, k = fin - at;
	if (k > (int)sizeof vieja) return CFG_GRANDE;
	for (int i = 0; i < k; i++) vieja[i] = a[at + i];
	cambia(at, k, nueva, n);
	if (guarda(CFG, largo)) return 0;
	cambia(at, n, vieja, k);  // the card did not take it: the file goes back as it was
	return largo == antes && guarda(CFG, largo) ? CFG_ESCRIBIR : CFG_PERDIDO;
}

int sd_hay(char *name) { return lee(name, b_, 16) > 0; }

const unsigned char *sd_textos(int lang)
{
	char name[32];
	unsigned char *t = (unsigned char *)SIN_CACHE(t_);
	snprintf(name, sizeof name, "/SAROO/idiomas/%d.bin", lang);
	int n = lee(name, t_, TEXTOS);
	if (n < 12 || n >= TEXTOS || !igual((char *)t, "LTR1", 4) || *(volatile u32 *)(t + 4) != (u32)lang) return 0;
	return t;
}

// ---------------------------------------------------------------- a game's own section: [T-1248G   V1.004]

#define ANTES ((char *)0x22B42000)  // the file as it was, in free cartridge memory

// The SAROO takes the first section with the disc's number and version. Spaces do not count (gameid_split does as much).
static int seccion(const char *id)  // the line after its heading, or -1
{
	const char *a = SIN_CACHE(a_);
	int i = largo < 0 ? -1 : global();
	if (i < 0) return -1;
	for (; i < largo; i = linea(i)) {
		if (a[i] != '[') continue;
		int fin = linea(i), p = i + 1, q = 0;
		while (fin > p && a[fin - 1] != ']') fin--;
		if (fin-- <= p) continue;
		for (;;) {
			while (p < fin && a[p] == ' ') p++;
			while (id[q] == ' ') q++;
			if (p >= fin || !id[q] || a[p] != id[q]) break;
			p++, q++;
		}
		if (p >= fin && !id[q]) return linea(i);
	}
	return -1;
}

// "exmem_4M+": the 4 MB cartridge for the SAROO, which reads no further than the M; for this menu, a game made for the SAROO
// that uses more of its memory than that, up to 16 MB: nothing of ours is left there (link_menu.c, avisa_juego).
static int es_exmem(int i) { return i + 8 <= largo && igual(SIN_CACHE(a_) + i, "exmem_", 6); }

int cfg_exmem(const char *id)
{
	const char *a = SIN_CACHE(a_);
	int v = 0;
	if (cfg_abre()) return -1;
	int i = seccion(id);
	if (i < 0) return 0;
	for (; i < largo && a[i] != '['; i = linea(i))
		if (es_exmem(i)) v = a[i + 6] == '1' ? 1 : a[i + 6] == '4' ? a[i + 8] == '+' ? 3 : 2 : v;
	return v;
}

int cfg_pon_exmem(const char *id, const char *juego, int v)
{
	char *a = SIN_CACHE(a_), t[160];
	int e = cfg_abre(), i, n;
	if (e) return e;
	if (global() < 0) return CFG_LEER;
	int antes = largo;
	for (i = 0; i < largo; i++) ANTES[i] = a[i];
	if (!sd_hay(COPIA) && !guarda(COPIA, largo)) {
		sd_escribe(COPIA, -1, 0, SIN_CACHE(b_));
		return CFG_COPIA;
	}
	int s = seccion(id);
	if (s >= 0) for (i = s; i < largo && a[i] != '[';) if (es_exmem(i)) cambia(i, linea(i) - i, "", 0); else i = linea(i);
	if (v) {  // the SAROO's snprintf makes every \n a \r\n
		if (s >= 0) snprintf(t, sizeof t, "exmem_%dM%s\n", v == 1 ? 1 : 4, v == 3 ? "+" : "");
		else snprintf(t, sizeof t, "\n\n# %s\n[%s]\nexmem_%dM%s\n", juego, id, v == 1 ? 1 : 4, v == 3 ? "+" : ""), s = largo;
		n = lon(t);
		if (largo + n >= TAM) return largo = -1, CFG_GRANDE;
		cambia(s, 0, t, n);
	}
	if (guarda(CFG, largo)) return 0;
	for (i = 0; i < antes; i++) a[i] = ANTES[i];
	largo = antes;
	return guarda(CFG, largo) ? CFG_ESCRIBIR : CFG_PERDIDO;
}
