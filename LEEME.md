# SAROO Link Upgrade

**Una mejora del menú de [SAROO Link](https://github.com/hudsonbrendon/saroo-link), de Hudson Brendon, para el SAROO de la SEGA Saturn.**

[English](README.md)

![Lista de juegos con tu carátula](imagenes/lista.png)

> ⚠️ Versión de pruebas. Funciona en mi SAROO, un clon con firmware 0.9. En otros todavía no lo sé. Cada uno por su cuenta y riesgo.

## Ponerlo

Sin adaptador y sin soldar. Usa una **SD vacía**: la tuya de siempre no se toca.

1. Descarga [**SAROO_LINK_UPGRADE.zip**](https://github.com/shurBAYO/saroo-link-upgrade/raw/main/SAROO_LINK_UPGRADE.zip), descomprímelo y copia su carpeta `SAROO` a la SD vacía (FAT32 o exFAT).
2. Mete uno o dos juegos en `SAROO/ISO`, cada uno en su carpeta.
3. Pon la tarjeta en el SAROO y enciende.

**Para quitarlo:** vuelve a poner tu tarjeta de siempre.

## ¿Ya lo tenías? Actualízalo

1. Descarga [**ACTUALIZACION.zip**](https://github.com/shurBAYO/saroo-link-upgrade/raw/main/ACTUALIZACION.zip) y descomprímelo.
2. Copia su carpeta `SAROO` a tu tarjeta y di que **sí** a reemplazar.

Solo cambia el menú: tus juegos, partidas, ajustes, fondo y música se quedan como están.

**Novedades del 31/12/2026**
- La música ya no se corta al mirar partidas, imágenes o la lista. Solo para un instante al guardar algo.
- Va fluido con muchos juegos: antes, con más de cien, el menú se quedaba pillado.
- En la lista, arriba el nombre corto y abajo el completo.
- **Haz tu propio fondo animado** con el [creador de fondos](https://saturninos.free.je/laboratorio/creador_fondos_saroo.html) de Los SaturninoS, en el navegador.
## Qué trae nuevo

- Fondo animado también en la lista de juegos, y un **modo reposo** que lo enseña a pantalla completa.
- **Tus propias carátulas:** metes `caratula.jpg` o `caratula.png` en la carpeta del juego. Tu `cover.bin` también vale.
- Varias imágenes por juego, y eliges cuál sale.
- **Partidas:** verlas, copiarlas, borrarlas y volver a meterlas, desde la tele.
- Memoria extra por juego, desde el menú.
- Todo se guarda en la SD: funciona sin ningún adaptador.

| Opciones de cada juego | Ajustes | Modo reposo |
|---|---|---|
| ![Opciones](imagenes/opciones.png) | ![Ajustes](imagenes/ajustes.png) | ![Modo reposo](imagenes/reposo.png) |

*Capturas de un emulador, con el adaptador conectado. Sin él, arriba pone «Desconectado»: es normal.*

## Cómo se usa

| Quiero... | Hago |
|---|---|
| Cambiar los ajustes y el idioma | En la primera pantalla, **START** y luego **L** |
| Favoritos, memoria extra y trucos | En la lista de juegos, **X** |
| Cambiar el fondo | Meto mi `mainmenu_bg.gif` en la carpeta `SAROO` |
| Hacer un fondo animado | Con el [**creador de fondos**](https://saturninos.free.je/laboratorio/creador_fondos_saroo.html) de Los SaturninoS, en el navegador |
| Cambiar la música | Meto mi `bgsound_r.pcm` en la carpeta `SAROO` |

## Partidas: para qué sirve

**Para guardar una copia de tus partidas y no perderlas.** Pulsa **START** y luego **R** hasta «Partidas».

- **A** hace una copia.
- **X** dos veces borra la partida. Antes guarda una copia.
- **Y** recupera la última que has borrado.

**Para volver a meter una copia:** en la lista de juegos ponte en el juego, pulsa **X**, elige «Meter partida», elige la copia y pulsa **A** dos veces.

Esta parte solo está probada en emulador.

## ¿Algo va mal?

Abre un [aviso](https://github.com/shurBAYO/saroo-link-upgrade/issues) y dime qué SAROO tienes, qué has pulsado, y pon una foto de la primera pantalla donde se lea la línea que empieza por `MCU`.

El Wi-Fi, Discord y Wikipedia necesitan un adaptador que todavía no está publicado.

---

Por **shurBAYO** (Los SaturninoS), sobre el trabajo de Hudson Brendon. No es una versión oficial suya. [Créditos](CREDITOS.md) · Licencia [GPL-3.0](LICENSE) · [El código](codigo/COMPILAR.md)
