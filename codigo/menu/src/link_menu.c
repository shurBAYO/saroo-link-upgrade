// The SAROO Link's menu, built into the SAROO's own (tpunix/SAROO Firm_Saturn, fetched and patched by
// menu/Makefile; none of its code is kept here). What it adds:
//   - the SAROO's lists (main menu, categories, games) drawn in the Link's look (menu/ui), with the game's cover
//     and its RetroAchievements beside the list;
//   - the Link's screens behind START: status and a QR of the web page, Wi-Fi (scan, password on the TV),
//     RetroAchievements (login on the TV, logout), the card's saves (copied to the Link);
//   - what the Link used to patch into ssfirm v0.9 behind its back, done here instead: the agent at game start
//     (RetroAchievements, pop-ups), the Link's buttons and reset in the menu (control.S's place), a game started
//     by name from the web page.
// The Link talks to it through the mailbox in link_mail.h.
#include "main.h"
#include "vdp2.h"
#include "smpc.h"
#include "ui.h"
#include "link_mail.h"
#include "puerto2.h"
#include "ajustes_sd.h"
#include "partidas.h"
#include "meter.h"
#define LEJOS __attribute__((section(".lejos")))  // ajustes.py: after the fonts, there is room
#include "fichas.h"
#include "imagen.h"
#include "agent_blob.h"
#include "control_blob.h"

extern MENU_DESC main_menu, sel_menu, category_menu;
extern int sel_mode, page, total_page;
extern int CHEAT_ADDRES;
void RUN_CHEAT(void);
void CHEAT_patch(void);
void patch_game(char *id);
u8 *find_font(int ucs);
int pad_read_raw(void);
int bios_cd_cmd(int type);
void lang_next(void);
extern char *menu_str[], *update_str;
extern int menu_str_nr, update_index;

// The SAROO's languages, in its lang_id order (language.c's lang_list), each named in itself.
static const char *const lang_names[] = {"简体中文", "English", "Português (Brasil)", "日本語", "Français", "Русский", "繁體中文",
                                         "Deutsch", "Español", "Italiano", "Polski", "Svenska", "Ελληνικά", "Română"};
#define LANGS ((int)(sizeof lang_names / sizeof *lang_names))

static struct mail *const mb = (struct mail *)MAIL_SS;
#define RD(f) (*(volatile uint32_t *)&mb->f)
#define WR(f, v) (*(volatile uint32_t *)&mb->f = (v))

// ss-agent's blocks, at the addresses the Link's tools know them by (read through the cache: | 0x20000000)
#define AGENT 0x02F00000
#define AGENT_ENABLED (*(volatile u32 *)0x22F0041C)
#define CONTROL ((volatile u32 *)0x22F20000)
#define BUTTONS CONTROL[0x100 / 4]
#define VCALLS CONTROL[0x104 / 4]

static struct ui_state st;
_Static_assert(SETS <= sizeof st.card / sizeof *st.card, "ui_state.card holds every setting");
static int screen = -1;     // on the TV: UI_LIST or UI_GAMES (a menu), or one of the Link's screens
static MENU_DESC *shown;    // the menu on the TV
static int first;           // the menu's first row on the TV (a list longer than the screen)
static char title[64], status[160], ack[160];  // a text in Cyrillic or in kanji takes two or three bytes a letter
static int inited, agent_ok, alive;
static u32 last_beat, quiet = 1000, every, last_sum, pending, pending_for;
static int saved_lang, built_lang;  // the lang_id on the card, the one main_menu's texts are in
static int theme, saved_theme, theme_known;  // ui.h's theme on the TV, the one on the card, and whether that was read
static int applying = -1, apply_to;  // the card's setting (SET_*) asked of the Link, to count at once when it is done
static int picture_off;              // the card's picture was put aside since power on: the SAROO may still hold it
static u32 last_tr;
static int texts, lang_wait;         // texts: the language of the Link's texts changed, every screen is to be drawn again
static u16 layers = 0x0003;          // BGON as gif_timer left it (the register does not read back)

#define T(en, pt) ((char *)ui_tr(en, pt))  // the SAROO's snprintf takes its text without const

// SATURNET: everything is drawn out of sight, in free memory of the cartridge, and only the finished rows go to the
// screen: nobody sees the menu rubbed out and drawn again.
#define LIENZO ((u8 *)0x22FA0000)  // 120 KB of the FPGA's 8 MB "free space", past the soft UART (0x02F60000)
static void muestra(void)
{
	for (int y = ui_y0; y < ui_y1; y++) scu_dmemcpy((u8 *)VDP2_VRAM + y * 512, LIENZO + y * 512, UI_W, 2);
	ui_y0 = UI_H, ui_y1 = 0;
}
#define ui_draw(a, b) (ui_draw(a, b), muestra())
#define ui_draw_rows(a, b) (ui_draw_rows(a, b), muestra())
#define ui_draw_header(a) (ui_draw_header(a), muestra())
#define ui_draw_footer(a) (ui_draw_footer(a), muestra())

static void copy(char *d, const char *s, int n)
{
	while (--n > 0 && *s) *d++ = *s++;
	*d = 0;
}

static int len(const char *s)
{
	int n = 0;
	while (s[n]) n++;
	return n;
}

// ---------------------------------------------------------------- the Saturn side of the Link

// ss-agent's blob was made for ssfirm v0.9's addresses: those four literals become this menu's.
static int put_agent(void)
{
	static const u32 v09[4] = {0x020073cc, 0x020065d8, 0x0201731c, 0x020065c4};
	const u32 ours[4] = {(u32)patch_game, (u32)CHEAT_patch, (u32)&CHEAT_ADDRES, (u32)RUN_CHEAT + 0x1c};
	volatile u32 *dst = (volatile u32 *)(AGENT | 0x20000000);
	int hits = 0;
	for (unsigned i = 0; i < sizeof agent_blob; i += 4) {
		u32 w = agent_blob[i] << 24 | agent_blob[i + 1] << 16 | agent_blob[i + 2] << 8 | agent_blob[i + 3];
		for (int k = 0; k < 4; k++)
			if (w == v09[k]) w = ours[k], hits++;
		dst[i / 4] = w;
	}
	dst[0x1000 / 4] = dst[0x1004 / 4] = 0;  // the watch list: empty
	AGENT_ENABLED = 0;
	// The agent finds its way back by RUN_CHEAT's frame: pr pushed first, the call to it at +0x18 (built the
	// same as v0.9's by this compiler; menu/Makefile checks it too).
	const u16 *rc = (const u16 *)RUN_CHEAT;
	return hits == 4 && rc[0] == 0x4f22 && (rc[0x18 / 2] & 0xf0ff) == 0x400b;
}

int sd_fallo;  // of the last write that did not go: what the SAROO said
int sd_escribe(char *name, int offset, int size, void *buf);
static void set_theme(int n)
{
	unsigned int pal[UI_PALETTE_N];
	volatile u32 *cram = (volatile u32 *)VDP2_CRAM;
	ui_theme(n, pal);
	for (int i = 0; i < UI_PALETTE_N; i++) cram[i] = pal[i];
	theme = n;
	st.theme_name = ui_theme_name(n);
}

// SATURNET: may the Saturn itself read and write the card (the SAROO's own FILERD and FILEWR)? A small file of ours,
// written and read back; the answer for the ESP32's log: 1 yes, 0x100 | what write_file said, 0x200 | read_file, 0x300 differs.
static void prueba_sd(void)
{
	static u32 a, b;
	int r;
	a = 0x5A7E0000 | (TVSTAT & 0xff), b = 0;
	if ((r = sd_escribe("/SAROO/saturnet.tst", -1, 4, &a)) < 0) r = 0x100 | (r & 0xff);
	else if ((r = read_file("/SAROO/saturnet.tst", 0, 4, &b)) < 0) r = 0x200 | (r & 0xff);
	else r = a == b ? 1 : 0x300;
	*(volatile u32 *)&mb->pad0[0] = r;
}

// SATURNET: the card's settings, read and written by the Saturn (ajustes_sd.c). They go in the mailbox where SAROO
// Link's ESP32 would put them, so the screens are the same.
static const unsigned char *textos_sd;  // the texts of the language in use, from the card; 0: the ESP32's
static const char *hecho;               // a setting just done here: what to say, in the place of the Link's answer

// SATURNET: the menu's music. The SAROO opens it at power on; from there it is a CD track, stopped and played as one.
// Not with a second SSCMD_STARTUP: that one also wipes the picture's decoder, and if it was at work the SAROO never comes
// back (28/12/2026: the menu frozen on the console, turning the music on).
static int sonando, una_vez;  // it is playing; bgsound.pcm: once, not round and round

static int recien;  // it has just been told to stop, and may be at its last read of the card
static void calla(void)  // stops where it is
{
	recien = 1;
	CDCMD c = {0x11ff, 0xffff, 0, 0}, r;  // Seek to nowhere: a pause
	cdc_cmd(0, &c, &r, "pause");
}

static void toca(int seguir)  // from where it was, or from the start
{
	int modo = una_vez ? 0 : 0x0f;  // 0x0f: over and over
	CDCMD c = {0x1000, 0x0100, modo << 8, 0x0163}, r;  // track 1, whole
	if (seguir) c.cr1 = 0x10ff, c.cr2 = 0xffff, c.cr3 = (0x80 | modo) << 8 | 0xff, c.cr4 = 0xffff;
	cdc_cmd(0, &c, &r, "play");
}

// Every write goes through here. The music's last read must be over (the SAROO stops it when it can, not at once), and
// a write that fails is tried again: the SAROO gives up when the card is busy a tenth of a second.
// The picture is stopped too: with it going, the console could not write the covers' list (30/12/2026); before, a cover on
// the TV stopped it, and it could.
static int sd_st;  // 0 the music's, 1 ours, 2 ours as soon as something is written
static void sd_mia(int mia);
static int gif_para(void), en_lista = -1;  // the game pointed at, -1 out of the list
static void gif_sigue(void);
int sd_escribe(char *name, int offset, int size, void *buf)
{
	int n = 0, era = sd_st;
	if (era != 1) sd_st = 0, sd_mia(1);  // the music waits for every writing
	int gif = gif_para();
	if (recien) recien = 0, refrescos(8);
	for (int i = 0; i < 4; i++) {
		n = write_file(name, offset, size, buf);
		if (n == size) break;
		sd_fallo = n;
		refrescos(10);
	}
	if (gif) gif_sigue();
	if (!era) sd_mia(0);
	return n;
}

// The SAROO reads the music from the card by itself, and its file system cannot do two things at once: with the music
// going, a write of ours could land in the wrong place. So the music waits while the menu uses the card.
static int con_video(void);
// Silent while it does: on the console, the cut was heard as noise (30/12/2026). Only in here, so that no game starts mute.
#define VOLUMEN (*(volatile u16 *)0x25B00400)
// Reading, it goes on, as in the SAROO's own menu, which reads its covers with the music playing; only a writing stops it, and
// what is read to be written back (sd_mia(1)).
static void sd_mia(int mia)  // 1 now, 2 if something is written, 0 no more
{
	if (mia == 2) { if (!sd_st) sd_st = 2; return; }
	if (mia) VOLUMEN = 0x0200;
	if (sonando && (mia || sd_st != 2)) mia ? calla() : con_video() ? (void)0 : toca(1);
	if (!mia) VOLUMEN = 0x020f;
	sd_st = mia;
}
void sd_ya(void) { if (sd_st == 2) sd_mia(1); }

static void lee_ajustes(void)
{
	int e = cfg_abre();
	WR(card[SET_SORT], cfg_valor("sort_mode", 0));
	WR(card[SET_UPDATE], cfg_valor("auto_update", 0) ? 1 : 0);
	WR(card[SET_THEME], cfg_valor("link_theme", 0));
	// The SAROO plays and shows them when their files are there. SAROO Link renames the file to have it off; here the
	// file stays, and the menu remembers what was chosen (keys of ours, which the SAROO does not know) and does it.
	int music = !sd_hay("/SAROO/bgsound.pcm") && !sd_hay("/SAROO/bgsound_r.pcm") ? 0 : cfg_valor("link_music", 1) ? 1 : 2;
	int picture = !sd_hay("/SAROO/mainmenu_bg.gif") ? 0 : cfg_valor("link_background", 1) ? 1 : 2;
	WR(card[SET_MUSIC], music);
	WR(card[SET_BACKGROUND], picture);
	WR(card[SET_REST], cfg_valor("link_rest", 1) ? 1 : 2);
	una_vez = sd_hay("/SAROO/bgsound.pcm");
	sonando = music == 1;
	if (picture == 2) picture_off = 1;
	WR(card_known, !e);
}

static void pon_textos(void)
{
	sd_mia(2);
	textos_sd = lang_id == 1 || lang_id == 2 ? 0 : sd_textos(lang_id);
	sd_mia(0);
	ui_tr_table = textos_sd ? textos_sd : mb->tr;
}

static void guarda_ajuste(const char *key, int value)
{
	static const char *const keys[] = SET_KEYS;
	int which = -1;
	for (int i = 0; i < SETS; i++) if (!strcmp((char *)keys[i], (char *)key)) which = i;
	sd_mia(1);
	int e = which == SET_MUSIC ? cfg_pon("link_music", value == 1) : which == SET_BACKGROUND ? cfg_pon("link_background", value == 1) : which == SET_REST ? cfg_pon("link_rest", value == 1) : cfg_pon(key, value);
	sd_mia(0);
	if (!e && which >= 0) WR(card[which], value);
	hecho = e == CFG_PERDIDO ? T("saroocfg.txt is damaged: use saroocfg.bak.", "saroocfg.txt danificado: use saroocfg.bak.")
	      : e == CFG_GRANDE ? T("saroocfg.txt is too big to change here.", "saroocfg.txt grande demais pra mudar aqui.")
	      : e ? T("Could not change it.", "Não deu pra mudar.")
	      : which == SET_SORT || which == SET_UPDATE ? T("Saved. Counts from the next power-on.", "Salvo. Vale quando ligar de novo.")
	      : T("Saved on the card.", "Salvo no cartão.");
}

static void link_init(void)
{
	set_theme(0);
	ui_fb = LIENZO;
	ui_pitch = 512;
	if (RD(magic) != MAIL_MAGIC) memset(mb, 0, sizeof *mb);  // power on: whatever the SDRAM held
	last_beat = RD(beat);  // the Link's last beat before this boot is no sign of it: only a new one is (tick)
	WR(frames, 0);
	WR(cmd_done, RD(cmd_seq));  // nothing asked before this boot is done now
	WR(screen, SCREEN_MENU);
	WR(lang, lang_id);  // before the magic: the Link sends this language's texts as soon as it sees the menu
	ui_tr_table = mb->tr;
	WR(magic, MAIL_MAGIC);
	for (unsigned i = 0; i < sizeof control_blob; i += 4)
		CONTROL[i / 4] = control_blob[i] << 24 | control_blob[i + 1] << 16 | control_blob[i + 2] << 8 | control_blob[i + 3];
	for (int i = 0x100; i < 0x140; i += 4) CONTROL[i / 4] = 0;
	agent_ok = put_agent();
	saved_lang = built_lang = ui_lang = lang_id;  // the SAROO read it from the card at power on
	sd_hay("/SAROO/saroocfg.txt");  // answered when the SAROO is done with its power on: the music is going now
	calla();
	prueba_sd();
	lee_ajustes();
	fichas_lee();
	if (RD(card_known)) {  // the theme chosen before, already in the first drawing
		theme_known = 1;
		saved_theme = RD(card[SET_THEME]) < UI_THEMES ? RD(card[SET_THEME]) : 0;
		if (saved_theme != theme) set_theme(saved_theme);
	}
	pon_textos();
	if (sonando) toca(1);  // stopped at the beginning of this, for the settings
	last_tr = textos_sd ? (u32)lang_id : *(volatile u32 *)(mb->tr + 4);  // these are the ones about to be drawn
	inited = 1;
}

