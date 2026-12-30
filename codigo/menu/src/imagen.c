// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// SATURNET: a .jpg or .png of the card made into a cover here, on the console: no computer needed. Own code, from the
// formats' standards (ITU T.81, RFC 1951, PNG). The file goes by in big pieces (each read opens it again, and stops the music) and the picture is made smaller as it is
// read: of a JPEG only what the small picture needs is worked out (1, 2, 4 or 8 points a side of each 8x8 block).
// It also builds on a computer: menu/pruebas/imagen.py compares it with another decoder.
#include "imagen.h"
#pragma GCC optimize("wrapv")  // a broken file may ask for any number
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#define VELOZ __attribute__((optimize("O2")))

struct huf { u8 num[17], val[256]; int max[18], ini[17]; u16 rap[256]; };  // rap: the codes of up to 8 bits: length << 8 | value
struct comp { int id, h, v, tq, td, ta, dc, bw, bh, pw, ph; u8 *p; short *k; };
struct inf { u16 cnt[16], sym[288], rap[512]; };  // rap: the codes of up to 9 bits, length << 9 | symbol
struct img {
	img_lee *lee; img_sigue *sigue;
	u8 *buf, *mem, *fin;
	int trozo, pos, off, n, mal;        // in the piece, where the next is, bytes in it; why not
	u32 bits; int nb, marca;     // JPEG: bits held; a marker met
	u16 q[4][64]; struct huf dc[4], ac[4];
	struct comp c[3]; int nc, W, H, prog, rst, hm, vm, N, adobe, eobrun;
	int w, h, ty, sy; u32 *suma; u8 *rgb; int *cuantos; u8 *ty_x;   // the small picture
	short nada[64];
	struct inf l, d; u8 *vent; int vp;
	int tipo, porpunto, fila, x, y; u8 *la, *lb; u8 pal[768];
};

// The SH-2 has no shift by a variable: a multiplication does it, and its upper half is what goes out by the left.
static const u32 P[32] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 1 << 17, 1 << 18, 1 << 19, 1 << 20,
	1 << 21, 1 << 22, 1 << 23, 1 << 24, 1 << 25, 1 << 26, 1 << 27, 1 << 28, 1 << 29, 1 << 30, 1u << 31};
#define SACA(g, n) ({ int n_ = (n); unsigned long long r_ = (unsigned long long)(g)->bits * P[n_]; (g)->bits = (u32)r_, (g)->nb -= n_; (u32)(r_ >> 32); })  // from the top
#define QUITA(g, n) ({ int m_ = (n); if (m_) (g)->bits = (u32)((unsigned long long)(g)->bits * P[32 - m_] >> 32), (g)->nb -= m_; })             // from the bottom

static int octeto(struct img *g)
{
	if (g->pos >= g->n) {
		if (g->mal) return 0;
		if (g->sigue && !g->sigue()) { g->mal = IMG_PARADA; return 0; }
		int r = g->off & 511;  // whole sectors: a read from the middle of one failed on the console with one .jpg (30/12/2026)
		g->n = g->lee(g->off - r, g->trozo, g->buf), g->pos = r;
		if (g->n <= r) { g->n = g->pos = 0, g->mal = IMG_CORTADA; return 0; }
		g->off += g->n - r;
	}
	return g->buf[g->pos++];
}
static int dos(struct img *g) { int a = octeto(g); return a << 8 | octeto(g); }
static u32 cuatro(struct img *g) { u32 a = dos(g); return a << 16 | (u32)dos(g); }
static void salta(struct img *g, int n)
{
	if (n <= g->n - g->pos) { g->pos += n; return; }
	g->off += n - (g->n - g->pos), g->pos = g->n = 0;
}
static void *pide(struct img *g, u32 n)
{
	u8 *p = g->mem;
	n = (n + 15) & ~15u;
	if (n > (u32)(g->fin - p)) { g->mal = IMG_GRANDE; return 0; }
	g->mem += n;
	return p;
}

