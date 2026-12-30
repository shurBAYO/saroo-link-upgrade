#!/usr/bin/env python3
# SATURNET - Copyright (C) 2026 shurBAYO
# SPDX-License-Identifier: GPL-3.0-only
# The menu's texts as files for the card: build/idiomas/<lang_id>.bin, which go in /SAROO/idiomas/ (ajustes_sd.c).
# A text a language lacks stays in English.
import sys; sys.path.insert(0, 'tr')
import build as b
b.SOURCES = b.SOURCES[:2]  # the menu's own; the ESP32 has its own
ps = b.pairs(); k = b.keys(ps); j, s = b.fonts(); d = b.ROOT / 'menu/build/idiomas'; d.mkdir(parents=True, exist_ok=True)
for n, c in b.LANGS.items():
    t, e = b.load(c, ps, k); (d / f'{n}.bin').write_bytes(b.table(n, t))
    faltan = [x for x in e if 'no text' in x]
    print(c, len(t), 'textos,', len(faltan), 'sin traducir')
    if c == 'es':
        for x in faltan: print('  ', x)
        full = {p: t.get(p, p[0]) for p in ps}
        for x in full:
            w = b.width(full[x], j, s)
            if w[1]: print('   sin letra', full[x], w[1])
            px = {en: q for q, ns in b.ROOM.items() for en in ns.split('|')}.get(x[0], 296)
            if b.re.sub(r'%[ds]', '', full[x]) and w[0] > px: print('   ancho', w[0], 'de', px, full[x])