// The console's clock from the Link's (NTP), once per power on: SMPC SETTIME. Only between two readings of the
// pad: pad_read_raw has the SMPC busy with INTBACK from VBlank in until a reading comes back, and it starts the
// next one at the next VBlank in. Out of VBlank after a reading, the SMPC is ours.
static int clock_set, pad_got, pad_now;
static int guarda, guarda_n;  // SATURNET: a button pressed while a picture was made (cede): given to the menu after it

static void set_clock(void)
{
	volatile u8 *n = (volatile u8 *)mb->now;
	u8 t[7];
	for (int i = 0; i < 7; i++) t[i] = n[i];
	while (SF & 1);
	SF = 1;
	IREG0 = t[0], IREG1 = t[1], IREG2 = t[2], IREG3 = t[3], IREG4 = t[4], IREG5 = t[5], IREG6 = t[6];
	COMREG = 0x16;  // SETTIME
	while (SF & 1);
	clock_set = 1;
}

// The SAROO's pad, and the Link's buttons on top (control.S's vpad, the same words): bit 31 resets.
int pad_read(void)
{
	if (inited && alive && pad_got && !clock_set && mb->now_ok == 1 && !(TVSTAT & 0x0008)) set_clock();
	int bits = pad_read_raw();
	if (!inited) return bits;
	VCALLS = VCALLS + 1;  // the Link sees the menu alive
	if (bits == -1) return -1;
	if (guarda_n) guarda_n--, bits |= guarda;
	pad_got = pad_now = 1;
	u32 b = BUTTONS;
	if (b & 0x80000000) {
		BUTTONS = 0;
		while (SF & 1);
		SF = 1;
		COMREG = 0x0d;  // SYSRES: as the console's reset button
		while (1);
	}
	return bits | (b & 0xffff);
}

static int vive = 1, parada;  // SATURNET: is the picture moving; how long since it was stopped, with the pad still
static int espera;       // SATURNET: the line under the games, still for how long
static int con_trucos;   // codes on in the game that starts
static char lanzado[64];  // and which it is
static char de_verdad[64];  // a game's name by its disc's number, for whoever looks it up

// read_1st's call: the agent when it is in place (it calls patch_game itself and adds its hook).
void link_patch_game(char *id)
{
	puerto2_fin();
	serie_apunta(lanzado, id);
	// SATURNET: no agent inside the games until something needs it. It runs on every interrupt and with it Coup's
	// menus did not show on the console (22/12/2026). Build with -DAGENTE to put it back.
	// Since 28/12/2026 it goes in with the games that have a cheat on (avisa_juego), and only with those.
	if (!inited || !agent_ok || !con_trucos) {
		patch_game(id);
		return;
	}
	AGENT_ENABLED = 1;
	*(volatile u8 *)0xfffffe92 |= 0x10;  // CCR: purge the cache, the agent was written behind it
	((void (*)(char *))AGENT)(id);  // it leaves the last game's cheats off
	*(volatile u32 *)0x22F0043C = 1;  // CHEATS: the list is in its place since avisa_juego
}

static int llega;  // the picture, not a cover, is what the layer has
// The MCU's cover, into the box beside the list (gif_timer, main.c). Covers are 128 wide; taller ones are cut.
void link_cover(int flag, int *w, int *h, int *x, int *y)
{
	llega = flag < 3;
	int clear = flag < 3 && !picture_off;  // the card's background picture is in the layer: our backdrop makes way for it
	layers = flag == 3 ? 0x0203 : 0x0003;
	if (clear != ui_sky_clear) {
		ui_sky_clear = clear;
		if (shown) ui_draw(screen, &st);
	}
	if (clear) {
		CCRNA = 0x0F00;  // SATURNET: the picture at 16/32 (SAROO Link: 12/32; the SAROO's own menu: 24/32), as it is behind the panels too
		return;
	}
	if (*h > UI_COVER_H) *h = UI_COVER_H;
	*x = UI_COVER_X + (UI_COVER_W - *w) / 2;
	*y = UI_COVER_Y + (UI_COVER_H - *h) / 2;
	int cover = flag == 3;
	if (cover != st.cover) {
		st.cover = cover;
		if (screen == UI_GAMES) ui_draw_rows(UI_GAMES, &st);
	}
}

// SATURNET: the moving picture and the cover at once. The SAROO has one place for both, so with a picture on the card
// the cover does not go through it: the menu reads it from cover.bin and it is a sprite (VDP1), over the other layers.
#define TAPA_BUF ((u8 *)0x22F50000)  // VIDEO_BUF's: never both
static unsigned tapa_quiere, tapa_hay;  // where in cover.bin: the one to be shown; the one the VDP1 has (0: none)
static int tapa_w, tapa_h, tapa_en, tapa_falta;  // is it seen; frames to wait before it is read
static int fondo(void);
// The covers already read, kept: going through the list does not touch the card, and so does not stop the music.
#define CARAS_MEM ((u8 *)0x22800000)  // 3 MB of free cartridge memory
#define CARAS_CABEN 0x300000
static struct { u32 cual, donde; short w, h; } guardada[192];
static int guardadas;
static u32 guardado;
static int tengo(u32 cual) { for (int i = 0; i < guardadas; i++) if (guardada[i].cual == cual) return i; return -1; }
static int caben(void) { return guardadas < 192 && guardado + 1024 + 128 * 256 <= CARAS_CABEN; }
static void ten(u32 cual, int w, int h)  // TAPA_BUF's
{
	if (tengo(cual) >= 0) return;
	if (!caben()) guardadas = guardado = 0;
	u32 *o = (u32 *)(CARAS_MEM + guardado), *d = (u32 *)TAPA_BUF;
	guardada[guardadas].cual = cual, guardada[guardadas].donde = guardado, guardada[guardadas].w = w, guardada[guardadas++].h = h;
	for (int i = 0; i < 256 + w * h / 4; i++) o[i] = d[i];
	guardado += 1024 + w * h;
}
static void tapa_quita(void)
{
	if (tapa_en) *(volatile u16 *)VDP1_RAM = 0x8000;
	if (tapa_en && !fondo()) BGON = layers;
	tapa_en = 0;
}
static void tapa_ve(void)
{
	if (!tapa_hay) return;
	*(volatile u16 *)VDP1_RAM = 0x0009;
	tapa_en = 1;
	if (!fondo()) BGON = layers & ~2;  // with no moving picture, that layer has the SAROO's own cover: not under this one
}
static void tapa_st(int cover)
{
	if (cover == st.cover) return;
	st.cover = cover;
	if (screen == UI_GAMES && shown) ui_draw_rows(UI_GAMES, &st);
}
// SATURNET: the images of the game's own folder (fichas.c, propia_*; imagen.c). SABE: what is known of each game of the list:
// 0 nothing yet, 1 it has none, 2 + which. One is marked in tapa_quiere by its game and its number, over any place in cover.bin.
#define SABE ((volatile u8 *)0x22C44000)
#define PROPIA(index, k) (0x80000000u | (index) << 6 | (k))
#define TALLER 0x02D00000  // 1.75 MB of free cartridge memory, through the cache: the file in pieces, room for the big ones, the result
#define T_FILE 0x80000
#define T_SALE (TALLER + 0x1C0000)
#define RAPIDA 0x06010000  // the Saturn's own memory, idle while the menu (which lives in the cartridge) is up, and much faster
#define RAPIDA_N 0xE0000
#define RAPIDA_PILA 0x060FFF00
static int en_lista;
static int tick(void);
static int vblank(void);
static void folder_of(int index, char *out, int n);
static char leyendo[204];
static int nuevas_van, nuevas_hay, nuevas_k;  // nuevas()
void gif_timer(void);
// imagen.c, many times a second: is there a button? The rest of the menu goes on meanwhile: the picture behind it moves, and
// the adapter is visited. A reading of the pad is asked for at a VBlank and answered later: the only wait is for the VBlank,
// and mostly when it is about to come.
static int cede(void)
{
	static u32 ultimo;  // the last VBlank seen
	static u8 vez, pide;
	if (guarda_n) return 0;
	u32 van = get_timer() - ultimo, cuadro = TVSTAT & 1 ? MS2TICK(20) : MS2TICK(50) / 3;
	if (pide && van < 2 * cuadro) {
		int p = pad_read();
		if (p == -1) return 1;
		pide = 0;
		if (++vez & 7) pad_now = 0;  // the visit to the adapter takes most of a picture: one in eight
		vblank();
		if (p > 0) { guarda = p, guarda_n = 7; return 0; }
		return 1;
	}
	if (!(TVSTAT & 8)) {
		pad_read();  // the last one, over
		if (van < 3 * cuadro && van % cuadro < cuadro * 3 / 4) return 1;
		vblank();
		while (!(TVSTAT & 8));
	}
	ultimo = get_timer(), pide = 1;
	pad_read();
	if (vblank()) tick();
	gif_timer();
	return 1;
}
static int suya;       // is the card ours now (sd_mia): only while it is read, so that the music goes on while the picture is made
static u32 t_lee;      // time spent reading, for the adapter's log
static int lee_trozo(int donde, int n, u8 *a)
{
	if (!suya) sd_mia(2);
	u32 t = get_timer();
	n = read_file(leyendo, donde, n, (void *)((u32)a | 0x20000000));
	t_lee += get_timer() - t;
	sd_mia(0), suya = 0;
	*(volatile u8 *)0xfffffe92 |= 0x10;  // purge the cache: the SAROO wrote behind it
	return n;
}
static struct { u8 *mem; int cabe, *w, *h; } pide_img;
static int hazla(void)
{
	return imagen(lee_trozo, cede, (u8 *)TALLER, T_FILE, pide_img.mem, pide_img.cabe, (u8 *)T_SALE, pide_img.w, pide_img.h);
}
static int __attribute__((noinline)) en_rapida(int (*f)(void))  // with the stack in the fast memory too
{
	register int r0 __asm__("r0");
	register int (*r4)(void) __asm__("r4") = f;
	__asm__ volatile("mov r15,r8\n\tmov %2,r15\n\tjsr @%1\n\tnop\n\tmov r8,r15"
		: "=r"(r0), "+r"(r4) : "r"(RAPIDA_PILA) : "r1", "r2", "r3", "r5", "r6", "r7", "r8", "pr", "mach", "macl", "t", "memory");
	return r0;
}
// The folder's image k, small, into TAPA_BUF. 1; 0 there is not; or imagen.c's reason.
static int propia(const char *juego, int k, int *w, int *h, int avisa)
{
	unsigned suma;
	if (!propia_hay(juego, k, leyendo, &suma)) return 0;
	if (propia_lista(leyendo, suma, TAPA_BUF, w, h)) return 1;
	if (avisa) st.prepara = 1, ui_draw_rows(screen, &st);
	int e = 0;
	u32 t = get_timer();
	suya = 1, t_lee = 0;
	for (int i = 0; i < 2; i++) {  // twice, if the card gave something wrong
		pide_img.mem = (u8 *)RAPIDA, pide_img.cabe = RAPIDA_N, pide_img.w = w, pide_img.h = h;
		e = en_rapida(hazla);
		if (e == IMG_GRANDE) pide_img.mem = (u8 *)TALLER + T_FILE, pide_img.cabe = 0x1C0000 - T_FILE, e = en_rapida(hazla);
		if (!e || e == IMG_PARADA) break;
		*(volatile u32 *)&mb->pad0[0] = 0xD0000 | -e << 8 | i << 7 | k;  // to the adapter's log
	}
	t = get_timer() - t;
	if (!suya) sd_mia(2), suya = 1;
	for (u32 *q = (u32 *)RAPIDA; q < (u32 *)RAPIDA_PILA; q++) *q = 0;  // as it was, for whatever game comes next
	if (!e) {
		u32 a = t_lee / MS2TICK(100), b = (t - t_lee) / MS2TICK(100);
		*(volatile u32 *)&mb->pad0[0] = 0xC0000 | (a > 255 ? 255 : a) << 8 | (b > 255 ? 255 : b);  // tenths: reading, making
		for (int i = 0; i < 1024 + *w * *h; i++) TAPA_BUF[i] = ((u8 *)T_SALE)[i];
		propia_guarda(leyendo, suma, TAPA_BUF, *w, *h);
	}
	if (avisa) st.prepara = 0, ui_draw_rows(screen, &st);
	return e ? e : 1;
}
static int propia_de(int index, const char *juego)  // the one the list shows: its number, -1 none, -2 not known yet
{
	int m = caratula_mia(juego);
	if (m) return m >= CARA_BIN ? -1 : m - 1;
	return index >= 4096 || !SABE[index] ? -2 : SABE[index] - 2;
}
static void apunta(int index);
static void tapa_fuera(void) { tapa_quita(), tapa_hay = tapa_quiere = 0, tapa_falta = 0; }
static void tapa_lee(void)
{
	int w = tapa_w, h = tapa_h, n = w * h + 1024;
	volatile u16 *v = (volatile u16 *)VDP1_RAM;
	int bien = 0, k = -1, ya = -1;
	u8 *b = TAPA_BUF;
	char juego[64];
	if (en_lista >= 0) folder_of(en_lista, juego, sizeof juego), k = propia_de(en_lista, juego);
	if (k >= 0) ya = tengo(PROPIA(en_lista, k));
	else if (k == -1 && tapa_quiere && !(tapa_quiere >> 31)) ya = tengo(tapa_quiere);
	sd_mia(2);
	if (ya >= 0) {
		w = guardada[ya].w, h = guardada[ya].h, b = CARAS_MEM + guardada[ya].donde, bien = 1;
		if (k >= 0) tapa_quiere = PROPIA(en_lista, k);
		if (k >= 0 && !vive && fondo()) vive = 1, SS_ARG = 0xc000, SS_CMD = SSCMD_SELECT;
	} else if (en_lista >= 0) {
		int van = k == -2 ? 0 : k;
		for (; van >= 0 && van < (k == -2 ? 3 : k + 1); van++) {
			bien = propia(juego, van, &w, &h, 1);
			if (bien == IMG_PARADA) { tapa_falta = 20; sd_mia(0); return; }  // a button: later
			if (bien > 0) break;
		}
		if (k == -2 && en_lista < 4096) SABE[en_lista] = bien > 0 ? van + 2 : 1;
		if (bien > 0) {
			tapa_quiere = PROPIA(en_lista, van);
			if (!vive && fondo()) vive = 1, SS_ARG = 0xc000, SS_CMD = SSCMD_SELECT;  // the SAROO's own one, out
		}
	}
	if (bien <= 0) {
		if (!tapa_quiere || tapa_quiere >> 31) { sd_mia(0); if (tapa_quiere) tapa_fuera(), tapa_st(0); return; }
		w = tapa_w, h = tapa_h, n = w * h + 1024;
		bien = read_file("/SAROO/cover.bin", tapa_quiere, n, TAPA_BUF) == n;
	}
	sd_mia(0);
	tapa_quita(), refrescos(1);
	tapa_hay = 0;
	if (!bien) { tapa_quiere = 0, tapa_st(0); return; }
	if (ya < 0) ten(tapa_quiere, w, h);
	for (int i = 0; i < 256; i++) ((volatile u32 *)VDP2_CRAM)[512 + i] = b[i * 4] << 16 | b[i * 4 + 1] << 8 | b[i * 4 + 2];
	for (int i = 0; i < w * h / 4; i++) ((volatile u32 *)(VDP1_RAM + 0x1000))[i] = ((u32 *)(b + 1024))[i];
	int hh = h > UI_COVER_H ? UI_COVER_H : h, ww = w * hh / h;  // whole, if it is taller than the box
	int x = UI_COVER_X + (UI_COVER_W - ww) / 2, y = UI_COVER_Y + (UI_COVER_H - hh) / 2;
	for (int i = 1; i < 0x40; i++) v[i] = 0;
	v[0x0a] = UI_W - 1, v[0x0b] = UI_H - 1;                       // system clip
	v[0x10] = 0x000a;                                            // the origin
	v[0x20] = hh != h, v[0x22] = 0x00e0, v[0x23] = 0x0200, v[0x24] = 0x1000 / 8, v[0x25] = w / 8 << 8 | h;  // 256 colours, from 512
	v[0x26] = x, v[0x27] = y, v[0x2a] = x + ww - 1, v[0x2b] = y + hh - 1;
	v[0x30] = 0x8000;
	SPCTL = 0, PRISA = 0x0707, PRISB = PRISC = PRISD = 0x0707;
	CRAOFB = 0;
	VDP1_REG_TVMR = 0, VDP1_REG_FBCR = 0, VDP1_REG_EWDR = 0, VDP1_REG_EWLR = 0, VDP1_REG_EWRR = UI_W / 8 << 9 | (UI_H - 1);
	VDP1_REG_PTMR = 2;
	tapa_hay = tapa_quiere;
	tapa_ve(), tapa_st(1);
}
static void tapa_tic(void) { if (tapa_falta && !--tapa_falta) tapa_lee(); }  // every frame with nothing pressed