// ---- the small picture: whole rows of W points come in, their average goes out
static int empieza(struct img *g, int W, int H)
{
	int w, h;
	if (W < 1 || H < 1 || W > 16000 || H > 16000) { g->mal = IMG_GRANDE; return 0; }
	if (W * 3 >= H * 2) w = IMG_W, h = (H * IMG_W + W / 2) / W;  // 2:3, the box
	else h = IMG_H, w = (W * IMG_H + H / 2) / H;
	if (w > W || h > H) w = W, h = H;                              // never bigger than it is
	w = (w + 4) & ~7;
	if (w < 8) w = 8;
	if (w > IMG_W) w = IMG_W;
	if (h < 1) h = 1;
	if (h > IMG_H) h = IMG_H;
	g->w = w, g->h = h, g->ty = g->sy = 0;
	g->suma = pide(g, w * 12), g->rgb = pide(g, w * h * 3), g->cuantos = pide(g, w * 4);
	if (g->mal) return 0;
	for (int i = 0; i < w * 3; i++) g->suma[i] = 0;
	for (int i = 0; i < w; i++) g->cuantos[i] = 0;
	return 1;
}
static void cierra_fila(struct img *g)
{
	u8 *o = g->rgb + g->ty * g->w * 3;
	u32 *s = g->suma;
	for (int i = 0; i < g->w; i++, o += 3, s += 3) {
		u32 n = g->cuantos[i];
		if (!n) { for (int k = 0; k < 3; k++) o[k] = i ? o[k - 3] : 0; continue; }
		for (int k = 0; k < 3; k++) o[k] = (s[k] + n / 2) / n, s[k] = 0;
		g->cuantos[i] = 0;
	}
}
VELOZ static void fila(struct img *g, const u8 *p, int W, int H)  // W points, r g b
{
	int t = g->sy * g->h / H, x = 0, e = 0;
	while (g->ty < t) cierra_fila(g), g->ty++;
	u32 *s = g->suma;
	int w = g->w, *c = g->cuantos;
	for (int i = W; i > 0 && x < w; x++, s += 3) {  // the points of each of the small ones
		int a = 0, b = 0, d = 0, n = 0;
		do a += p[0], b += p[1], d += p[2], p += 3, n++, i--, e += w; while (e < W && i);
		e -= W;
		while (e >= W) e -= W, s[0] += a, s[1] += b, s[2] += d, c[x] += n, x++, s += 3;  // smaller than what is wanted
		if (x >= w) break;
		s[0] += a, s[1] += b, s[2] += d, c[x] += n;
	}
	g->sy++;
}

