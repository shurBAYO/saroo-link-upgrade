// SATURNET: an exchange through controller port 2 (menu/src/puerto2.c on the Saturn, saturnet_menu.ino on the ESP32).
// Byte for byte, both ways at once.
//   ESP32:  5A op id off off n crc crc | write: n bytes, crc, crc, -     read: -
//   Saturn: A5 -                       | write: -, id once it is done    read: id, n bytes, crc, crc (of id and bytes)
// op 0 (nothing to ask) ends after the header.
#pragma once
enum { P2_NADA, P2_LEE, P2_ESCRIBE };
#define P2_CAB 8
#define P2_DATOS 32
#define P2_MAX (P2_CAB + P2_DATOS + 3)
#define P2_MS 5
extern int puerto2_on;
void puerto2_visita(void);
void puerto2_fin(void);