static void cover_below(void)  // the cover's layer back under ours (cover_top in main.c puts it over)
{
	tapa_quita();
	vdp2_win0(-1, 0, 0, 0, 0, 0);
	PRINA = 0x0707;
}

// SATURNET: which game is about to start (index < 0: a real disc), told to the adapter for Discord: from here on nobody
// tells it anything else. It says it has it at once; with no adapter, no wait.
static int vblank(void);
static void folder_of(int index, char *out, int n);
void avisa_juego(int index)
{
	char name[64];
	copy(name, "", sizeof name);
	con_trucos = 0, lanzado[0] = de_verdad[0] = 0;
	if (index >= 0) {
		folder_of(index, name, sizeof name);
		copy(lanzado, name, sizeof lanzado);
		sd_mia(1);
		con_trucos = trucos_prepara(name, (volatile unsigned *)0x22F00600);
		char id[20];
		if (con_trucos && serie_de(name, id) && cfg_exmem(id) == 3) con_trucos = 0;  // it uses the memory they would be in
		copy(de_verdad, nombre_de(name), sizeof de_verdad);
		sd_mia(0);
	}
	if (!alive) return;
	u32 seq = RD(req_seq) + 1;
	copy(mb->req_text[0], name, 64);
	copy(mb->req_text[1], de_verdad, 64);  // for Discord: what the game is, whatever its folder is called
	WR(req, REQ_LAUNCHED);
	WR(req_seq, seq);
	pending = 0;
	for (int n = 90; n && RD(ack_seq) != seq;) {  // a second and a half at most; reading the pad is what moves the cable
		pad_read();
		if (vblank()) n--;
	}
}

static void launch(int index)
{
	char b[120];
	copy(status, T("Starting the game...", "Iniciando o jogo..."), sizeof status);
	st.status = status;
	tapa_fuera(), refrescos(2);  // the VDP1 as the game expects it: at rest and with nothing drawn
	VDP1_REG_PTMR = 0;
	if (screen >= 0) ui_draw_footer(&st);
	avisa_juego(index);
	puerto2_fin();
	vive = 0;
	SS_ARG = index;
	SS_CMD = SSCMD_LOADDISC;
	while (SS_CMD);
	int r = SS_ARG;
	if (!r) r = bios_cd_cmd(0);  // returns only when the game did not start
	snprintf(b, sizeof b, T("Could not start it (%d)", "Não iniciou (%d)"), r);
	copy(status, b, sizeof status);
	if (screen >= 0) ui_draw_footer(&st);
}

// ---------------------------------------------------------------- the mailbox

static int vblank(void)
{
	static int was;
	// SATURNET: right after a reading of the pad, never at the VBlank that starts the next one: an exchange takes
	// most of the picture, and one begun there made the menu miss every other reading.
	if (pad_now) pad_now = 0, puerto2_visita();
	int now = TVSTAT & 8, edge = now && !was;
	was = now;
	return edge;
}

// A game of the SAROO's list marked a favourite (the Link's stars, link_mail.h: fav).
static int fav(int index) { return index < MAIL_GAMES && (((volatile u8 *)mb->fav)[index / 8] >> (index & 7) & 1); }

static void estrellas(void)  // SATURNET: worked out again when the SAROO's list is another one (its other category)
{
	static u32 de = ~0u;
	u32 *q = (u32 *)IMGINFO_ADDR, v = q[0] * 31 + q[1];
	for (int i = 0; i < 16; i++) v = v * 31 + *(u32 *)((char *)IMGINFO_ADDR + 0x2804 + i * 4);
	if (v == de) return;
	de = v;
	for (int i = 0; i < 4096; i++) SABE[i] = 0;
	nuevas_van = nuevas_hay = nuevas_k = 0;
	fichas_marca(mb->fav);
}

static char de_juego[64];  // SATURNET: the folder of the game REQ_GAME or REQ_ABOUT was last asked of

static int bars(int rssi) { return rssi > -60 ? 4 : rssi > -70 ? 3 : 2; }

static void fill_link(void)
{
	st.link = alive;
	st.lang_name = lang_id < LANGS ? lang_names[lang_id] : "?";
	st.version = st.ssid = st.ip = st.clock = st.ra_user = 0;
	if (!alive) return;
	mb->version[15] = mb->ssid[35] = mb->ip[15] = mb->clock[7] = mb->ra_user[31] = 0;
	u32 f = RD(flags);
	st.version = mb->version;
	if (f & FLAG_WIFI) st.ssid = mb->ssid;
	if (mb->ip[0]) st.ip = mb->ip;
	if (mb->clock[0]) {
		static char hora[20];
		const volatile u8 *a = mb->now;  // SATURNET: and the day, out of the time the adapter leaves for the console's clock
		st.clock = mb->clock;
		if (mb->now_ok == 1 && a[1]) {
			int d = a[3], m = a[2] & 15, us = lang_id == 1;  // English: the month first
			int p = us ? m / 10 << 4 | m % 10 : d, q = us ? d : m / 10 << 4 | m % 10;
			snprintf(hora, sizeof hora, "%d%d/%d%d/%d%d  %s", p >> 4, p & 15, q >> 4, q & 15, a[1] >> 4, a[1] & 15, mb->clock);
			st.clock = hora;
		}
	}
	if (f & FLAG_RA) st.ra_user = mb->ra_user;
	st.rssi = (int)RD(rssi);
	st.ra_points = RD(ra_points);
	st.ra_games = RD(ra_games);
	st.games_total = RD(games_total);
	mb->latest[15] = 0;
	st.latest = mb->latest;
	st.update = RD(update);
}

// Once a frame: the menu alive for the Link, the Link alive for the menu, its commands. Every half second: true
// when what the screens show of the Link changed.
static int tick(void)
{
	WR(frames, RD(frames) + 1);
	u32 b = RD(beat);
	if (b != last_beat) last_beat = b, quiet = 0;
	else if (quiet < 1000) quiet++;
	alive = quiet < 1500;  // SATURNET: 25 s (it was 10): busy with the card is not gone. The Link looks every quarter second, and beats while it works on a request: 10 s, gone
	// The language of the texts: the SAROO's, once the Link has sent that language's (it is told which here). Until
	// then the one before stays on the screen, so a change in Settings is one redraw, not English in between.
	WR(lang, lang_id);
	if (screen == UI_GAMES) estrellas();
	static int textos_de = -1;
	if (textos_de < 0) textos_de = saved_lang;
	if (textos_de != lang_id) textos_de = lang_id, pon_textos();
	u32 tr = textos_sd ? (u32)lang_id : *(volatile u32 *)(mb->tr + 4);
	if (tr != last_tr) last_tr = tr, texts = 1;
	if (ui_lang != lang_id && (lang_id == 1 || lang_id == 2 || tr == (u32)lang_id || !alive || ++lang_wait > 90))
		ui_lang = lang_id, lang_wait = 0, texts = 1;
	u32 seq = RD(cmd_seq);
	if (seq != RD(cmd_done)) {
		u32 cmd = RD(cmd), arg = RD(cmd_arg);
		WR(cmd_done, seq);
		if (cmd == CMD_LAUNCH && arg < MAIL_GAMES) launch(arg);
	}
	if (hecho) {
		copy(ack, hecho, sizeof ack);
		hecho = 0, st.status = ack;
		return 2;
	}
	if (pending && RD(ack_seq) == pending) {
		pending = 0;
		if (RD(req) == REQ_ABOUT && RD(about_state) == ABOUT_FOUND) {  // SATURNET: once, and then it is the card's
			mb->about_title[63] = mb->about_text[MAIL_ABOUT - 1] = 0;
			sd_mia(1);
			sobre_guarda(de_juego, lang_id, mb->about_title, mb->about_text);
			sd_mia(0);
		}
		mb->ack_text[sizeof mb->ack_text - 1] = 0;
		copy(ack, mb->ack_text, sizeof ack);
		st.status = ack[0] ? ack : 0;
		return 2;
	}
	if (pending && ++pending_for > 60 * 30) {
		pending = 0;
		st.status = (char *)T("The Link did not answer.", "O Link não respondeu.");
		return 2;
	}
	if (++every < 30) return 0;
	every = 0;
	fill_link();
	if (!theme_known && RD(card_known)) {  // the theme chosen before this power on
		theme_known = 1;
		saved_theme = RD(card[SET_THEME]) < UI_THEMES ? RD(card[SET_THEME]) : 0;
		if (saved_theme != theme) set_theme(saved_theme);
	}
	u32 sum = alive + bars(st.rssi) * 7, *p = (u32 *)&mb->flags;
	for (int i = 0; i < 0x94 / 4; i++)
		if (i != 1) sum = sum * 31 + p[i];  // all but the signal (it moves all the time; its bars count)
	for (u32 *q = (u32 *)&mb->drive; q < (u32 *)(&mb->drive + 1); q++) sum = sum * 31 + *q;
	for (u32 *q = (u32 *)&mb->discord; q < (u32 *)(&mb->discord + 1); q++) sum = sum * 31 + *q;
	for (int i = 0; i <= SETS; i++) sum = sum * 31 + (&mb->card_known)[i];
	if (screen == UI_GAMES)
		for (int i = 0; i < st.n; i++) sum = sum * 31 + mb->games[page * PAGE_ITEMS + first + i] + fav(page * PAGE_ITEMS + first + i) * 7;
	if (sum == last_sum) return 0;
	last_sum = sum;
	return 1;
}

// SATURNET: REQ_GAME's answer, without waiting for anybody: the card is the Saturn's. Only the time played is the
// adapter's (it alone knows when a game is left): -1 until it says.
static void ficha(int index)
{
	int on;
	folder_of(index, de_juego, sizeof de_juego);
	memset((void *)&mb->game, 0, sizeof mb->game);
	sd_mia(2);
	WR(game.fav, ficha_fav(de_juego));
	WR(game.cheats, trucos_de(de_juego, &on)), WR(game.on, on);
	sd_mia(0);
	WR(game.secs, -1);
	WR(game.index, index);
	WR(game.known, 1);
}

// The options' part, which opens the disc's file: its number, the RAM cartridge (3: not known) and the cover.
static char serie[20];
static int bups;  // how many .BUP files of it the card has
static void ficha_disco(int index)
{
	sd_mia(2);
	int si = serie_de(de_juego, serie), e = si ? cfg_exmem(serie) : -1;
	if (!si) serie[0] = 0;  // not another game's
	bups = bups_de(serie);
	WR(game.cover, caratula(index, serie));
	sd_mia(0);
	WR(game.exmem, e < 0 ? 4 : e);  // 4: not known
	copy(mb->game.gid, serie, sizeof mb->game.gid);
}

static void ask(int req, const char *a, const char *b, const char *say)
{
	if (req == REQ_GAME) {
		int index = 0;
		for (const char *p = a; *p; p++) index = index * 10 + *p - '0';
		ficha(index);
		if (!alive) hecho = "";
	}
	if (req == REQ_ABOUT) {
		int index = 0;
		for (const char *p = a; *p; p++) index = index * 10 + *p - '0';
		folder_of(index, de_juego, sizeof de_juego);
		sd_mia(2);
		copy(de_verdad, nombre_de(de_juego), sizeof de_verdad);
		int esta = sobre_lee(de_juego, lang_id, mb->about_title, mb->about_text);  // asked before: it is on the card
		sd_mia(0);
		if (esta || !alive) {
			WR(about_state, esta ? ABOUT_FOUND : ABOUT_OFFLINE), WR(about_index, index), hecho = "";
			return;
		}
	}
	if (!alive && req == REQ_GAME) return;
	if (!alive) {
		st.status = (char *)T("The Link is not answering.", "O Link não está respondendo.");
		return;
	}
	copy(mb->req_text[0], a ? a : "", 64);
	copy(mb->req_text[1], b ? b : "", 64);
	if (req == REQ_GAME || req == REQ_ABOUT) copy((char *)mb->pad0 + 16, req == REQ_ABOUT ? de_verdad : de_juego, 64);  // 0xB0: which, by name: the adapter does not see the list
	WR(req, req);
	WR(req_arg, lang_id);
	pending = RD(req_seq) + 1;
	if (!pending) pending = 1;
	pending_for = 0;
	WR(req_seq, pending);  // last: the Link reads the rest when this moves
	copy(status, say, sizeof status);
	st.status = status;
}

// ---------------------------------------------------------------- the SAROO's menus, drawn