// ---- JPEG
static const u8 zz[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
	35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
VELOZ static void llena(struct img *g)
{
	const u8 *p = g->buf + g->pos;
	if (g->nb <= 8 && !g->marca && g->n - g->pos >= 3 && p[0] != 0xff && p[1] != 0xff && p[2] != 0xff) {
		g->bits |= (u32)(p[0] << 16 | p[1] << 8 | p[2]) * P[8 - g->nb], g->nb += 24, g->pos += 3;
		return;
	}
	while (g->nb <= 24) {
		int b = 0;
		if (!g->marca) {
			b = octeto(g);
			if (b == 0xff) {
				int m = octeto(g);
				while (m == 0xff) m = octeto(g);
				if (m) g->marca = m, b = 0;
			}
			if (g->mal == IMG_CORTADA) g->marca = 0xd9, g->mal = 0;  // cut short: what there is
		}
		g->bits |= (u32)b * P[24 - g->nb], g->nb += 8;
	}
}
static int saca(struct img *g, int n)
{
	if (!n) return 0;
	if (g->nb < n) llena(g);
	return SACA(g, n);
}
static int saca_s(struct img *g, int n)
{
	int v = saca(g, n);
	return n && v < (int)P[n - 1] ? v - (int)P[n] + 1 : v;
}
VELOZ static int simbolo(struct img *g, struct huf *t)
{
	if (g->nb < 16) llena(g);
	int r = t->rap[g->bits >> 24];
	if (r) { SACA(g, r >> 8); return r & 255; }
	for (int l = 9; l <= 16; l++) {
		int c = g->bits >> (32 - l);
		if (c < t->max[l]) { g->bits <<= l, g->nb -= l; return t->val[(t->ini[l] + c) & 255]; }
	}
	g->mal = IMG_ROTA;
	return 0;
}
static void hace_huf(struct huf *t)
{
	int c = 0, k = 0;
	for (int i = 0; i < 256; i++) t->rap[i] = 0;
	for (int l = 1; l <= 16; l++) {
		t->ini[l] = k - c;
		for (int i = 0; i < t->num[l]; i++, c++, k++)
			if (l <= 8) for (int j = 0; j < 1 << (8 - l); j++) t->rap[(c << (8 - l) | j) & 255] = l << 8 | t->val[k & 255];
		t->max[l] = c, c <<= 1;
	}
}
// cos((2x+1)u pi/2N) * the usual factors * 2^11, for N = 2, 4, 8: a small picture from the low part of the block
static const short C2[4] = {2048, 2048, 2048, -2048};
static const short C4[16] = {2048, 2676, 2048, 1108, 2048, 1108, -2048, -2676, 2048, -1108, -2048, 2676, 2048, -2676, 2048, -1108};
static const short C8[64] = {
	2048, 2841, 2676, 2408, 2048, 1609, 1108, 565, 2048, 2408, 1108, -565, -2048, -2841, -2676, -1609,
	2048, 1609, -1108, -2841, -2048, 565, 2676, 2408, 2048, 565, -2676, -1609, 2048, 2408, -1108, -2841,
	2048, -565, -2676, 1609, 2048, -2408, -1108, 2841, 2048, -1609, -1108, 2841, -2048, -565, 2676, -2408,
	2048, -2408, 1108, 565, -2048, 2841, -2676, 1609, 2048, -2841, 2676, -2408, 2048, -1609, 1108, -565};
static u8 tope(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
VELOZ static void bloque(int N, const int *k, u8 *o, int paso)  // k: N x N, by rows, already multiplied by the table
{
	int t[64];
	if (N == 1) { *o = tope((k[0] + 1028) >> 3); return; }
	const short *C = N == 2 ? C2 : N == 4 ? C4 : C8;
	for (int u = 0; u < N; u++) {
		const int *f = k + u * N;
		int hay = 0;
		for (int i = 1; i < N; i++) hay |= f[i];
		for (int x = 0; x < N; x++) {
			int s = f[0] * 2048;
			if (hay) for (int i = 1; i < N; i++) s += C[x * N + i] * f[i];
			t[u * N + x] = (s + 128) >> 8;
		}
	}
	for (int x = 0; x < N; x++) for (int y = 0; y < N; y++) {
		int s = 0;
		for (int u = 0; u < N; u++) s += C[y * N + u] * t[u * N + x];
		o[y * paso + x] = tope(((s + (1 << 16)) >> 17) + 128);
	}
}
VELOZ static void un_bloque(struct img *g, struct comp *c, int bx, int by)  // baseline
{
	int k[64], N = g->N;
	u16 *q = g->q[c->tq];
	c->dc += saca_s(g, simbolo(g, &g->dc[c->td]) & 15);
	if (N == 1) {  // only its average: the rest goes by
		struct huf *t = &g->ac[c->ta];
		u32 bits = g->bits;
		int nb = g->nb;
		for (int i = 1; i < 64; i++) {  // simbolo and saca, here: this is where the time goes
			if (nb < 16) {
				g->bits = bits, g->nb = nb, llena(g), bits = g->bits, nb = g->nb;
				if (g->mal) break;
			}
			int r = t->rap[bits >> 24], v = r & 255, l = (r >> 8) + (v & 15);
			if (!r || nb < l) {
				g->bits = bits, g->nb = nb, v = simbolo(g, t);
				if (g->nb < (v & 15)) llena(g);
				SACA(g, v & 15), bits = g->bits, nb = g->nb;
			} else bits *= P[l], nb -= l;
			i += v >> 4;
			if (!(v & 15) && v != 0xf0) break;
		}
		g->bits = bits, g->nb = nb;
		if (bx < c->bw && by < c->bh) c->p[by * c->pw + bx] = tope((c->dc * q[0] + 1028) >> 3);
		return;
	}
	for (int i = 0; i < N * N; i++) k[i] = 0;
	k[0] = c->dc * q[0];
	for (int i = 1; i < 64 && !g->mal; i++) {
		int s = simbolo(g, &g->ac[c->ta]), r = s >> 4;
		s &= 15;
		if (!s) { if (r != 15) break; i += 15; continue; }
		i += r;
		int v = saca_s(g, s);
		if (i > 63) break;
		int z = zz[i], u = z >> 3, x = z & 7;
		if (u < N && x < N) k[u * N + x] = v * q[i];
	}
	if (bx < c->bw && by < c->bh) bloque(N, k, c->p + by * N * c->pw + bx * N, c->pw);
}
static void barrido(struct img *g, int nc, struct comp **c, int ss, int se, int ah, int al)
{
	int solo = nc == 1, mx, my, resta = g->rst;
	if (solo) {  // only its own blocks, not the filled out ones
		int W = (g->W * c[0]->h + g->hm - 1) / g->hm, H = (g->H * c[0]->v + g->vm - 1) / g->vm;
		mx = (W + 7) / 8, my = (H + 7) / 8;
	} else mx = (g->W + 8 * g->hm - 1) / (8 * g->hm), my = (g->H + 8 * g->vm - 1) / (8 * g->vm);
	g->bits = g->nb = g->marca = g->eobrun = 0;
	for (int i = 0; i < nc; i++) c[i]->dc = 0;
	for (int y = 0; y < my && !g->mal; y++) for (int x = 0; x < mx && !g->mal; x++) {
		if (!(x & 7) && g->sigue && !g->sigue()) { g->mal = IMG_PARADA; return; }
		if (g->rst && !resta--) {
			g->bits = g->nb = g->eobrun = 0;
			if (!g->marca) { int a = 0; while (!g->mal) { int b = octeto(g); if (a == 0xff && b && b != 0xff) { g->marca = b; break; } a = b; } }
			if ((g->marca & 0xf8) != 0xd0) return;
			g->marca = 0, resta = g->rst - 1;
			for (int i = 0; i < nc; i++) c[i]->dc = 0;
		}
		for (int i = 0; i < nc; i++) for (int v = 0; v < (solo ? 1 : c[i]->v); v++) for (int h = 0; h < (solo ? 1 : c[i]->h); h++) {
			int bx = solo ? x : x * c[i]->h + h, by = solo ? y : y * c[i]->v + v;
			if (!g->prog) { un_bloque(g, c[i], bx, by); continue; }
			short *k = bx < c[i]->bw && by < c[i]->bh ? c[i]->k + (by * c[i]->bw + bx) * g->N * g->N : g->nada;
			if (!ss) {
				if (ah) { if (saca(g, 1)) k[0] |= 1 << al; }
				else c[i]->dc += saca_s(g, simbolo(g, &g->dc[c[i]->td]) & 15), k[0] = c[i]->dc * (1 << al);
				continue;
			}
			if (g->eobrun) { g->eobrun--; continue; }
			for (int j = ss; j <= se && !g->mal; j++) {
				int s = simbolo(g, &g->ac[c[i]->ta]), r = s >> 4;
				s &= 15;
				if (!s) {
					if (r == 15) { j += 15; continue; }
					g->eobrun = (1 << r) - 1 + saca(g, r);
					break;
				}
				j += r;
				int q = saca_s(g, s);
				if (j < 64 && zz[j] >> 3 < g->N && (zz[j] & 7) < g->N) k[(zz[j] >> 3) * g->N + (zz[j] & 7)] = q * (1 << al);
			}
		}
	}
}
VELOZ static void pinta(u8 *o, u8 **p, const int *paso, int W, int que)  // a row of points out of its parts
{
	int x0 = 0, x1 = 0, x2 = 0;
	for (; W--; o += 3) {
		int a = p[0][(unsigned)x0 >> 12];
		x0 += paso[0];
		if (!que) { o[0] = o[1] = o[2] = a; continue; }
		int b = p[1][(unsigned)x1 >> 12], c = p[2][(unsigned)x2 >> 12];
		x1 += paso[1], x2 += paso[2];
		if (que == 1) { o[0] = a, o[1] = b, o[2] = c; continue; }
		b -= 128, c -= 128;
		int r = a + ((359 * c + 128) >> 8), v = a - ((88 * b + 183 * c + 128) >> 8), z = a + ((454 * b + 128) >> 8);
		if ((r | v | z) & ~255) r = tope(r), v = tope(v), z = tope(z);
		o[0] = r, o[1] = v, o[2] = z;
	}
}
static int jpeg(struct img *g)
{
	int hecho = 0;  // baseline: the components seen
	for (;;) {
		int m = g->marca;
		g->marca = 0;
		if (!m) {
			int b = octeto(g);
			while (b != 0xff && !g->mal) b = octeto(g);
			while (b == 0xff && !g->mal) b = octeto(g);
			m = b;
		}
		if (g->mal == IMG_CORTADA && g->c[0].p) { g->mal = 0; break; }
		if (g->mal) return 0;
		if (m == 0xd9) break;
		if (!m || m == 1 || (m >= 0xd0 && m <= 0xd8)) continue;
		int n = dos(g) - 2;
		if (n < 0) { g->mal = IMG_ROTA; return 0; }
		if (m == 0xdb) {
			while (n > 0 && !g->mal) {
				int t = octeto(g);
				n -= 65 + (t > 15 ? 64 : 0);
				for (int i = 0; i < 64; i++) g->q[t & 3][i] = t > 15 ? dos(g) : octeto(g);
			}
		} else if (m == 0xc4) {
			while (n > 0 && !g->mal) {
				int t = octeto(g), s = 0;
				struct huf *f = t >> 4 ? &g->ac[t & 3] : &g->dc[t & 3];
				for (int i = 1; i <= 16; i++) s += f->num[i] = octeto(g);
				if (s > 256) { g->mal = IMG_ROTA; return 0; }
				for (int i = 0; i < s; i++) f->val[i] = octeto(g);
				hace_huf(f), n -= 17 + s;
			}
		} else if (m == 0xdd) g->rst = dos(g);
		else if (m == 0xee && n >= 12) {
			int a = octeto(g) == 'A';
			salta(g, 10), g->adobe = a ? 1 + octeto(g) : (octeto(g), 0), salta(g, n - 12);
		} else if (m == 0xc0 || m == 0xc1 || m == 0xc2) {
			if (g->nc) { g->mal = IMG_ROTA; return 0; }
			g->prog = m == 0xc2;
			int p = octeto(g);
			g->H = dos(g), g->W = dos(g), g->nc = octeto(g);
			if (g->mal) return 0;
			if (p != 8 || (g->nc != 1 && g->nc != 3)) { g->mal = IMG_RARA; return 0; }  // CMYK, 12 bits
			g->hm = g->vm = 1;
			for (int i = 0; i < g->nc; i++) {
				struct comp *c = &g->c[i];
				c->id = octeto(g), p = octeto(g), c->h = p >> 4, c->v = p & 15, c->tq = octeto(g) & 3;
				if (c->h < 1 || c->h > 4 || c->v < 1 || c->v > 4) { g->mal = IMG_ROTA; return 0; }
				if (c->h > g->hm) g->hm = c->h;
				if (c->v > g->vm) g->vm = c->v;
			}
			if (g->nc == 1) g->c[0].h = g->c[0].v = g->hm = g->vm = 1;
			if (!empieza(g, g->W, g->H)) return 0;
			g->N = 1;
			while (g->N < 8 && ((g->W * g->N + 7) / 8 < g->w || (g->H * g->N + 7) / 8 < g->h)) g->N *= 2;
			int mx = (g->W + 8 * g->hm - 1) / (8 * g->hm), my = (g->H + 8 * g->vm - 1) / (8 * g->vm);
			for (int i = 0; i < g->nc; i++) {
				struct comp *c = &g->c[i];
				c->bw = mx * c->h, c->bh = my * c->v, c->pw = c->bw * g->N, c->ph = c->bh * g->N;
				if (!(c->p = pide(g, c->pw * c->ph))) return 0;
				for (int j = 0; j < c->pw * c->ph; j++) c->p[j] = 128;
				if (g->prog) {
					int nk = c->bw * c->bh * g->N * g->N;
					if (!(c->k = pide(g, nk * 2))) { return 0; }
					for (int j = 0; j < nk; j++) c->k[j] = 0;
				}
			}
		} else if (m == 0xda) {
			struct comp *c[3];
			int k = octeto(g);
			if (k < 1 || k > 3 || !g->nc) { g->mal = IMG_ROTA; return 0; }
			for (int i = 0; i < k; i++) {
				int id = octeto(g), t = octeto(g);
				c[i] = 0;
				for (int j = 0; j < g->nc; j++) if (g->c[j].id == id) c[i] = &g->c[j];
				if (!c[i]) { g->mal = IMG_ROTA; return 0; }
				c[i]->td = t >> 4 & 3, c[i]->ta = t & 3;
			}
			int ss = octeto(g), se = octeto(g), a = octeto(g);
			if (!g->prog) ss = 0, se = 63;
			if (se > 63 || (g->prog && ss && k != 1)) { g->mal = IMG_ROTA; return 0; }
			if (g->prog && ss && ((a >> 4) || g->N == 1 || (g->N == 2 && ss > 4) || (g->N == 4 && ss > 24))) continue;  // the fine detail: not seen at this size. Its bytes are passed over looking for the next marker
			barrido(g, k, c, ss, se, a >> 4, a & 15);
			if (g->mal) return 0;
			if (!g->prog && (hecho += k) >= g->nc) break;
		} else if ((m >= 0xc3 && m <= 0xcf) && m != 0xc8 && m != 0xcc) { g->mal = IMG_RARA; return 0; }
		else salta(g, n);
	}
	if (!g->nc) { g->mal = IMG_ROTA; return 0; }
	int N = g->N;
	if (g->prog) for (int i = 0; i < g->nc; i++) {
		struct comp *c = &g->c[i];
		short *s = c->k;
		int q[64], k[64], NN = N * N;
		for (int j = 0; j < 64; j++) if (zz[j] >> 3 < N && (zz[j] & 7) < N) q[(zz[j] >> 3) * N + (zz[j] & 7)] = g->q[c->tq][j];
		for (int y = 0; y < c->bh; y++) {
			if (g->sigue && !g->sigue()) { g->mal = IMG_PARADA; return 0; }
			u8 *o = c->p + y * N * c->pw;
			for (int x = 0; x < c->bw; x++, o += N) {
				for (int j = 0; j < NN; j++) k[j] = *s++ * q[j];
				bloque(N, k, o, c->pw);
			}
		}
	}
	int W = (g->W * N + 7) / 8, H = (g->H * N + 7) / 8;
	u8 *l = pide(g, W * 3);
	if (!l) return 0;
	int color = g->nc == 3 && g->adobe != 1 && !(g->c[0].id == 'R' && g->c[1].id == 'G');
	int paso[3];
	for (int i = 0; i < g->nc; i++) paso[i] = g->c[i].h * 4096 / g->hm;
	for (int y = 0; y < H; y++) {
		if (!(y & 1) && g->sigue && !g->sigue()) { g->mal = IMG_PARADA; return 0; }
		u8 *p[3];
		for (int i = 0; i < g->nc; i++) p[i] = g->c[i].p + y * g->c[i].v / g->vm * g->c[i].pw;
		pinta(l, p, paso, W, g->nc == 1 ? 0 : color ? 2 : 1);
		fila(g, l, W, H);
	}
	return 1;
}

// ---- PNG
VELOZ static void quita_filtro(int f, u8 *l, const u8 *a, int n, int bp)  // a: the row above. Before l and a, bp zeros
{
	int i = 0;
	if (f == 1) for (; i < n; i++) l[i] += l[i - bp];
	else if (f == 2) for (; i < n; i++) l[i] += a[i];
	else if (f == 3) for (; i < n; i++) l[i] += (l[i - bp] + a[i]) >> 1;
	else if (f == 4) for (; i < n; i++) {
		int z = l[i - bp], u = a[i], q = a[i - bp], pa = u - q, pb = z - q, pc = pa + pb;
		if (pa < 0) pa = -pa;
		if (pb < 0) pb = -pb;
		if (pc < 0) pc = -pc;
		l[i] += pa <= pb && pa <= pc ? z : pb <= pc ? u : q;
	}
}
VELOZ static void linea(struct img *g)  // a whole row out of the inflated
{
	u8 *l = g->la, *a = g->lb;
	int f = l[-9];
	for (int i = 1; i <= 8; i++) l[-i] = a[-i] = 0;
	quita_filtro(f, l, a, g->fila, g->porpunto);
	u8 *o = g->vent + 0x8000, *d = o;
	int prof = g->prog, ca = g->tipo == 0 || g->tipo == 3 ? 1 : g->tipo == 4 ? 2 : g->tipo == 2 ? 3 : 4;
	if (g->tipo == 2 && prof == 8) o = l;
	else for (int i = 0; i < g->W; i++, d += 3) {
		if (prof < 8) {
			int v = l[i * prof >> 3] >> (8 - prof - (i * prof & 7)) & ((1 << prof) - 1);
			if (g->tipo == 3) d[0] = g->pal[v * 3], d[1] = g->pal[v * 3 + 1], d[2] = g->pal[v * 3 + 2];
			else d[0] = d[1] = d[2] = v * 255 / ((1 << prof) - 1);
			continue;
		}
		u8 *s = l + i * ca * (prof >> 3);
		int p = prof >> 3, al = 255;
		if (g->tipo == 3) d[0] = g->pal[s[0] * 3], d[1] = g->pal[s[0] * 3 + 1], d[2] = g->pal[s[0] * 3 + 2];
		else if (ca <= 2) d[0] = d[1] = d[2] = s[0];
		else d[0] = s[0], d[1] = s[p], d[2] = s[2 * p];
		if (!(ca & 1)) al = s[(ca - 1) * p];
		if (al < 255) for (int j = 0; j < 3; j++) d[j] = d[j] * al / 255;  // over black
	}
	fila(g, o, g->W, g->H);
	g->la = a, g->lb = l, g->x = -1, g->y++;
	if (!(g->y & 1) && g->sigue && !g->sigue()) g->mal = IMG_PARADA;
}
VELOZ static int ib(struct img *g)  // a byte of the IDATs, that go one after another. rst: what is left of this one
{
	while (!g->rst) {
		if (g->marca || g->mal) { g->mal = g->mal ? g->mal : IMG_CORTADA; return 0; }
		cuatro(g);  // its sum
		int n = cuatro(g);
		u32 t = cuatro(g);
		if (t == 0x49444154) g->rst = n;
		else g->marca = 1;
	}
	g->rst--;
	return g->pos < g->n ? g->buf[g->pos++] : octeto(g);
}
static int ibits(struct img *g, int n)
{
	while (g->nb < n) g->bits |= (u32)ib(g) * P[g->nb], g->nb += 8;
	int v = g->bits & (P[n] - 1);
	QUITA(g, n);
	return v;
}
VELOZ static int isim(struct img *g, struct inf *t)
{
	while (g->nb < 9 && (g->rst > 0 || !g->marca) && !g->mal) g->bits |= (u32)ib(g) * P[g->nb], g->nb += 8;
	int q = t->rap[g->bits & 511];
	if (q && q >> 9 <= g->nb) { QUITA(g, q >> 9); return q & 511; }
	int c = 0, ini = 0, k = 0;
	for (int l = 1; l < 16; l++) {
		if (!g->nb) g->bits = ib(g), g->nb = 8;
		c |= g->bits & 1, g->bits >>= 1, g->nb--;
		int n = t->cnt[l];
		if (c - ini < n) return t->sym[k + c - ini];
		k += n, ini = (ini + n) << 1, c <<= 1;
	}
	g->mal = IMG_ROTA;
	return 256;
}
static void hace_inf(struct inf *t, const u8 *l, int n)
{
	int o[16];
	for (int i = 0; i < 16; i++) t->cnt[i] = 0;
	for (int i = 0; i < n; i++) t->cnt[l[i]]++;
	t->cnt[0] = 0, o[1] = 0;
	for (int i = 1; i < 15; i++) o[i + 1] = o[i] + t->cnt[i];
	for (int i = 0; i < n; i++) if (l[i]) t->sym[o[l[i]]++] = i;
	for (int i = 0; i < 512; i++) t->rap[i] = 0;
	for (int b = 1, c = 0, k = 0; b <= 9; b++, c <<= 1)
		for (int i = 0; i < t->cnt[b]; i++, c++, k++) {
			int v = 0;
			for (int j = 0; j < b; j++) v |= (c >> j & 1) << (b - 1 - j);
			for (; v < 512; v += 1 << b) t->rap[v] = b << 9 | t->sym[k];
		}
}
VELOZ static void da(struct img *g, int b)
{
	int v = g->vp;
	g->vent[v] = b, g->vp = (v + 1) & 0x7fff;
	if (g->y >= g->H) return;
	if (g->x < 0) g->la[-9] = b;
	else g->la[g->x] = b;
	if (++g->x == g->fila) linea(g);
}
VELOZ static void sueltos(struct img *g)  // the bytes that come as they are, while it goes easily: the rest, one by one
{
	int hay = g->n - g->pos, van = 0;
	if (hay > g->rst) hay = g->rst;
	if (g->x < 0 || g->y >= g->H) return;
	const u8 *p = g->buf + g->pos;
	const u16 *t = g->l.rap;
	u8 *v = g->vent, *l = g->la + g->x, *f = g->la + g->fila - 1;
	int vp = g->vp, nb = g->nb;
	u32 bits = g->bits;
	while (l < f) {
		if (nb < 9) {
			if (van + 2 > hay) break;
			bits |= (p[0] | p[1] << 8) * P[nb], p += 2, van += 2, nb += 16;
		}
		int q = t[bits & 511];
		if (!q || (q & 511) > 255) break;
		int n = q >> 9;
		bits = (unsigned long long)bits * P[32 - n] >> 32, nb -= n;
		v[vp] = q, vp = (vp + 1) & 0x7fff, *l++ = q;
	}
	g->x = l - g->la, g->vp = vp, g->nb = nb, g->bits = bits, g->pos += van, g->rst -= van;
}
VELOZ static void repite(struct img *g, int q, int n)
{
	u8 *v = g->vent;
	while (n) {
		int k = g->fila - 1 - g->x;
		if (g->x < 0 || k <= 0 || g->y >= g->H) { da(g, v[q++ & 0x7fff]), n--; continue; }
		if (k > n) k = n;
		u8 *l = g->la + g->x;
		int vp = g->vp;
		n -= k, g->x += k;
		while (k--) *l++ = v[vp] = v[q++ & 0x7fff], vp = (vp + 1) & 0x7fff;
		g->vp = vp;
	}
}
static int png(struct img *g)
{
	static const u16 lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
	static const u16 db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
	static const u8 orden[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
	u8 *lon = pide(g, 320);
	salta(g, 6);
	for (;;) {
		int n = cuatro(g);
		u32 t = cuatro(g);
		if (g->mal) return 0;
		if (t == 0x49484452) {
			g->W = cuatro(g), g->H = cuatro(g), g->prog = octeto(g), g->tipo = octeto(g), octeto(g), octeto(g);
			int e = octeto(g), p = g->prog;
			if (e || (p != 1 && p != 2 && p != 4 && p != 8 && p != 16) || g->tipo > 6 || g->tipo == 1 || g->tipo == 5 || (p < 8 && g->tipo != 0 && g->tipo != 3)) { g->mal = IMG_RARA; return 0; }  // interlaced
			if (!empieza(g, g->W, g->H)) return 0;
			int ca = g->tipo == 0 || g->tipo == 3 ? 1 : g->tipo == 4 ? 2 : g->tipo == 2 ? 3 : 4;
			g->porpunto = ca * p >> 3 ? ca * p >> 3 : 1, g->fila = (g->W * ca * p + 7) >> 3;
			g->vent = pide(g, 0x8000 + g->W * 3), g->la = pide(g, g->fila + 16), g->lb = pide(g, g->fila + 16);
			if (g->mal) return 0;
			g->la += 16, g->lb += 16;
			for (int i = 0; i < g->fila; i++) g->lb[i] = 0;
			salta(g, 4);
		} else if (t == 0x504c5445 && n <= 768) {
			for (int i = 0; i < n; i++) g->pal[i] = octeto(g);
			salta(g, 4);
		} else if (t == 0x49444154) { g->rst = n; break; }
		else salta(g, n + 4);
	}
	if (!g->vent) { g->mal = IMG_ROTA; return 0; }
	g->bits = g->nb = g->marca = g->y = 0, g->x = -1;
	ibits(g, 16);
	for (int fin = 0; !fin && !g->mal && g->y < g->H;) {
		fin = ibits(g, 1);
		int t = ibits(g, 2);
		if (t == 0) {
			g->bits = g->nb = 0;
			int n = ib(g);
			n |= ib(g) << 8, ib(g), ib(g);
			while (n-- && !g->mal) da(g, ib(g));
			continue;
		}
		if (t == 3) { g->mal = IMG_ROTA; break; }
		if (t == 1) {
			for (int i = 0; i < 288; i++) lon[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
			hace_inf(&g->l, lon, 288);
			for (int i = 0; i < 30; i++) lon[i] = 5;
			hace_inf(&g->d, lon, 30);
		} else {
			int nl = ibits(g, 5) + 257, nd = ibits(g, 5) + 1, nc = ibits(g, 4) + 4, i = 0;
			for (int j = 0; j < 19; j++) lon[orden[j]] = j < nc ? ibits(g, 3) : 0;
			hace_inf(&g->l, lon, 19);
			if (nl > 286) { g->mal = IMG_ROTA; break; }
			while (i < nl + nd && !g->mal) {
				int s = isim(g, &g->l), v = 0, r;
				if (s < 16) { lon[i++] = s; continue; }
				if (s == 16) v = i ? lon[i - 1] : 0, r = 3 + ibits(g, 2);
				else r = s == 17 ? 3 + ibits(g, 3) : 11 + ibits(g, 7);
				while (r-- && i < nl + nd) lon[i++] = v;
			}
			hace_inf(&g->d, lon + nl, nd), hace_inf(&g->l, lon, nl);
		}
		while (!g->mal && g->y < g->H) {
			sueltos(g);
			int s = isim(g, &g->l);
			if (s < 256) { da(g, s); continue; }
			if (s == 256) break;
			if ((s -= 257) > 28) { g->mal = IMG_ROTA; break; }
			int n = lb[s] + (s < 8 || s == 28 ? 0 : ibits(g, (s - 4) >> 2));
			if ((s = isim(g, &g->d)) > 29) { g->mal = IMG_ROTA; break; }
			int q = g->vp - db[s] - (s < 4 ? 0 : ibits(g, (s - 2) >> 1));
			repite(g, q, n);
		}
	}
	if (g->mal == IMG_CORTADA && g->y > g->H / 2) g->mal = 0;
	return !g->mal;
}

// ---- 255 colours (0: see through), each the average of the points in its box of the colour cube
struct caja { int n; u8 lo[3], hi[3]; };
static int colores(struct img *g, u8 *o)
{
	int n = g->w * g->h, nc = 1;
	u16 *cu = pide(g, 65536);  // how many points of each colour of 15 bits
	struct caja *b = pide(g, 255 * sizeof *b);
	u32 *s = pide(g, 256 * 16);
	if (g->mal) return 0;
	#define COL(p) ((p)[0] >> 3 << 10 | (p)[1] >> 3 << 5 | (p)[2] >> 3)
	for (int i = 0; i < 32768; i++) cu[i] = 0;
	for (int i = 0; i < n; i++) cu[COL(g->rgb + i * 3)]++;
	b[0].n = n;
	for (int k = 0; k < 3; k++) b[0].lo[k] = 0, b[0].hi[k] = 31;
	for (int que = 0, nuevo = 1;;) {
		for (int v = 0; v < 2; v++) {  // the box, no bigger than what is in it
			struct caja *q = &b[v ? nuevo : que];
			if (v && nc == 1) break;
			int lo[3] = {31, 31, 31}, hi[3] = {0, 0, 0};
			for (int r = q->lo[0]; r <= q->hi[0]; r++) for (int e = q->lo[1]; e <= q->hi[1]; e++) for (int a = q->lo[2]; a <= q->hi[2]; a++) {
				if (!cu[r << 10 | e << 5 | a]) continue;
				if (r < lo[0]) lo[0] = r;
				if (r > hi[0]) hi[0] = r;
				if (e < lo[1]) lo[1] = e;
				if (e > hi[1]) hi[1] = e;
				if (a < lo[2]) lo[2] = a;
				if (a > hi[2]) hi[2] = a;
			}
			for (int k = 0; k < 3; k++) q->lo[k] = lo[k], q->hi[k] = hi[k];
		}
		if (nc == 255) break;
		if (g->sigue && !g->sigue()) { g->mal = IMG_PARADA; return 0; }
		int mejor = 0, eje = 0;
		que = -1;
		for (int i = 0; i < nc; i++) for (int k = 0; k < 3; k++) {
			int l = b[i].hi[k] - b[i].lo[k], p = l * b[i].n;
			if (l > 0 && p > mejor) mejor = p, que = i, eje = k;
		}
		if (que < 0) break;
		struct caja *q = &b[que], *d = &b[nuevo = nc++];
		*d = *q;
		int t = 0, corte = q->lo[eje];
		for (int x = q->lo[eje]; x < q->hi[eje]; x++) {  // half of its points at each side
			int m[2][3];
			for (int k = 0; k < 3; k++) m[0][k] = k == eje ? x : q->lo[k], m[1][k] = k == eje ? x : q->hi[k];
			for (int r = m[0][0]; r <= m[1][0]; r++) for (int e = m[0][1]; e <= m[1][1]; e++) for (int a = m[0][2]; a <= m[1][2]; a++) t += cu[r << 10 | e << 5 | a];
			corte = x;
			if (t * 2 >= q->n) break;
		}
		q->hi[eje] = corte, d->lo[eje] = corte + 1, d->n = q->n - t, q->n = t;
	}
	for (int i = 0; i < nc; i++)  // from here on, whose each colour is
		for (int r = b[i].lo[0]; r <= b[i].hi[0]; r++) for (int e = b[i].lo[1]; e <= b[i].hi[1]; e++) for (int a = b[i].lo[2]; a <= b[i].hi[2]; a++) cu[r << 10 | e << 5 | a] = i + 1;
	for (int i = 0; i < 1024; i++) s[i] = 0, o[i] = 0;
	for (int i = 0; i < n; i++) {
		u8 *p = g->rgb + i * 3;
		int c = o[1024 + i] = cu[COL(p)];
		s[c * 4] += p[0], s[c * 4 + 1] += p[1], s[c * 4 + 2] += p[2], s[c * 4 + 3]++;
	}
	for (int i = 1; i <= nc; i++) if (s[i * 4 + 3]) for (int k = 0; k < 3; k++) o[i * 4 + 2 - k] = (s[i * 4 + k] + s[i * 4 + 3] / 2) / s[i * 4 + 3];
	o[0] = o[1] = o[2] = 1;
	return 1;
}

int imagen(img_lee *lee, img_sigue *sigue, u8 *buf, int trozo, u8 *mem, int cabe, u8 *sale, int *w, int *h)
{
	struct img *g = (struct img *)mem;
	for (int i = 0; i < (int)sizeof *g; i++) mem[i] = 0;
	g->lee = lee, g->sigue = sigue, g->mem = mem + ((sizeof *g + 15) & ~15), g->fin = mem + cabe;
	g->buf = buf, g->trozo = trozo;
	int m = dos(g);
	int bien = g->mal ? 0 : m == 0xffd8 ? jpeg(g) : m == 0x8950 ? png(g) : (g->mal = IMG_RARA, 0);
	if (!bien) return g->mal ? g->mal : IMG_ROTA;
	while (g->ty < g->h) cierra_fila(g), g->ty++;
	if (!colores(g, sale)) return g->mal;
	*w = g->w, *h = g->h;
	return 0;
}
