# SAROO Link Upgrade

**An upgrade of the [SAROO Link](https://github.com/hudsonbrendon/saroo-link) menu by Hudson Brendon, for the SEGA Saturn's SAROO.**

[Español](LEEME.md)

![Game list with your own cover](imagenes/lista.png)

> ⚠️ Test version. It works on my SAROO, a clone with firmware 0.9. On others I do not know yet. Use it at your own risk.

## Install

No adapter and no soldering. Use an **empty SD card**: your usual one is not touched.

1. Download [**SAROO_LINK_UPGRADE.zip**](https://github.com/shurBAYO/saroo-link-upgrade/raw/main/SAROO_LINK_UPGRADE.zip), unzip it and copy its `SAROO` folder to the empty card (FAT32 or exFAT).
2. Put one or two games in `SAROO/ISO`, each in its own folder.
3. Put the card in the SAROO and turn the console on.

It starts in Spanish. **To change the language:** START, then L. It is the first line.

**To remove it:** put your usual card back.

## Already have it? Update it

1. Download [**ACTUALIZACION.zip**](https://github.com/shurBAYO/saroo-link-upgrade/raw/main/ACTUALIZACION.zip) (the update) and unzip it.
2. Copy its `SAROO` folder to your card and say **yes** to replace.

Only the menu changes: your games, saves, settings, background and music stay as they are.

**What is new, 31 December 2026**
- The music no longer cuts out when you look at saves, pictures or the list. It only stops for a moment when something is saved.
- Smooth with a lot of games: before, with more than a hundred, the menu got stuck.
- In the list, the short name on top and the full one below.
- **Make your own animated background** with the [background maker](https://saturninos.free.je/laboratorio/creador_fondos_saroo.html) of Los SaturninoS, in your browser.
## What is new

- Animated background in the game list too, and an **idle mode** that shows it full screen.
- **Your own covers:** put `cover.jpg` or `cover.png` in the game's folder. Your `cover.bin` works too.
- Several pictures per game, and you choose which one shows.
- **Saves:** see them, copy them, delete them and put them back, from the TV.
- Extra memory per game, from the menu.
- Everything is kept on the SD card: it works without any adapter.

| Options of each game | Settings | Idle mode |
|---|---|---|
| ![Options](imagenes/opciones.png) | ![Settings](imagenes/ajustes.png) | ![Idle mode](imagenes/reposo.png) |

*Screenshots from an emulator, with the adapter connected. Without it the top says it is disconnected: that is normal.*

## How to use it

| I want to... | I do |
|---|---|
| Change the settings | On the first screen, **START** and then **L** |
| Favourites, extra memory and cheats | In the game list, **X** |
| Change the background | Put your `mainmenu_bg.gif` in the `SAROO` folder |
| Make an animated background | With the [**background maker**](https://saturninos.free.je/laboratorio/creador_fondos_saroo.html) of Los SaturninoS, in your browser |
| Change the music | Put your `bgsound_r.pcm` in the `SAROO` folder |

## Saves: what it is for

**To keep a copy of your saves, so you do not lose them.** Press **START** and then **R** until "Saves".

- **A** makes a copy.
- **X** twice deletes the save. It keeps a copy first.
- **Y** brings back the last one you deleted.

**To put a copy back:** in the game list go to the game, press **X**, choose "Put a save in", choose the copy and press **A** twice.

This part has only been tested in an emulator.

## Something is wrong?

Open an [issue](https://github.com/shurBAYO/saroo-link-upgrade/issues) and tell me which SAROO you have, what you pressed, and add a picture of the first screen where the line starting with `MCU` can be read.

Wi-Fi, Discord and Wikipedia need an adapter that is not published yet.

---

By **shurBAYO** (Los SaturninoS), on top of Hudson Brendon's work. It is not an official version of his. [Credits](CREDITOS.md) · [GPL-3.0](LICENSE) licence · [Source code](codigo/COMPILAR.md)