static int mark(int index, int *achievements)
{
	int v = index < MAIL_GAMES && alive ? mb->games[index] : 0;
	if (achievements) *achievements = v >= 2 ? v - 2 : 0;
	return v >= 2 ? 2 : v;  // 2 trophy, 1 disc: not on RetroAchievements
}

static void hint(int i, int button, const char *key, const char *en, const char *pt)
{
	st.hints[i].button = button;
	st.hints[i].key = key;
	st.hints[i].text = T(en, pt);
}

static void fill_menu(MENU_DESC *m)
{
	int games = screen == UI_GAMES;
	// "Select game(1/4)": the page goes to the right
	copy(title, m->title, sizeof title);
	st.title = title;
	st.right = 0;
	for (int i = len(title) - 1; i > 0; i--)
		if (title[i] == '(' && title[len(title) - 1] == ')') {
			title[len(title) - 1] = 0, title[i] = 0;  // SATURNET: in this order: as one expression gcc cut a letter and left the bracket
			st.right = title + i + 1;
			break;
		}
	st.note = m == &main_menu ? m->version : 0;
	st.icon = games ? S_DISC : m == &main_menu ? S_CART : S_SYSTEM;
	if (m->current < first) first = m->current;
	if (m->current >= first + UI_ROWS) first = m->current - UI_ROWS + 1;
	st.n = m->num - first < UI_ROWS ? m->num - first : UI_ROWS;
	st.cur = m->current - first;
	for (int i = 0; i < st.n; i++) {
		const char *item = m->items[first + i];
		if (m == &sel_menu) {  // "12: Name": the number goes
			const char *p = item;
			while (*p == ' ' || (*p >= '0' && *p <= '9')) p++;
			if (p[0] == ':' && p[1] == ' ') item = p + 2;
		}
		if (games) {  // SATURNET: the short name in the list, and the whole of the folder's under it
			static char corto[UI_ROWS][48];
			char carpeta[64];
			folder_of(page * PAGE_ITEMS + first + i, carpeta, sizeof carpeta);
			const char *que = nombre_ya(carpeta);
			if (!que) que = carpeta;
			int k = 0;
			while (que[k] && k < 47 && !(k && que[k] == ' ' && que[k + 1] == '(')) corto[i][k] = que[k] == '_' ? ' ' : que[k], k++;
			corto[i][k] = 0;
			item = corto[i];
		}
		st.items[i] = item;
		st.marks[i] = games ? mark(page * PAGE_ITEMS + first + i, 0) : 0;
		st.stars[i] = games && fav(page * PAGE_ITEMS + first + i);
	}
	st.achievements = 0;
	st.serial = 0;
	if (games && st.n) {  // SATURNET: which copy it is, under the list
		static char cual[64], linea[200];
		char antes[64];
		copy(antes, cual, sizeof antes);
		folder_of(page * PAGE_ITEMS + m->current, cual, sizeof cual);
		if (strcmp(antes, cual)) ui_banda = espera = 0;
		const char *nota = nota_de(cual);
		if (!nota[0] && estado_de(cual) == 2) nota = T("patched", "modificado");
		folder_of(page * PAGE_ITEMS + m->current, linea, 120);
		int k = len(linea);
		if (nota[0]) copy(linea + k, " - ", 4), copy(linea + k + 3, nota, sizeof linea - k - 3);
		else linea[k] = 0;
		st.serial = linea;
	}
	if (games && st.n) mark(page * PAGE_ITEMS + m->current, &st.achievements);
	for (int i = 0; i < 4; i++) st.hints[i].button = 0;
	if (m == &main_menu) {
		hint(0, H_A, 0, "Enter", "Entrar");
		hint(1, H_KEY, "START", "Settings", "Ajustes");
	} else if (games) {
		hint(0, H_A, 0, "Open", "Abrir");  // its sheet (game_sheet), where A plays
		hint(1, H_C, 0, "Back", "Voltar");
		hint(2, H_KEY, "L R", "Page", "Página");
		hint(3, H_KEY, "X", "Options", "Opções");  // START still opens the Link
	} else {
		hint(0, H_A, 0, "Open", "Abrir");
		hint(1, H_C, 0, "Back", "Voltar");
		hint(2, H_KEY, "START", "Settings", "Ajustes");
	}
}

// main_menu's texts in the language now in use (menu_init made them in the one before).
static void retranslate(void)
{
	if (built_lang == lang_id) return;
	built_lang = lang_id;
	copy(main_menu.title, TT((char *)"SAROO Boot Menu"), sizeof main_menu.title);
	for (int i = 0; i < menu_str_nr; i++) copy(main_menu.items[i], TT(menu_str[i]), sizeof main_menu.items[i]);
	if (main_menu.num > menu_str_nr) copy(main_menu.items[update_index], TT(update_str), sizeof main_menu.items[0]);
}

// A language chosen in Settings goes to the card, for the next power on.
static int save_lang(void)
{
	if (lang_id == saved_lang || hecho || ui_lang != lang_id) return 0;  // its texts first: the answer is in them
	saved_lang = lang_id;
	guarda_ajuste("lang_id", lang_id);
	return 1;
}

// So does a theme, once the pad rests on one.
static int save_theme(void)
{
	static const char *const keys[] = SET_KEYS;
	if (theme == saved_theme || !theme_known || hecho) return 0;
	saved_theme = theme;
	guarda_ajuste(keys[SET_THEME], theme);
	return 1;
}

// A setting of the card's that the Link has just changed counts at once: the SAROO reads the card's music and
// picture only when told to. True: the backdrop changed, the whole screen is to be drawn again.
static int apply(void)
{
	int set = applying;
	applying = -1;
	if ((set != SET_MUSIC && set != SET_BACKGROUND) || (int)RD(card[set]) != apply_to) return 0;  // the others count at the next power on
	if (set == SET_MUSIC && apply_to == 1) {
		sonando = 1, toca(0);
	} else if (set == SET_MUSIC) {
		sonando = 0, calla();
	} else if (apply_to == 1) {
		picture_off = 0;
		vive = 1, SS_ARG = 0xc000, SS_CMD = SSCMD_SELECT;  // as when the list of games closes: the picture decoded again
	} else {
		picture_off = 1, ui_sky_clear = 0;
		return 1;
	}
	return 0;
}

// SATURNET: how dark the TV is, 256 (black) to 0 (as it is): a colour offset over every layer
static void sombra(int n)
{
	COAR = COAG = COAB = -n & 0x1ff;
	CLOFSL = 0;
	CLOFEN = n ? 0x007f : 0;
}

void draw_menu_frame(MENU_DESC *m)
{
	int primera = !inited;
	if (primera) {  // the first one is drawn in the dark, with the card's picture already behind, and comes in little by little
		sombra(256), link_init();
		if (RD(card[SET_BACKGROUND]) == 1) {
			for (int n = 90; n && !*(volatile u8 *)0x22400000; n--) refrescos(1);
			refrescos(1), gif_timer();
		}
	}
	if (m == &main_menu) retranslate();
	else built_lang = -1;  // main_menu is made again (menu_init) or retranslated when it comes back
	shown = m;
	screen = m == &sel_menu && sel_mode == 0 ? UI_GAMES : UI_LIST;
	if (screen != UI_GAMES) cover_below(), st.cover = 0;
	first = 0;
	st.status = 0;
	fill_link();
	fill_menu(m);
	ui_draw(screen, &st);
	if (screen == UI_GAMES && tapa_hay && st.cover) tapa_ve();
	if (primera) for (int n = 240; n >= 0; n -= 12) refrescos(1), sombra(n);
}

void menu_update(MENU_DESC *m, int new)
{
	if (new >= 0) m->current = new;
	if (m != shown || screen > UI_GAMES) {
		draw_menu_frame(m);
		return;
	}
	fill_menu(m);
	ui_draw_rows(screen, &st);
	if (st.status) {
		st.status = 0;
		ui_draw_footer(&st);
	}
}

void menu_status(MENU_DESC *m, char *s)
{
	if (s && s == m->version) return;  // drawn as the note
	if (!s && !st.status) return;
	if (s) copy(status, s, sizeof status);
	st.status = s ? status : 0;
	ui_draw_footer(&st);
}

// SATURNET: nobody at the pad for a while and a picture on the card: the menu goes, and the picture is seen whole
// and in full light until any button. The button only brings the menu back. gif_timer leaves the layers alone meanwhile.
#define REPOSO 20  // seconds
int reposo_on;
static int quieto;

// SATURNET: the SAROO has one place for the moving picture and for the covers, and going into the list of games stops
// the picture. Here it stops only for a game that may have a cover; if none came, it starts again.
static int fondo(void) { return (int)RD(card[SET_BACKGROUND]) == 1 && !picture_off; }
static int gif_para(void)
{
	if (en_lista < 0 || !vive || !fondo()) return 0;
	SS_ARG = 0x8000 | en_lista, SS_CMD = SSCMD_SELECT;
	refrescos(6);  // it never says it is done with this one
	return 1;
}
static void gif_sigue(void)
{
	SS_ARG = 0xc000, SS_CMD = SSCMD_SELECT;
	refrescos(4);
}
int link_select(int arg)  // main.c's order to the SAROO as a game is pointed at: what to send, or -1 nothing
{
	int index = arg & 0x3fff;
	char juego[64];
	parada = 0;
	en_lista = arg & 0x4000 ? -1 : index;
	if (arg & 0x4000) {  // out of the list
		tapa_fuera();
		if (vive && fondo()) return -1;
		vive = 1;
		return 0xc000;
	}
	folder_of(index, juego, sizeof juego);
	sd_mia(2);
	int de = propia_de(index, juego), puede = de == -1 && caratula_mia(juego) == CARA_NADA ? 0 : caratula_puede(index, juego);
	caratula_fija(index, juego);
	unsigned donde;
	int w, h, mia = puede && fondo() && caratula_donde(index, juego, &donde, &w, &h);
	sd_mia(0);
	if (de >= 0) mia = 1, donde = PROPIA(index, de), w = h = 128;
	if (!mia) {
		if (tapa_quiere) tapa_fuera(), tapa_st(0);
		if (de == -2) tapa_falta = 8;  // is there one in its folder?
	}
	else {  // the picture goes on
		tapa_falta = 0, tapa_quiere = donde, tapa_w = w, tapa_h = h;
		if (tapa_hay == donde) tapa_ve(), tapa_st(1);
		else tapa_falta = tengo(donde) >= 0 ? 2 : 8;  // not every cover passed by, if it has to be read
		if (!fondo()) return -1;
		if (vive) return -1;
		vive = 1;
		return 0xc000;
	}
	if (!fondo()) { vive = 0; return arg; }
	if (!puede) {
		if (vive) return -1;
		vive = 1;
		return 0xc000;
	}
	if (vive) index |= 0x8000;
	vive = 0;
	return index;
}
static void sigue(void)  // the picture again, wherever it was left
{
	int c = SS_CMD;  // the SAROO clears the others when it is done, but never this one
	if (vive || !fondo() || (c && c != SSCMD_SELECT)) return;
	vive = 1;
	SS_ARG = 0xc000, SS_CMD = SSCMD_SELECT;
}
static void apunta(int index)
{
	int a = link_select(index);
	if (a >= 0) SS_ARG = a, SS_CMD = SSCMD_SELECT;
}

static int reposa(void)  // called every frame with nothing pressed: is it time?
{
	if ((int)RD(card[SET_REST]) == 2) return quieto = 0;
	return ++quieto >= REPOSO * (TVSTAT & 1 ? 50 : 60);
}
static void descansa(void)
{
	reposo_on = 1;
	sigue();  // from the list, over a cover
	cover_below();  // and out of its window
	CCCTL = 0x0000;
	BGON = llega ? 0x0002 : 0x0000;  // the cover is not left there while the SAROO reads the picture
	while (!conio_getc()) {
		if (vblank()) tick();
		gif_timer();
		if (llega) BGON = 0x0002;
	}
	reposo_on = 0;
	quieto = 0;
	PRINA = 0x0707;
	CCCTL = 0x0002;
}
static void reposo(MENU_DESC *m)
{
	descansa();
	if (screen == UI_GAMES) apunta(page * PAGE_ITEMS + m->current);  // its cover back, if it has one
	draw_menu_frame(m);
	PRINA = 0x0707;
	BGON = layers;
}

// SATURNET: once each time the console is turned on, with nothing pressed: is there a new picture in any game's folder? All of
// them are made small now, one after another. A button stops it, and it goes on from there when nothing is pressed again.
#define MUCHOS 60
static void nuevas(void)  // first the main one of every game; then, of the games that have one of their own, all the others
{
	static char dice[48];
	static u32 lleva;  // how long the looking took, for the adapter's log
	int total = LE32((u8 *)IMGINFO_ADDR), w, h;
	char juego[64], ruta[204];
	unsigned suma;
	if (total > MUCHOS) return;  // nine names in each of 181 folders took minutes, with the menu stuck: each as it is pointed at
	if (nuevas_van >= total * 2) return;
	u32 desde = get_timer();
	sd_mia(2);
	for (; nuevas_van < total * 2; nuevas_van++, nuevas_k = 0) {
		int i = nuevas_van % total, resto = nuevas_van >= total;
		if (resto ? SABE[i] < 2 : SABE[i]) continue;
		folder_of(i, juego, sizeof juego);
		if (!resto) nombre_de(juego);
		int mia = resto ? 0 : caratula_mia(juego), lista = 0;
		if (mia) SABE[i] = mia < CARA_BIN ? 2 : 0;
		else for (; propia_nombre(nuevas_k) && (resto || nuevas_k < 3); nuevas_k++) {
			if (!cede()) goto fin;
			if (!propia_hay(juego, nuevas_k, ruta, &suma)) continue;
			int bien = propia_lista(ruta, suma, TAPA_BUF, &w, &h);
			if (!bien) {
				snprintf(dice, sizeof dice, "%s %d", T("Updating the pictures...", "Atualizando as imagens..."), nuevas_hay + 1);
				st.status = dice, ui_draw_footer(&st);
				bien = propia(juego, nuevas_k, &w, &h, 0);
				if (bien == IMG_PARADA) goto fin;
				if (bien > 0) nuevas_hay++;
			}
			if (!resto && bien > 0) { SABE[i] = nuevas_k + 2, lista = 1; break; }
		}
		if (!SABE[i] && !mia) SABE[i] = 1;
		if (resto || !caben()) continue;
		int k = propia_de(i, juego);  // and the one the list shows, read and kept
		if (k >= 0) {
			if (tengo(PROPIA(i, k)) < 0 && (lista || propia(juego, k, &w, &h, 0) > 0)) ten(PROPIA(i, k), w, h);
		} else if (fondo() && mia != CARA_NADA && caratula_puede(i, juego) && caratula_donde(i, juego, &suma, &w, &h) && tengo(suma) < 0
			&& read_file("/SAROO/cover.bin", suma, w * h + 1024, TAPA_BUF) == w * h + 1024) ten(suma, w, h);
	}
fin:
	sd_mia(0);
	lleva += get_timer() - desde;
	if (nuevas_van >= total * 2) *(volatile u32 *)&mb->pad0[0] = 0xF0000 | (lleva / MS2TICK(100) & 0xffff);
	if (st.status == dice) st.status = 0, ui_draw_footer(&st);
}

