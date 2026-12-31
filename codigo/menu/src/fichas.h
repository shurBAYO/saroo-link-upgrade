// SATURNET - Copyright (C) 2026 shurBAYO
// SPDX-License-Identifier: GPL-3.0-only
// What the menu keeps of each game on the card: a favourite or not, and its cheats (fichas.c).
enum { LISTAS_MAX = 24, TRUCOS_MAX = 128, CODIGOS_MAX = 319 };
void fichas_lee(void);                            // the card's files, once
void fichas_marca(volatile unsigned char *bits);  // the favourites of the SAROO's list now, a bit each
int ficha_fav(const char *juego);
int ficha_pon_fav(const char *juego, int si);     // 0, or it could not be written
int sobre_lee(const char *juego, int idioma, char *titulo, char *texto);  // what it is, kept on the card: is it there?
void sobre_guarda(const char *juego, int idioma, const char *titulo, const char *texto);
int trucos_de(const char *juego, int *puestos);   // how many it has, and how many are on
const char *truco(int i, int *puesto);            // of the game trucos_de was last asked about
int truco_cambia(int i);                          // on or off, on the card: 0, or it could not be written
int trucos_hay(void);                             // is /SAROO/trucos.bin there?
int trucos_busca(const char *juego);              // the lists that look like this game: how many
const char *trucos_lista(int i);
int trucos_coge(const char *juego, int i);        // that list for this game, everything off: 0, or not written
int trucos_prepara(const char *juego, volatile unsigned *donde);  // the codes that are on, for the agent: how many
const char *nombre_ya(const char *juego);         // the same if it is known already, or 0: never from the card
const char *nombre_de(const char *juego);         // what the disc is, by its number; not known: the folder's own name
int nombre_por_id(const char *id, char *es);       // the same from the number alone, 68 letters: 0, it is not known
const char *nota_de(const char *juego);           // fichas.ps1's line on this copy ("" none), without touching the card
int estado_de(const char *juego);                 // 1 as it was sold, 2 changed, 0 not known
int ficha_texto(const char *juego, char *t, int n);  // name, version and the folder's nota.txt, for its sheet: letters written
int serie_de(const char *juego, char *id);        // the disc's number and version, 16 characters: 0, it was not found
void serie_apunta(const char *juego, const char *id);  // as it starts: kept in the cartridge until the menu is back
enum { CARAS_MAX = 512 };
int caratulas_de(const char *juego, int *cual);    // caratulas.ps1's: how many covers it may have, and which it has (from 1)
void caratula_fija(int index, const char *juego);
enum { CARA_BIN = 254, CARA_NADA };
int caratula_mia(const char *juego);
int caratula_pon(int index, const char *juego, int mia, int k);
const char *propia_nombre(int k);
int propia_hay(const char *juego, int k, char *ruta, unsigned *suma);
int propia_lista(const char *ruta, unsigned suma, unsigned char *b, int *w, int *h);
void propia_guarda(const char *ruta, unsigned suma, unsigned char *b, int w, int h);
int caratula_i(const char *juego, int i, unsigned *donde, int *w, int *h);
int caratula_donde(int index, const char *juego, unsigned *donde, int *w, int *h);
int caratula_puede(int index, const char *juego);  // 0: it surely has none, and the SAROO need not be asked
int caratula(int index, const char *id);          // 0 none, 1 it has one, 2 taken away here
int caratula_cambia(int index, const char *id);   // away, or back again: 0, or it could not be written
