// SATURNET: the Link through controller port 2 instead of the SAROO's USB. Once a frame the menu clocks one
// exchange with the ESP32: it does what the ESP32 asks (read or write a piece of the mailbox) and gives the result
// in the next one. Lines, as measured on the adapter: PDR2 bit6 clock, bit4 data, bit3 frame (low) from the Saturn;
// bit1 data and bit0 acknowledge from the ESP32.
#include "main.h"
#include "smpc.h"
#include "link_mail.h"
#include "puerto2.h"

#define P2_PDR (*(volatile u8 *)0x20100077)
#define P2_DDR (*(volatile u8 *)0x2010007B)
#define P2_IOSEL (*(volatile u8 *)0x2010007D)
#define CLK 0x40
#define DAT 0x10
#define FRA 0x08
#define RET 0x02
#define ACK 0x01

int puerto2_on;
static u8 in[P2_MAX], out[P2_MAX];
static int pos, total, clk;     // the exchange under way: bytes done, bytes it has (0: none), the clock's level
static int fallos, espera = 100, buenas, fijo;

static void pausa(int n) { __asm__ volatile("1: dt %0\n bf 1b\n" : "+r"(n) : : "t"); }

static u32 crc16(const u8 *p, int n)
{
	u32 c = 0xffff;
	while (n--) {
		c ^= *p++ << 8;
		for (int k = 0; k < 8; k++) c = c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1;
	}
	return c & 0xffff;
}

static void cierra(void)
{
	P2_PDR = CLK | DAT | FRA;
	total = 0;
	pausa(500);  // long enough for the ESP32 to see it
}

static void mal(int linea)
{
	cierra();
	if (++fallos > 100000) fallos = 100;
	buenas = 0;
	if (linea && espera < 100) espera = espera + 25 > 100 ? 100 : espera + 25, fijo = 1;
}

void puerto2_fin(void)  // the port as the SMPC and the games expect it
{
	total = 0;
	if (puerto2_on) P2_PDR = CLK | DAT | FRA;
	P2_DDR = 0;
	P2_IOSEL = 0;
	puerto2_on = 0;
}

static int octeto(int s)
{
	int r = 0;
	for (int b = 0; b < 8; b++, s <<= 1) {
		int d = s & 0x80 ? DAT : 0, t = 1500;
		P2_PDR = clk | d;
		pausa(25);
		clk ^= CLK;
		P2_PDR = clk | d;
		int want = clk ? ACK : 0;
		while ((P2_PDR & ACK) != want)
			if (!--t) return -1;
		pausa(espera);
		r = r << 1 | (P2_PDR & RET ? 1 : 0);
	}
	return r;
}

// The header is in: is it whole, and what does it ask? The answer to a read goes in this same exchange.
static int cabecera(void)
{
	int n = in[5], off = in[3] << 8 | in[4];
	if (in[0] != 0x5A || crc16(in, 6) != (u32)(in[6] << 8 | in[7])) return 0;
	if (in[1] == P2_NADA) return 1;
	if (n < 1 || n > P2_DATOS || off + n > (int)sizeof(struct mail)) return 0;
	total = P2_CAB + n + 3;
	if (in[1] != P2_LEE) return 1;
	volatile u8 *m = (volatile u8 *)(MAIL_SS + off);
	out[8] = in[2];
	for (int i = 0; i < n; i++) out[9 + i] = m[i];
	u32 c = crc16(out + 8, n + 1);
	out[9 + n] = c >> 8, out[10 + n] = c;
	return 1;
}

static int escribe(void)
{
	int n = in[5], off = in[3] << 8 | in[4];
	const u8 *d = in + P2_CAB;
	if (crc16(d, n) != (u32)(d[n] << 8 | d[n + 1])) return 0;
	volatile u8 *m = (volatile u8 *)(MAIL_SS + off);
	if (n == 4 && !(off & 3)) *(volatile u32 *)m = d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3];
	else for (int i = 0; i < n; i++) m[i] = d[i];
	out[P2_CAB + n + 2] = in[2];
	return 1;
}

// A slice of time, right after a reading of the pad. An exchange that does not fit goes on in the next one: every bit
// waits for the ESP32 and the ESP32 for every bit, so a pause in the middle is only a pause.
void puerto2_visita(void)
{
	if (!puerto2_on) {
		P2_IOSEL = 2;  // port 2 by hand, port 1 still the SMPC's
		P2_PDR = CLK | DAT | FRA;
		P2_DDR = CLK | DAT | FRA;
		puerto2_on = 1, total = 0;
		return;
	}
	if (fallos > 30 && fallos++ % 16) return;  // nobody there: a look now and then
	u32 fin = get_timer() + MS2TICK(P2_MS);
	do {
		if (!total) {
			total = P2_CAB, pos = 0, clk = CLK;
			for (int i = 0; i < P2_MAX; i++) out[i] = 0;
			out[0] = 0xA5;
			P2_PDR = CLK | DAT;
			pausa(25);
		}
		int r = octeto(out[pos]);
		if (r < 0) {
			mal(0);
			return;
		}
		in[pos++] = r;
		if ((pos == P2_CAB && !cabecera()) || (in[1] == P2_ESCRIBE && pos == total - 1 && pos > P2_CAB && !escribe())) {
			mal(1);
			return;
		}
		if (pos < total) continue;
		int nada = in[1] == P2_NADA;
		cierra();
		fallos = 0;
		if (!fijo && ++buenas > 60 && espera > 40) espera -= 5, buenas = 0;  // as fast as the cable lets
		if (nada) return;
	} while ((int)(fin - get_timer()) > 0);
}