// Called by menu_run whenever no key is down.
void menu_timer(MENU_DESC *m)
{
	if (!vblank()) return;
	if ((screen == UI_GAMES || m == &main_menu) && m == shown) {  // from the first screen on, as the console is turned on
		static int para = 0, donde = -1;
		if (screen == UI_GAMES) tapa_tic();
		int aqui = page * PAGE_ITEMS + m->current;
		if (aqui != donde || tapa_falta) donde = aqui, para = 0;
		else if (para < 40 && ++para == 40 && nuevas_van < 2 * (int)LE32((u8 *)IMGINFO_ADDR)) {
			if (m == &main_menu) estrellas();  // it goes over the whole list: once is enough
			nuevas(), para = nuevas_van < 2 * (int)LE32((u8 *)IMGINFO_ADDR) ? 0 : 40;
		}
	}
	if (screen == UI_GAMES && m == shown && st.cover && !vive && fondo()) {  // the SAROO has found a cover the card's list does not say: now ours, and the picture goes on
		char juego[64];
		unsigned donde;
		int w, h, i = page * PAGE_ITEMS + m->current;
		folder_of(i, juego, sizeof juego);
		if (caratula_donde(i, juego, &donde, &w, &h)) apunta(i);
	}
	if (screen == UI_GAMES && m == shown && !vive && !st.cover && ++parada > 45) sigue();
	if ((!ui_sky_clear || layers != 0x0003 || m != shown) && !(screen == UI_GAMES && m == shown && fondo())) quieto = 0;
	else if (reposa()) { reposo(m); return; }
	int changed = tick();
	if (changed == 2 && applying >= 0) apply(), draw_menu_frame(m);  // asked in Settings, answered after it closed
	if (texts) texts = 0, draw_menu_frame(m);
	if (changed == 2 || save_lang() || save_theme()) ui_draw_footer(&st);
	if (changed == 1 && m == shown) {
		ui_draw_header(&st);
		if (screen == UI_GAMES) fill_menu(m), ui_draw_rows(screen, &st);
	}
	if (screen == UI_GAMES && m == shown) {  // SATURNET: what does not fit goes by, with a stop at each end
		int w = ui_banda_w(&st), punta = !ui_banda || ui_banda >= w;
		if (w && ++espera >= (punta ? 90 : 2)) espera = 0, ui_banda = ui_banda >= w ? 0 : ui_banda + 1, ui_draw_banda(&st), muestra();
	}
}

// ---------------------------------------------------------------- the Link's screens

static const int down_to[UI_KEY_COLS] = {0, 0, 0, 1, 1, 1, 2, 2, 3, 3}, up_to[4] = {1, 4, 7, 9};

// Text typed on the TV. True: OK, out holds it. False: C, nothing changed.
static int keyboard(const char *label, char *out, int max, int secret)
{
	char text[64], seen[64];
	int n = 0;
	copy(text, out, sizeof text);
	n = len(text);
	if (max > (int)sizeof text) max = sizeof text;
	st.field_label = label;
	st.field = seen;
	st.key_row = 1, st.key_col = 0, st.shift = 0;
	for (int i = 0; i < 4; i++) st.hints[i].button = 0;
	hint(0, H_A, 0, "Type", "Digitar");
	hint(1, H_B, 0, "Delete", "Apagar");
	hint(2, H_C, 0, "Back", "Voltar");
	hint(3, H_KEY, "START", "OK", "OK");
	st.status = 0;
	for (int draw = 2;;) {
		if (draw) {
			for (int i = 0; i < n; i++) seen[i] = secret ? '*' : text[i];
			seen[n] = 0;
			if (draw == 2) screen = UI_KEYBOARD, ui_draw(UI_KEYBOARD, &st);
			else ui_draw_rows(UI_KEYBOARD, &st);
			draw = 0;
		}
		u32 c = conio_getc();
		if (!c) {
			if (vblank()) tick();
			continue;
		}
		int r = st.key_row, k = st.key_col;
		if (BUTTON_DOWN(c, PAD_UP)) {
			if (r == 4) k = up_to[k];
			r = r ? r - 1 : 4;
			if (r == 4) k = down_to[k];
		} else if (BUTTON_DOWN(c, PAD_DOWN)) {
			if (r == 4) k = up_to[k];
			r = r == 4 ? 0 : r + 1;
			if (r == 4) k = down_to[k];
		} else if (BUTTON_DOWN(c, PAD_LEFT)) {
			k = k ? k - 1 : (r == 4 ? 3 : UI_KEY_COLS - 1);
		} else if (BUTTON_DOWN(c, PAD_RIGHT)) {
			k = k < (r == 4 ? 3 : UI_KEY_COLS - 1) ? k + 1 : 0;
		} else if (BUTTON_DOWN(c, PAD_B)) {
			if (n) n--;
		} else if (BUTTON_DOWN(c, PAD_C)) {
			return 0;
		} else if (BUTTON_DOWN(c, PAD_START) || (BUTTON_DOWN(c, PAD_A) && r == 4 && k == 3)) {
			text[n] = 0;
			copy(out, text, max);
			return 1;
		} else if (BUTTON_DOWN(c, PAD_A)) {
			if (r < 4 && n < max - 1) text[n++] = ui_keys[st.shift][r][k];
			else if (r == 4 && k == 0) st.shift ^= 1;
			else if (r == 4 && k == 1 && n < max - 1) text[n++] = ' ';
			else if (r == 4 && k == 2 && n) n--;
		} else continue;
		st.key_row = r, st.key_col = k;
		draw = 1;
	}
}

enum { TAB_LINK, TAB_WIFI, TAB_RA, TAB_SAVES, TAB_DRIVE, TAB_DISCORD, TAB_SETTINGS, TABS };  // screens.c's tabs(), in its order
static const int tab_screen[TABS] = {UI_LINK, UI_WIFI, UI_RA, UI_SAVES, UI_DRIVE, UI_DISCORD, UI_SETTINGS};
static const int tab_mail[TABS] = {SCREEN_MENU, SCREEN_WIFI, SCREEN_RA, SCREEN_SAVES, SCREEN_MENU, SCREEN_MENU, SCREEN_MENU};

// The cursor of a list n long, rows of it on the screen from top: one step (dir), round at the ends.
static void step(int *cur, int *top, int n, int rows, int dir)
{
	if (!n) return;
	*cur = (*cur + n + dir) % n;
	if (*cur < *top) *top = *cur;
	if (*cur >= *top + rows) *top = *cur - rows + 1;
}

// SATURNET: the card's saves, by the Saturn itself (partidas.c); SAROO Link's are its ESP32's work.
static int par_n, par_cur, par_top;  // par_n < 0: to be read
#define PAR_FILAS 7

LEJOS static void fill_partidas(void)
{
	static char dia[PAR_FILAS][12];
	int n = par_n < 0 ? 0 : par_n;
	if (par_n >= 0 && par_cur >= n) par_cur = n ? n - 1 : 0;  // while it reads, the cursor waits where it is
	if (par_cur < par_top) par_top = par_cur;
	if (par_cur >= par_top + PAR_FILAS) par_top = par_cur - PAR_FILAS + 1;
	st.nsaves = n - par_top > PAR_FILAS ? PAR_FILAS : n - par_top;
	st.save_at = n ? par_cur + 1 : 0, st.save_n = n, st.saves_reading = par_n < 0;
	for (int i = 0; i < st.nsaves; i++) {
		struct partida *p = &partidas[par_top + i];
		par_dia(p->fecha, dia[i]);
		st.saves[i].name = p->nombre, st.saves[i].when = dia[i], st.saves[i].kb = (p->largo + 1023) / 1024;
	}
	st.cur = par_cur - par_top;
	st.save_note = n ? partidas[par_cur].nota : 0, st.save_game = 0;
	if (n && partidas[par_cur].hueco) {  // the game's name by its number, looked up once
		static char de[17], es[72];
		if (strcmp(de, partidas[par_cur].juego)) {
			copy(de, partidas[par_cur].juego, sizeof de);
			sd_mia(2);
			if (!nombre_por_id(de, es)) copy(es, de, sizeof es);
			sd_mia(0);
		}
		st.save_game = es;
	}
}

LEJOS static void par_haz(int que)  // A copies, X deletes, Y brings back
{
	static char donde[48];
	struct partida *p = &partidas[par_cur];
	int copia = 0, ok = 0;
	if (que != PAD_Y && par_n <= 0) return;
	sd_mia(1);
	if (que == PAD_Y) ok = par_deshaz();
	else if ((copia = par_copia(p, donde)) && que == PAD_X) ok = par_borra(p);
	sd_mia(0);
	if (que == PAD_Y) st.status = (char *)(ok ? T("The save is back.", "O save voltou.") : T("Nothing to bring back.", "Nada pra trazer de volta."));
	else if (!copia) st.status = (char *)T("Could not copy it: nothing was touched.", "Não deu pra copiar: nada foi mexido.");
	else if (que == PAD_X && !ok) st.status = (char *)T("Copied, but not deleted.", "Copiado, mas não apagado.");
	else if (que == PAD_X) st.status = (char *)T("Deleted, a copy is kept. Y: undo.", "Apagado, com cópia. Y: desfazer.");
	else snprintf(status, sizeof status, T("Copied: %s", "Copiado: %s"), donde + 7), st.status = status;
	if (ok) par_n = -1;
}

static void fill_tab(int tab)
{
	st.qr_n = 0;
	st.drive_state = alive ? (int)RD(drive.state) : DRIVE_OFF;
	int drive_on = st.drive_state == DRIVE_ON, drive_off = st.drive_state == DRIVE_OFF || st.drive_state == DRIVE_ERROR;
	st.discord_state = alive ? (int)RD(discord.state) : DISCORD_OFF;
	int discord_on = st.discord_state == DISCORD_ON, discord_off = st.discord_state == DISCORD_OFF || st.discord_state == DISCORD_ERROR;
	// Signed out of RetroAchievements, the Drive or Discord: the Link's page, where a phone does it. Then the profile,
	// Google's page, Discord's with the code in it.
	struct mail_qr *q = tab == TAB_LINK || (tab == TAB_RA && !st.ra_user) || (tab == TAB_DRIVE && drive_off) || (tab == TAB_DISCORD && discord_off) ? &mb->web
	                  : tab == TAB_RA ? &mb->profile : tab == TAB_DRIVE && (st.drive_state == DRIVE_CODE || drive_on) ? &mb->drive_qr
	                  : tab == TAB_DISCORD && st.discord_state == DISCORD_CODE ? &mb->discord_qr : 0;
	u32 qn = alive && q ? *(volatile u32 *)&q->n : 0;
	if (qn && qn * qn <= MAIL_QR) st.qr = q->m, st.qr_n = qn;
	st.nnets = alive ? RD(nnets) : 0;
	if (st.nnets > MAIL_NETS) st.nnets = MAIL_NETS;
	for (int i = 0; i < st.nnets; i++) {
		mb->nets[i].ssid[32] = 0;
		st.nets[i].ssid = mb->nets[i].ssid;
		st.nets[i].level = mb->nets[i].level > 4 ? 4 : mb->nets[i].level;
		st.nets[i].lock = mb->nets[i].lock;
	}
	if (tab == TAB_SAVES) fill_partidas();
	struct mail_drive *d = &mb->drive;
	d->code[15] = d->account[47] = d->last[19] = d->busy[11] = d->error[47] = 0;
	st.drive_copies = RD(drive.copies), st.drive_saves = RD(drive.saves);
	st.drive_code = d->code, st.drive_account = d->account, st.drive_last = d->last, st.drive_busy = d->busy, st.drive_error = d->error;
	struct mail_discord *dc = &mb->discord;
	dc->code[15] = dc->account[47] = dc->error[63] = 0;
	st.discord_code = dc->code, st.discord_account = dc->account, st.discord_error = dc->error;
	st.card_known = RD(card_known);
	for (int i = 0; i < SETS; i++) st.card[i] = RD(card[i]);
	int n = tab == TAB_WIFI ? st.nnets : tab == TAB_SAVES ? st.nsaves : tab == TAB_SETTINGS ? SETS + 1 : 0;
	if (st.cur >= n) st.cur = n ? n - 1 : 0;
	if (st.top > st.cur) st.top = st.cur;
	for (int i = 0; i < 4; i++) st.hints[i].button = 0;
	if (tab == TAB_LINK && UI_UPDATES) hint(0, H_A, 0, "Update", "Atualizar"), hint(3, H_KEY, "X", "Auto", "Auto");
	if (tab == TAB_WIFI) hint(0, H_A, 0, "Connect", "Conectar");
	if (tab == TAB_RA && st.ra_user) hint(0, H_A, 0, "Sign out", "Sair");
	else if (tab == TAB_RA) hint(0, H_A, 0, "Sign in", "Entrar");
	if (tab == TAB_SAVES) hint(0, H_A, 0, "Copy", "Copiar");
	if (tab == TAB_SAVES && st.nsaves) hint(3, H_KEY, "X", "Delete", "Apagar");
	if (tab == TAB_SETTINGS) hint(0, H_A, 0, "Change", "Trocar");
	if (tab == TAB_DRIVE && drive_on) hint(0, H_A, 0, "Sync now", "Sincronizar");
	if (tab == TAB_DRIVE && drive_off) hint(0, H_A, 0, "Connect", "Conectar");
	if (tab == TAB_DISCORD && discord_off) hint(0, H_A, 0, "Connect", "Conectar");
	int first = (tab == TAB_LINK && !UI_UPDATES) || (tab == TAB_DRIVE && !drive_on && !drive_off) || (tab == TAB_DISCORD && !discord_off) ? 0 : 1;
	hint(first, H_C, 0, "Back", "Voltar");
	hint(first + 1, H_KEY, "L R", "Tab", "Aba");
	if ((tab == TAB_DRIVE && drive_on) || (tab == TAB_DISCORD && discord_on)) hint(first + 2, H_KEY, "X", "Unlink", "Sair");
}

static void enter_tab(int tab)
{
	WR(screen, tab_mail[tab]);
	st.cur = st.top = 0;
	if (tab == TAB_WIFI) ask(REQ_WIFI_SCAN, 0, 0, T("Looking for networks...", "Procurando redes..."));
	if (tab == TAB_SAVES) par_n = -1, par_cur = par_top = 0;  // read once it is on the TV
}

LEJOS static void act(int tab)
{
	static char a[64], b[64];
	char label[128];
	if (tab == TAB_WIFI && st.nnets) {
		copy(a, st.nets[st.cur].ssid, sizeof a);
		b[0] = 0;
		snprintf(label, sizeof label, T("Password for %s", "Senha de %s"), a);
		if (st.nets[st.cur].lock && !keyboard(label, b, sizeof b, 1)) return;
		ask(REQ_WIFI_JOIN, a, b, T("Connecting: the Link restarts...", "Conectando: o Link reinicia..."));
	} else if (tab == TAB_RA && st.ra_user) {
		ask(REQ_RA_LOGOUT, 0, 0, T("Signing out...", "Saindo..."));
	} else if (tab == TAB_RA) {
		if (!keyboard(T("RetroAchievements user", "Usuário do RetroAchievements"), a, 33, 0)) return;
		b[0] = 0;
		if (!keyboard(T("RetroAchievements password", "Senha do RetroAchievements"), b, sizeof b, 1)) return;
		ask(REQ_RA_LOGIN, a, b, T("Signing in...", "Entrando..."));
		for (unsigned i = 0; i < sizeof b; i++) b[i] = 0;  // the password stays only in the mailbox, until the Link takes it
	} else if (tab == TAB_SAVES) {
		par_haz(PAD_A);
	} else if (tab == TAB_DRIVE && st.drive_state == DRIVE_ON) {
		ask(REQ_DRIVE, "sync", 0, T("Sending the saves to the Drive...", "Copiando os saves pro Drive..."));
	} else if (tab == TAB_DRIVE && (st.drive_state == DRIVE_OFF || st.drive_state == DRIVE_ERROR)) {
		ask(REQ_DRIVE, "connect", 0, T("Asking Google for a code...", "Pedindo um código ao Google..."));
	} else if (tab == TAB_DISCORD && (st.discord_state == DISCORD_OFF || st.discord_state == DISCORD_ERROR)) {
		ask(REQ_DISCORD, "connect", 0, T("Asking Discord for a code...", "Pedindo um código ao Discord..."));
	} else if (tab == TAB_LINK && (st.update & UPDATE_NEWER)) {
		ask(REQ_UPDATE, "install", 0, T("Asking the Link...", "Perguntando ao Link..."));
	} else if (tab == TAB_LINK && UI_UPDATES) {
		ask(REQ_UPDATE, "check", 0, T("Looking for a new version...", "Procurando versão nova..."));
	}
}

// A row of Settings one step on (dir 1) or back (-1). Row 0, the language, is the SAROO's own and counts at once;
// the others are the card's, written by the Link.
static void change(int row, int dir)
{
	static const char *const keys[] = SET_KEYS;
	if (row < 2) st.status = 0;  // the card's: the answer comes at once, and the text below goes from one to the next
	if (!row) {
		for (int k = dir < 0 ? LANGS - 1 : 1; k; k--) lang_next();  // lang_next goes round
		return;
	}
	if (row == 1) {  // on the TV now; to the card when the pad rests (save_theme)
		set_theme((theme + UI_THEMES + dir) % UI_THEMES);
		theme_known = 1;
		return;
	}
	if (!st.card_known) {
		st.status = (char *)T("saroocfg.txt could not be read.", "Não deu pra ler saroocfg.txt.");
		return;
	}
	if (hecho) return;
	static const int row_set[] = {SET_SORT, SET_MUSIC, SET_BACKGROUND, SET_UPDATE, SET_REST};  // the rows as screens.c draws them
	int set = row_set[row - 2], now = st.card[set], next;
	if (set == SET_SORT) next = (now + 3 + dir) % 3;
	else if (set == SET_UPDATE) next = !now;
	else if (now == 0) {
		st.status = (char *)(set == SET_MUSIC ? T("No music on the card: send one by the page.", "Sem música no cartão: mande pela página.")
		                                      : T("No picture on the card: send it by the page.", "Sem fundo no cartão: mande pela página."));
		return;
	} else next = now == 1 ? 2 : 1;
	applying = set, apply_to = next;
	guarda_ajuste(keys[set], next);
}

static void link_screens(void)
{
	tapa_quita();
	BGON = ui_sky_clear ? 0x0003 : 0x0001;  // a cover's layer off: inside its window it sits over everything
	int tab = TAB_LINK, draw = 2, erase = 0, sure = 0;  // erase: the save (place + 1) X was pressed on once; sure: so was a sign out
	st.status = 0;
	pending = 0;
	enter_tab(tab);
	for (;;) {
		if (draw) {
			fill_link();
			fill_tab(tab);
			if (draw == 2) screen = tab_screen[tab], ui_draw(screen, &st);
			else ui_draw_rows(screen, &st);
			ui_draw_footer(&st);
			draw = 0;
			if (tab == TAB_SAVES && par_n < 0) {
				sd_mia(2);
				par_n = par_lista();
				sd_mia(0);
				if (par_n < 0) par_n = 0, st.status = (char *)T("Could not read the saves.", "Não deu pra ler os saves.");
				draw = 2;
				continue;
			}
		}
		u32 c = conio_getc();
		if (!c) {
			if (!vblank()) continue;
			gif_timer();  // the card's picture, when Settings brings it back
			int changed = tick();
			int whole = changed == 2 && apply();
			if (texts) texts = 0, whole = changed = 1;
			if (changed == 2 && tab == TAB_LINK && RD(ack_result) == 2) sure = 1;  // a newer firmware was found: the next A installs it
			if ((save_lang() || save_theme()) && !changed) changed = 2;  // Settings' language goes to the card here, not only back in the SAROO's menus
			if (changed) draw = whole ? 2 : tab == TAB_WIFI || tab == TAB_SAVES || tab == TAB_SETTINGS ? 1 : 2;
			if (changed == 1 && draw == 1) fill_link(), ui_draw_header(&st);
			// the idle mode, here too; not with an answer on its way or a code to be copied
			if (!fondo() || !ui_sky_clear || pending || (tab == TAB_DISCORD && (st.discord_state == DISCORD_ASKING || st.discord_state == DISCORD_CODE))) quieto = 0;
			else if (reposa()) descansa(), BGON = 0x0003, erase = sure = 0, st.status = 0, draw = 2;
			continue;
		}
		quieto = 0;
		if (BUTTON_DOWN(c, PAD_C)) break;
		if (BUTTON_DOWN(c, PAD_LT) || BUTTON_DOWN(c, PAD_RT)) {
			do tab = (tab + (BUTTON_DOWN(c, PAD_RT) ? 1 : TABS - 1)) % TABS; while (!ui_tabs[tab]);  // SATURNET: only what works
			st.status = 0, sure = 0, pending = 0;  // SATURNET: an answer to the tab left behind is not for this one
			enter_tab(tab);
			draw = 2;
		} else if (tab == TAB_SETTINGS && (BUTTON_DOWN(c, PAD_LEFT) || BUTTON_DOWN(c, PAD_RIGHT) || BUTTON_DOWN(c, PAD_A))) {
			change(st.cur, BUTTON_DOWN(c, PAD_LEFT) ? -1 : 1);
			draw = 1;  // its row; a new language's texts come from the Link a moment later (tick: texts)
		} else if (BUTTON_DOWN(c, PAD_UP) || BUTTON_DOWN(c, PAD_DOWN)) {
			int n = tab == TAB_WIFI ? st.nnets : tab == TAB_SAVES ? st.nsaves : tab == TAB_SETTINGS ? SETS + 1 : 0;
			if (tab == TAB_SAVES && par_n > 0) {  // round at the ends, a window of it on the TV
				par_cur = (par_cur + par_n + (BUTTON_DOWN(c, PAD_DOWN) ? 1 : -1)) % par_n;
				erase = 0, st.status = 0, draw = 1;
				continue;
			}
			if (!n) continue;
			step(&st.cur, &st.top, n, n, BUTTON_DOWN(c, PAD_DOWN) ? 1 : -1);
			erase = 0;
			ui_draw_rows(screen, &st);
		} else if (BUTTON_DOWN(c, PAD_A)) {
			if (tab == TAB_RA && st.ra_user && !sure) sure = 1, st.status = (char *)T("Press A again to sign out.", "Aperte A de novo pra sair da conta.");
			else if (tab == TAB_LINK && (st.update & UPDATE_NEWER) && !sure && !pending)
				sure = 1, snprintf(status, sizeof status, T("%s is out. Press A to install it.", "Saiu a %s. Aperte A pra instalar."), st.latest), st.status = status;
			else act(tab), sure = 0;
			draw = 2;
		} else if (tab == TAB_LINK && UI_UPDATES && BUTTON_DOWN(c, PAD_X) && !pending) {
			ask(REQ_UPDATE, "auto", 0, T("Asking the Link...", "Perguntando ao Link..."));
			draw = 2;
		} else if (tab == TAB_SAVES && BUTTON_DOWN(c, PAD_Y)) {
			par_haz(PAD_Y);
			erase = 0, draw = 1;
		} else if (tab == TAB_SAVES && BUTTON_DOWN(c, PAD_X) && st.nsaves) {
			if (erase != par_cur + 1) {
				erase = par_cur + 1;
				st.status = (char *)T("Press X again to delete this save.", "Aperte X de novo pra apagar este save.");
			} else par_haz(PAD_X), erase = 0;
			draw = 1;
		} else if (tab == TAB_DRIVE && BUTTON_DOWN(c, PAD_X) && st.drive_state == DRIVE_ON && !sure) {
			sure = 1, st.status = (char *)T("Press X again to unlink the Drive.", "Aperte X de novo pra desvincular o Drive.");
			draw = 2;
		} else if (tab == TAB_DRIVE && BUTTON_DOWN(c, PAD_X) && st.drive_state == DRIVE_ON) {
			sure = 0;
			ask(REQ_DRIVE, "disconnect", 0, T("Disconnecting the Drive...", "Desconectando o Drive..."));
			draw = 2;
		} else if (tab == TAB_DISCORD && BUTTON_DOWN(c, PAD_X) && st.discord_state == DISCORD_ON && !sure) {
			sure = 1, st.status = (char *)T("Press X again to unlink Discord.", "Aperte X de novo pra desvincular o Discord.");
			draw = 2;
		} else if (tab == TAB_DISCORD && BUTTON_DOWN(c, PAD_X) && st.discord_state == DISCORD_ON) {
			sure = 0;
			ask(REQ_DISCORD, "disconnect", 0, T("Unlinking Discord...", "Desvinculando o Discord..."));
			draw = 2;
		}
	}
	WR(screen, SCREEN_MENU);
	BGON = layers;
}

// A game's cheats, switched on and off here; X looks lists up. SATURNET: all of it on the card (fichas.c).
// SATURNET: the .BUP files the card has of this game, and one of them into it: A, and A again.
LEJOS static void bups_screen(const char *id)
{
	static char linea[64], copia[48];
	char (*nombre)[48] = (void *)0x22C40000, (*dia)[12] = (void *)0x22C42000;  // free cartridge memory, past meter.c's
	int draw = 2, seguro = 0, n;
	sd_mia(2);
	n = bups_de(id);
	sd_mia(0);
	for (int i = 0; i < n; i++) {
		struct bup *b = bup(i);
		const char *f = b->ruta;
		for (const char *p = f; *p; p++) if (*p == '/') f = p + 1;
		copy(nombre[i], f, sizeof nombre[i]);
		int k = 0;
		while (nombre[i][k]) k++;
		if (k > 4 && nombre[i][k - 4] == '.') nombre[i][k - 4] = 0;
		st.cheats[i].name = nombre[i], st.cheats[i].on = 0;
		par_dia(b->fecha, dia[i]);
	}
	st.cur = st.top = 0, st.status = 0, st.ncheats = n, st.cheats_state = n ? UI_BUPS : UI_NO_BUPS;
	st.bup_when = dia, st.bup_line = linea;
	for (;;) {
		if (draw) {
			if (n) {
				struct bup *b = bup(st.cur);
				snprintf(linea, sizeof linea, "%s  %s  %d KB", b->nombre, b->nota, (b->largo + 1023) / 1024);
			}
			for (int i = 0; i < 4; i++) st.hints[i].button = 0;
			if (n) hint(0, H_A, 0, "Put it in", "Pôr no jogo");
			hint(n ? 1 : 0, H_C, 0, "Back", "Voltar");
			if (draw == 2) screen = UI_CHEATS, ui_draw(screen, &st);
			else ui_draw_rows(screen, &st), ui_draw_footer(&st);
			draw = 0;
		}
		u32 c = conio_getc();
		if (!c) {
			if (vblank() && tick() == 2) draw = 1;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_C)) break;
		if (!n) continue;
		if (BUTTON_DOWN(c, PAD_UP) || BUTTON_DOWN(c, PAD_DOWN)) {
			step(&st.cur, &st.top, n, 8, BUTTON_DOWN(c, PAD_DOWN) ? 1 : -1);
			st.status = 0, seguro = 0, draw = 1;
		} else if (BUTTON_DOWN(c, PAD_A) && !seguro) {
			seguro = 1, draw = 1;
			st.status = (char *)T("Press A again to put it in the game.", "Aperte A de novo pra pôr no jogo.");
		} else if (BUTTON_DOWN(c, PAD_A)) {
			seguro = 0, draw = 1;
			sd_mia(1);
			int e = par_mete(bup(st.cur)->ruta, id, copia);
			sd_mia(0);
			st.status = (char *)(e == METE_BIEN ? copia[0] ? T("In. The one it had is copied on the card.", "Pronto. O que tinha ficou copiado no cartão.") : T("In. Start the game to use it.", "Pronto. Abra o jogo pra usar.")
			          : e == METE_ARCHIVO ? T("That file is not a good .BUP.", "Esse arquivo não é um .BUP bom.")
			          : e == METE_SITIO ? T("No room left in this game's memory.", "Sem espaço na memória deste jogo.")
			          : e == METE_NOMBRE ? T("Another save's name starts the same.", "Outro save começa com o mesmo nome.")
			          : e == METE_COPIA ? T("Could not copy the one it has: not touched.", "Não deu pra copiar o que tem: nada mudou.")
			          : T("Could not write it on the card.", "Não deu pra gravar no cartão."));
		}
	}
	st.status = 0;
}

// SATURNET: all the covers of a game at once (front, back, disc...), to see them and to choose the list's. Each has its own
// 256 colours, so here they go to the VDP1 as plain colour, 15 bits a pixel, scaled to its place.
#define CARAS_VEN 10
LEJOS static void cara_en(volatile u16 *v, int i, int w, int h, int x, int y, int ancho, int alto)
{
	int ww = ancho, hh = h * ancho / w;
	if (hh > alto) hh = alto, ww = w * alto / h;
	x += (ancho - ww) / 2, y += (alto - hh) / 2;
	for (int k = 1; k < 16; k++) v[k] = 0;
	v[2] = 0x00e8, v[4] = (0x1000 + i * 0xC000) / 8, v[5] = w / 8 << 8 | h;
	v[6] = x, v[7] = y, v[10] = x + ww - 1, v[11] = y + hh - 1;
	v[0] = 0x0001;
}
LEJOS static void caras_screen(int index, const char *juego)
{
	static char linea[48];
	static int cw[CARAS_VEN], ch[CARAS_VEN];
	volatile u16 *v = (volatile u16 *)VDP1_RAM;
	static short que[CARAS_VEN];  // each: the folder's own number, or 100 + its place in cover.bin's list, or 200 the SAROO's own
	int n = 0, bin, draw = 2, van = 0, grande = 0, mia = caratula_mia(juego);
	char ruta[204];
	unsigned suma, donde;
	int w, h;
	st.cover_n = 0;
	sd_mia(2);
	for (int k = 0; propia_nombre(k) && n < CARAS_VEN; k++) if (propia_hay(juego, k, ruta, &suma)) {
		que[n++] = k;
		if (mia == k + 1 || (!mia && !st.cover_n && k < 3)) st.cover_n = n;
	}
	int hay = caratulas_de(juego, &bin);
	for (int k = 0; k < hay && n < CARAS_VEN; k++) {
		que[n++] = 100 + k;
		if (bin == k + 1 && (mia == CARA_BIN || !mia) && !st.cover_n) st.cover_n = n;
	}
	if (!hay && n < CARAS_VEN && caratula_donde(index, juego, &donde, &w, &h)) {
		que[n++] = 200;
		if ((mia == CARA_BIN || !mia) && !st.cover_n) st.cover_n = n;
	}
	sd_mia(0);
	tapa_fuera(), refrescos(1);
	for (int i = 0x10; i < 0x10 * (3 + CARAS_VEN); i++) v[i] = 0;
	v[0x0a] = UI_W - 1, v[0x0b] = UI_H - 1, v[0x10] = 0x000a;
	for (int i = 0; i <= CARAS_VEN; i++) v[0x20 + i * 16] = i < n ? 0x4000 : 0x8000;  // 0x4000: skipped, not read yet
	SPCTL = 0x0020, PRISA = 0x0707, PRISB = PRISC = PRISD = 0x0707, CRAOFB = 0;
	VDP1_REG_TVMR = 0, VDP1_REG_FBCR = 0, VDP1_REG_EWDR = 0, VDP1_REG_EWLR = 0, VDP1_REG_EWRR = UI_W / 8 << 9 | (UI_H - 1);
	VDP1_REG_PTMR = 2;
	st.cur = st.cover_n > 0 && st.cover_n <= n ? st.cover_n - 1 : 0, st.top = 0, st.status = 0, st.ncaras = n, st.cheats_state = UI_CARAS, st.cara_line = linea;
	sd_mia(2);
	for (;;) {
		if (draw) {
			if (van < n) snprintf(linea, sizeof linea, "%s %d/%d", T("Getting them ready...", "Preparando..."), van + 1, n);
			else snprintf(linea, sizeof linea, "%d/%d%s%s", st.cur + 1, n, st.cur + 1 == st.cover_n ? "  " : "", st.cur + 1 == st.cover_n ? T("The one in the list.", "A da lista.") : "");
			for (int i = 0; i < 4; i++) st.hints[i].button = 0;
			if (n) hint(0, H_A, 0, st.cur + 1 == st.cover_n ? T("Take off", "Tirar") : T("Choose", "Escolher"), st.cur + 1 == st.cover_n ? T("Take off", "Tirar") : T("Choose", "Escolher"));
			if (n) hint(1, H_KEY, "X", "Big", "Grande");
			hint(n ? 2 : 0, H_C, 0, "Back", "Voltar");
			if (draw == 2) screen = UI_CHEATS, ui_draw(screen, &st), *v = 0x0009;
			else ui_draw_rows(screen, &st), ui_draw_footer(&st);
			draw = 0;
		}
		if (van < n) {  // one more of them read, and seen
			int bien = 0, k = que[van];
			sd_mia(1);
			if (k < 100) {
				bien = propia(juego, k, &w, &h, 0);
				if (bien == IMG_PARADA) goto tecla;  // a button: it first
			} else if (k < 200 ? caratula_i(juego, k - 100, &donde, &w, &h) : caratula_donde(index, juego, &donde, &w, &h))
				bien = read_file("/SAROO/cover.bin", donde, w * h + 1024, TAPA_BUF) == w * h + 1024;
			if (bien > 0) {
				static u16 color[256];
				volatile u16 *d = (volatile u16 *)(VDP1_RAM + 0x1000 + van * 0xC000);
				const u8 *p = TAPA_BUF + 1024;
				for (int i = 0; i < 256; i++) color[i] = 0x8000 | TAPA_BUF[i * 4] >> 3 << 10 | TAPA_BUF[i * 4 + 1] >> 3 << 5 | TAPA_BUF[i * 4 + 2] >> 3;
				for (int i = 0; i < w * h; i++) d[i] = color[p[i]];
				int x, y, a, b;
				ui_cara(n, van, &x, &y, &a, &b);
				cw[van] = w, ch[van] = h;
				cara_en(v + 0x20 + van * 16, van, w, h, x + 4, y + 4, a - 8, b - 8);
			} else cw[van] = 0;
			++van, draw = draw ? draw : 1;
			if (van == n) sd_mia(0);
		}
	tecla:;
		u32 c = conio_getc();
		if (!c) {
			if (vblank() && tick() == 2) draw = 1;
			continue;
		}
		if (grande) {  // X or C: all of them again
			if (!BUTTON_DOWN(c, PAD_X) && !BUTTON_DOWN(c, PAD_C) && !BUTTON_DOWN(c, PAD_A)) continue;
			grande = 0;
			for (int i = 0; i < n; i++) v[0x20 + i * 16] = cw[i] ? 0x0001 : 0x4000;
			int x, y, a, b;
			ui_cara(n, st.cur, &x, &y, &a, &b);
			if (cw[st.cur]) cara_en(v + 0x20 + st.cur * 16, st.cur, cw[st.cur], ch[st.cur], x + 4, y + 4, a - 8, b - 8);
			continue;
		}
		int cols = n <= 4 ? n : (n + 1) / 2, was = st.cur;
		if (BUTTON_DOWN(c, PAD_C)) break;
		if (BUTTON_DOWN(c, PAD_LEFT) && st.cur) st.cur--;
		if (BUTTON_DOWN(c, PAD_RIGHT) && st.cur + 1 < n) st.cur++;
		if (BUTTON_DOWN(c, PAD_UP) && st.cur >= cols) st.cur -= cols;
		if (BUTTON_DOWN(c, PAD_DOWN) && st.cur + cols < n) st.cur += cols;
		if (st.cur != was) st.status = 0, draw = 1;
		if (van < n) continue;
		if (BUTTON_DOWN(c, PAD_X) && cw[st.cur]) {
			grande = 1;
			for (int i = 0; i < n; i++) v[0x20 + i * 16] = 0x4000;
			cara_en(v + 0x20 + st.cur * 16, st.cur, cw[st.cur], ch[st.cur], 40, 8, 240, 224);
		}
		if (BUTTON_DOWN(c, PAD_A)) {
			static char mal[56];
			sd_mia(1);
			int e = st.cur + 1 == st.cover_n ? caratula_pon(index, juego, CARA_NADA, 0) : que[st.cur] < 100 ? caratula_pon(index, juego, que[st.cur] + 1, 0) : caratula_pon(index, juego, CARA_BIN, que[st.cur] - 100);
			sd_mia(0);
			if (!e) st.cover_n = st.cur + 1 == st.cover_n ? 0 : st.cur + 1;
			if (e) *(volatile u32 *)&mb->pad0[0] = 0xE0000 | e << 8 | (sd_fallo & 0xff);
			snprintf(mal, sizeof mal, "%s (%d/%d)", T("Could not write it on the card.", "Não deu pra gravar no cartão."), e, sd_fallo);
			st.status = e ? mal : 0, draw = 1;
		}
	}
	if (van < n) sd_mia(0);
	if (index < 4096) SABE[index] = 0;
	*v = 0x8000, st.status = 0;
	refrescos(2);
	SPCTL = 0;
}

LEJOS static void cheats_screen(const char *juego)
{
	int draw = 2, lee = 1, on;
	st.cur = st.top = 0, st.status = 0, st.cheats_state = CHEATS_LIST;
	for (;;) {
		if (draw) {
			if (lee) {
				sd_mia(1);
				if (st.cheats_state == CHEATS_FOUND) {
					st.ncheats = trucos_busca(nombre_de(juego));
					for (int i = 0; i < st.ncheats; i++) st.cheats[i].name = trucos_lista(i), st.cheats[i].on = 0;
				} else {
					st.ncheats = trucos_de(juego, &on);
					for (int i = 0; i < st.ncheats; i++) st.cheats[i].name = truco(i, &on), st.cheats[i].on = on;
				}
				if (!st.ncheats) {
					if (st.cheats_state == CHEATS_FOUND)
						st.status = (char *)(trucos_hay() ? T("No list looks like this game.", "Nenhuma lista parece com esse jogo.") : T("trucos.bin is not on the card.", "Falta o trucos.bin no cartão."));
					st.cheats_state = CHEATS_NONE;
				}
				sd_mia(0);
				lee = 0;
			}
			for (int i = 0; i < 4; i++) st.hints[i].button = 0;
			int h = 0;
			if (st.cheats_state == CHEATS_LIST) hint(h++, H_A, 0, "On/off", "Liga/desliga");
			if (st.cheats_state == CHEATS_FOUND) hint(h++, H_A, 0, "Add", "Adicionar");
			hint(h++, H_C, 0, "Back", "Voltar");
			if (st.cheats_state != CHEATS_FOUND) hint(h++, H_KEY, "X", "Look up", "Procurar");
			if (draw == 2) screen = UI_CHEATS, ui_draw(screen, &st);
			else ui_draw_rows(screen, &st), ui_draw_footer(&st);
			draw = 0;
		}
		u32 c = conio_getc();
		if (!c) {
			if (vblank() && tick() == 2) draw = 1;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_C)) {
			if (st.cheats_state != CHEATS_FOUND) break;
			st.cheats_state = CHEATS_LIST, st.cur = st.top = 0, st.status = 0;  // out of the lists found, to the game's
			lee = 1, draw = 2;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_UP) || BUTTON_DOWN(c, PAD_DOWN)) {
			step(&st.cur, &st.top, st.ncheats, 8, BUTTON_DOWN(c, PAD_DOWN) ? 1 : -1);
			st.status = 0;
			draw = 1;
		} else if (BUTTON_DOWN(c, PAD_A) && st.ncheats && st.cheats_state != CHEATS_NONE) {
			int found = st.cheats_state == CHEATS_FOUND;
			sd_mia(1);
			int mal = found ? trucos_coge(juego, st.cur) : truco_cambia(st.cur);
			sd_mia(0);
			st.status = mal ? (char *)T("Could not write it on the card.", "Não deu pra gravar no cartão.") : 0;
			if (found && !mal) st.cheats_state = CHEATS_LIST, st.cur = st.top = 0;
			lee = 1, draw = found ? 2 : 1;
		} else if (BUTTON_DOWN(c, PAD_X) && st.cheats_state != CHEATS_FOUND) {
			st.cheats_state = CHEATS_FOUND, st.cur = st.top = 0, st.status = 0;
			lee = 1, draw = 2;
		}
	}
	st.status = 0;
}

// What the game is (link_mail.h: REQ_ABOUT), a page at a time.
LEJOS static void about_screen(const char *place, int index)
{
	enum { ROWS = 7 };  // screens.c's ABOUT_ROWS
	int draw = 2, lines = 0;
	st.top = 0, st.about_state = ABOUT_ASKING, st.status = 0;
	for (int i = 0; i < 4; i++) st.hints[i].button = 0;
	hint(0, H_C, 0, "Back", "Voltar");
	ask(REQ_ABOUT, place, 0, T("Looking it up on Wikipedia...", "Procurando na Wikipedia..."));
	for (;;) {
		if (draw) {
			fill_link();
			if (RD(about_index) == (u32)index && !pending) {
				st.about_state = RD(about_state);
				mb->about_title[63] = mb->about_text[MAIL_ABOUT - 1] = 0;
				st.about_title = mb->about_title, st.about_text = mb->about_text;
				lines = st.about_state == ABOUT_FOUND ? ui_wrap(0, 0, 284, 0, st.about_text, 0, 0, 0) : 0;
				st.hints[1].button = 0;
				if (lines > ROWS) hint(1, H_KEY, "UP DOWN", "Scroll", "Rolar");
			}
			if (draw == 2) screen = UI_ABOUT, ui_draw(screen, &st);
			else ui_draw_rows(screen, &st), ui_draw_footer(&st);
			draw = 0;
		}
		u32 c = conio_getc();
		if (!c) {
			if (!vblank()) continue;
			if (tick() == 2) draw = 2;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_C)) break;
		int was = st.top;
		if (BUTTON_DOWN(c, PAD_DOWN) && st.top + ROWS < lines) st.top += ROWS;
		if (BUTTON_DOWN(c, PAD_UP) && st.top) st.top -= ROWS;
		if (st.top != was) draw = 1;
	}
	st.status = 0;
}

// X on a game of the list: its options (link_mail.h: REQ_GAME), the Link doing the work on the card.
static void game_options(int index, const char *game)
{
	enum { ROW_FAV, ROW_RAM, ROW_COVER, ROW_CHEATS, ROW_ABOUT, ROW_BUPS, ROW_REMOVE, ROWS };  // screens.c's GAME_ROWS
	static char place[8];
	static char name[64], last[16];
	int draw = 2;
	tapa_quita();
	BGON = 0x0001;
	snprintf(place, sizeof place, "%d", index);
	copy(name, game, sizeof name);
	st.game_name = name;
	st.game_known = 0, st.game_gid = 0, st.game_last = 0, st.cur = 0, st.status = 0, pending = 0;
	ask(REQ_GAME, place, "", T("Asking the Link...", "Perguntando ao Link..."));
	ficha_disco(index);
	for (;;) {
		if (draw) {
			fill_link();
			mb->game.folder[63] = mb->game.gid[19] = mb->game.last[15] = 0;
			if (RD(game.known) && RD(game.index) == (u32)index) {
				st.game_known = 1;
				st.game_exmem = RD(game.exmem);
				st.game_cover = RD(game.cover);
				st.covers = 1;
				st.game_bups = bups;
				st.game_gid = mb->game.gid;
				st.game_fav = RD(game.fav), st.game_secs = RD(game.secs), st.game_cheats = RD(game.cheats), st.game_on = RD(game.on);
				copy(last, mb->game.last, sizeof last);
				st.game_last = last;
			}
			for (int i = 0; i < 4; i++) st.hints[i].button = 0;
			if (st.cur == ROW_CHEATS || st.cur == ROW_ABOUT || st.cur == ROW_BUPS) hint(0, H_A, 0, "Open", "Abrir");
			else hint(0, H_A, 0, "Change", "Trocar");
			hint(1, H_C, 0, "Back", "Voltar");
			if (draw == 2) screen = UI_GAME, ui_draw(screen, &st);
			else ui_draw_rows(screen, &st), ui_draw_footer(&st);
			draw = 0;
		}
		u32 c = conio_getc();
		if (!c) {
			if (!vblank()) continue;
			if (tick() == 2) draw = 1;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_C)) break;
		if (BUTTON_DOWN(c, PAD_UP) || BUTTON_DOWN(c, PAD_DOWN)) {
			do st.cur = (st.cur + (BUTTON_DOWN(c, PAD_UP) ? ROWS - 1 : 1)) % ROWS; while (!ui_game_rows[st.cur]);  // SATURNET: only what works
			st.status = 0;
			draw = 1;
		} else if (st.cur == ROW_FAV && st.game_known && BUTTON_DOWN(c, PAD_A)) {
			sd_mia(1);
			if (ficha_pon_fav(de_juego, !st.game_fav)) st.status = (char *)T("Could not write it on the card.", "Não deu pra gravar no cartão.");
			else WR(game.fav, !st.game_fav), fichas_marca(mb->fav);
			sd_mia(0);
			draw = 1;
		} else if (st.cur == ROW_RAM && (BUTTON_DOWN(c, PAD_LEFT) || BUTTON_DOWN(c, PAD_RIGHT) || BUTTON_DOWN(c, PAD_A))) {
			int v = (st.game_exmem + (BUTTON_DOWN(c, PAD_LEFT) ? 3 : 1)) % 4;
			if (st.game_exmem == 4) st.status = (char *)T("Start it once and come back here.", "Abra uma vez e volte aqui.");
			else {
				sd_mia(1);
				int e = cfg_pon_exmem(serie, de_juego, v);
				sd_mia(0);
				st.status = e == CFG_PERDIDO ? (char *)T("saroocfg.txt is damaged: use saroocfg.bak.", "saroocfg.txt danificado: use saroocfg.bak.")
				          : e ? (char *)T("Could not write it on the card.", "Não deu pra gravar no cartão.") : 0;
				if (!e) WR(game.exmem, v);
			}
			draw = 1;
		} else if (st.cur == ROW_COVER && st.covers) {
			if (BUTTON_DOWN(c, PAD_A) || BUTTON_DOWN(c, PAD_RIGHT)) {
				caras_screen(index, de_juego);
				st.cur = ROW_COVER, st.top = 0, draw = 2;
			}
		} else if ((st.cur == ROW_CHEATS || st.cur == ROW_ABOUT || st.cur == ROW_BUPS) && (BUTTON_DOWN(c, PAD_A) || BUTTON_DOWN(c, PAD_RIGHT))) {
			int row = st.cur;
			if (row == ROW_CHEATS && st.game_exmem == 3) {  // they live where these games have their data
				st.status = (char *)T("With 16 MB there are no cheats.", "Com 16 MB não há trapaças.");
				draw = 1;
				continue;
			}
			if (row == ROW_CHEATS) cheats_screen(de_juego);
			else if (row == ROW_BUPS) bups_screen(serie);
			else about_screen(place, index);
			st.cur = row, st.top = 0;
			ask(REQ_GAME, place, "", T("Asking the Link...", "Perguntando ao Link..."));  // how many cheats are on now
			ficha_disco(index);
			draw = 2;
		}
	}
	st.status = 0;
	BGON = layers;
}

// ---------------------------------------------------------------- a game's sheet: its video, what it is, A starts it

// A game's video: /SAROO/video/<its folder>.ssv on the card (tools/videos.py makes them), read a frame at a time
// by the MCU into the cartridge's RAM and copied into the cover's layer, in the cover's box. The file, big-endian:
// "SSV1", width, height, frames a second, frames (u16 each), then at 0x20 its 256 colours (r, g, b), then at 0x320
// the frames, a byte a pixel.
#define VIDEO_BUF ((u8 *)0x22F50000)   // free cartridge RAM between the mailbox and the soft UART: 64 KB
#define TEXT_BUF ((char *)0x22F4C000)  // and 16 KB below it: the game's text, when the card has one
static struct { int w, h, every, frames, at, wait, x, y; char path[160]; } video;

static int con_video(void) { return video.frames > 0; }

// The game's folder in the SAROO's list (IMGINFO: "folder", or "folder/file" on older firmwares).
static void folder_of(int index, char *out, int n)
{
	int *paths = (int *)(IMGINFO_ADDR + 4);
	copy(out, (char *)IMGINFO_ADDR + LE32(&paths[index]), n);
	char *slash = strchr(out, '/');
	if (slash) *slash = 0;
}

static int video_open(const char *folder)
{
	video.frames = 0;
	snprintf(video.path, sizeof video.path, "/SAROO/video/%s.ssv", folder);
	u8 *h = VIDEO_BUF;
	if (read_file(video.path, 0, 0x320, h) != 0x320 || memcmp(h, "SSV1", 4)) return 0;
	int w = h[4] << 8 | h[5], hh = h[6] << 8 | h[7], fps = h[8] << 8 | h[9], frames = h[10] << 8 | h[11];
	if (!w || w > UI_COVER_W || !hh || hh > UI_COVER_H || w * hh > 0x10000 || !fps || !frames) return 0;
	for (int i = 0; i < 256; i++) nbg1_set_cram(i, h[0x20 + i * 3], h[0x21 + i * 3], h[0x22 + i * 3]);
	video.w = w, video.h = hh, video.frames = frames, video.at = 0, video.wait = 0;
	video.every = fps >= 60 ? 1 : 60 / fps;
	video.x = UI_COVER_X + (UI_COVER_W - w) / 2, video.y = UI_COVER_Y + (UI_COVER_H - hh) / 2;
	PRINA = 0x0706, CCCTL = 0x0000, BGON = 0x0203;  // as main.c's gif_timer shows a cover: its layer over ours, in a window
	vdp2_win0(1, 1, video.x, video.y, video.x + w - 1, video.y + hh - 1);
	return 1;
}

static void video_frame(void)  // the next frame, at a vertical blank
{
	if (!video.frames || ++video.wait < video.every) return;
	video.wait = 0;
	int bytes = video.w * video.h;
	if (read_file(video.path, 0x320 + video.at * bytes, bytes, VIDEO_BUF) != bytes) { video.frames = 0; return; }
	u8 *dst = (u8 *)(VDP2_VRAM + 0x20000) + video.y * 512 + video.x, *src = VIDEO_BUF;
	for (int y = 0; y < video.h; y++, dst += 512, src += video.w) scu_dmemcpy(dst, src, video.w, 2);
	video.at = (video.at + 1) % video.frames;
}

// The sheet of the game at index (the SAROO's list). Returns the game it ends on, -1 when one was started.
#define FICHA_TXT ((char *)0x22B48000)  // free cartridge memory: 2.4 KB of the card's and 3.8 of Wikipedia's

static int game_sheet(int index)
{
	enum { ROWS = 7 };  // screens.c's SHEET_ROWS
	static char name[64], pos[16], place[8], last[16];
	int total = LE32((u8 *)IMGINFO_ADDR), dicho = 0, antes = 0, draw = 2, open = 1, about = 0, lines = 0, quieta = 0;
	for (;;) {
		if (open) {
			char folder[64];
			open = 0, draw = 2, about = 0, lines = 0, quieta = 0;
			folder_of(index, folder, sizeof folder);
			copy(name, folder, sizeof name);
			snprintf(pos, sizeof pos, "%d/%d", index + 1, total);
			snprintf(place, sizeof place, "%d", index);
			st.game_name = name, st.sheet_pos = pos, st.top = 0, st.status = 0;
			st.game_known = 0, st.game_gid = 0, st.game_last = 0, st.game_unlocked = st.game_total = 0;
			mark(index, &st.achievements);
			if (RD(about_state) != ABOUT_FOUND) WR(about_index, -1);  // it can be asked again; and an empty mailbox (0) is not the first game's
			st.about_state = ABOUT_ASKING, st.about_source = 0;
			// the card's text of the game in the SAROO's language (tools/videos.py: ScreenScraper's), by its video
			static const char *const site[] = {"zh", "en", "pt", "ja", "fr", "ru", "zh", "de", "es", "it", "pl", "sv", "el", "ro"};
			char txt[160];
			snprintf(txt, sizeof txt, "/SAROO/video/%s.%s.txt", folder, lang_id < (int)(sizeof site / sizeof *site) ? site[lang_id] : "en");
			sd_mia(1);  // SATURNET: the music waits for the card, and for a whole video if there is one
			antes = ficha_texto(folder, FICHA_TXT, 2400);
			st.game_state = estado_de(folder);
			st.covers = 1;
			int n = read_file(txt, 0, 0x3FFF, TEXT_BUF);
			if (n > 0) TEXT_BUF[n] = 0, st.about_text = TEXT_BUF, st.about_state = ABOUT_FOUND, st.about_source = "ScreenScraper", about = 2;
			pending = 0;
			ask(REQ_GAME, place, "", "");
			st.status = 0;
			sd_mia(1);  // ask() let it go on
			if (video_open(folder)) {
				tapa_quita();
				st.media = 2;
				if (vive) vive = 0, SS_ARG = 0x8000 | index, SS_CMD = SSCMD_SELECT;  // its frames go where the picture's
			}
			else {
				sd_mia(0);
				cover_below();  // no video's frame left over the box: the cover's window comes back with the cover
				BGON = layers;
				apunta(index);
				st.media = st.cover;  // the list's cover, of this game or soon of it
			}
			screen = UI_SHEET;
		}
		if (draw) {
			fill_link();
			mb->game.gid[19] = mb->game.last[15] = 0;
			if (RD(game.known) && RD(game.index) == (u32)index) {
				st.game_known = 1;
				st.game_gid = mb->game.gid;
				st.game_secs = RD(game.secs);
				st.game_unlocked = RD(game.unlocked), st.game_total = RD(game.total);
				copy(last, mb->game.last, sizeof last);
				st.game_last = last;
			}
			if (about != 2 && st.about_state == ABOUT_ASKING && RD(about_index) == (u32)index && !pending) {  // asked, or before
				st.about_state = RD(about_state);
				mb->about_title[63] = mb->about_text[MAIL_ABOUT - 1] = 0;
				st.about_text = mb->about_text;
			}
			st.about_mine = antes && about != 2;
			if (st.about_mine) {  // SATURNET: which copy this is, and then what Wikipedia says of the game
				int s = st.about_state;
				FICHA_TXT[antes] = 10;
				copy(FICHA_TXT + antes + 1, s == ABOUT_FOUND ? (const char *)mb->about_text : s == ABOUT_ASKING ? T("Looking it up on Wikipedia...", "Procurando na Wikipedia...")
				     : s == ABOUT_NONE ? T("Wikipedia has nothing on it.", "A Wikipedia não tem nada sobre ele.") : T("Wikipedia did not answer.", "A Wikipedia não respondeu."), 4000);
				st.about_text = FICHA_TXT;
				st.about_source = s == ABOUT_FOUND ? 0 : " ";
			}
			lines = st.about_state == ABOUT_FOUND || st.about_mine ? ui_wrap(0, 0, UI_COVER_X - 30, 0, st.about_text, 0, 0, 0) : 0;
			for (int i = 0; i < 4; i++) st.hints[i].button = 0;
			hint(0, H_A, 0, "Play", "Jogar");
			hint(1, H_C, 0, "Back", "Voltar");
			if (st.media != 2 && st.covers) hint(2, H_KEY, "Y", "Cover", "Capa");  // SATURNET: L R still goes to the next game
			else hint(2, H_KEY, "L R", "Game", "Jogo");
			hint(3, H_KEY, "X", "Options", "Opções");
			if (draw == 2) ui_draw(screen, &st);
			else ui_draw_rows(screen, &st), ui_draw_footer(&st);
			draw = 0;
		}
		u32 c = conio_getc();
		if (!c) {
			if (!vblank()) continue;
			video_frame();
			if (st.media != 2) {
				int was = st.cover;
				tapa_tic();
				gif_timer();  // the cover, when the MCU has it
				if (st.cover != was) st.media = st.cover, draw = 2;
			}
			if (tick() == 2) st.status = 0, draw = 1;
			if (dicho && !--dicho) st.status = 0, draw = 1;
			// the game first, then what it is; SATURNET: a second on it, not at every game passed by
			if (++quieta > 60 && !about && !pending && st.about_state == ABOUT_ASKING && RD(about_index) != (u32)index)
				ask(REQ_ABOUT, place, 0, ""), st.status = 0, about = 1;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_C)) break;
		if (BUTTON_DOWN(c, PAD_A)) {
			video.frames = 0;
			launch(index);
			return -1;
		}
		if (BUTTON_DOWN(c, PAD_Y) && st.media != 2) {  // SATURNET: all its covers
			caras_screen(index, name);
			open = 1;
			continue;
		}
		if (BUTTON_DOWN(c, PAD_X)) {
			if (video.frames) video.frames = 0, sd_mia(0);
			game_options(index, name);
			open = 1;
			continue;
		}
		if ((BUTTON_DOWN(c, PAD_LT) || BUTTON_DOWN(c, PAD_LEFT) || BUTTON_DOWN(c, PAD_RT) || BUTTON_DOWN(c, PAD_RIGHT)) && total > 1) {
			index = (index + (BUTTON_DOWN(c, PAD_LT) || BUTTON_DOWN(c, PAD_LEFT) ? total - 1 : 1)) % total;
			open = 1;
			continue;
		}
		int was = st.top;
		if (BUTTON_DOWN(c, PAD_DOWN) && st.top + ROWS < lines) st.top += ROWS;
		if (BUTTON_DOWN(c, PAD_UP) && st.top) st.top -= ROWS;
		if (st.top != was) draw = 1;
	}
	if (video.frames) video.frames = 0, sd_mia(0);
	cover_below(), st.cover = 0;  // the list asks for its cover again
	st.status = 0;
	return index;
}

// menu_run's keys before the menu's own: START opens the Link's screens. True: the menu is to be drawn again.
int link_key(MENU_DESC *m, u32 ctrl)
{
	quieto = 0;
	if (m == &sel_menu && screen == UI_GAMES && BUTTON_DOWN(ctrl, PAD_X) && m->num) {
		game_options(page * PAGE_ITEMS + m->current, st.items[st.cur] ? st.items[st.cur] : "");
		apunta(page * PAGE_ITEMS + m->current);  // its cover may be another now, or none
		return 1;
	}
	if (m == &sel_menu && screen == UI_GAMES && BUTTON_DOWN(ctrl, PAD_A) && m->num) {  // the game's sheet; its A starts it
		int to = game_sheet(page * PAGE_ITEMS + m->current);
		if (to < 0) return 1;
		if (to / PAGE_ITEMS != page && total_page > 1) {  // the list on the sheet's game: its page (main.c makes it)...
			page = to / PAGE_ITEMS - 1;
			m->handle((PAD_RT << 16) | PAD_RT);
		}
		m->current = to % PAGE_ITEMS < m->num ? to % PAGE_ITEMS : 0;  // ...and its row, with its cover
		apunta(page * PAGE_ITEMS + m->current);
		return 1;
	}
	if (m == &main_menu && BUTTON_DOWN(ctrl, PAD_LT)) return 1;  // the SAROO's L (next language, not saved): Settings does it
	if (!BUTTON_DOWN(ctrl, PAD_START)) return 0;
	link_screens();
	return 1;
}

// ---------------------------------------------------------------- text the Link's font does not have

int ui_wide(int x, int y, int ucs, int c, int draw)
{
	u8 *f = find_font(ucs);
	if (!draw) return f[0];
	int bw = f[1] >> 4, bh = f[1] & 15, bx = f[2] >> 4, by = f[2] & 15, two = bw > 8;
	for (int r = 0; r < bh; r++) {
		int b = two ? f[3 + r * 2] << 8 | f[4 + r * 2] : f[3 + r] << 8;
		for (int i = 0; i < bw; i++)
			if (b & (0x8000 >> i)) ui_rect(x + bx + i, y + 1 + by + r, 1, 1, c);
	}
	return f[0];
}
