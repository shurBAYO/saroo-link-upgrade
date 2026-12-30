#!/usr/bin/env python3
# SATURNET - Copyright (C) 2026 shurBAYO
# SPDX-License-Identifier: GPL-3.0-only
# Which game a disc's number is, out of libretro-database's "metadat/redump/Sega - Saturn.dat":
#   python3 discos.py <dat> <nombres.bin> <redump.csv>
# nombres.bin, for the menu: "SNNO", how many, then 80 bytes each in order: key 12, name 68. redump.csv, for fichas.ps1.
import re, struct, sys, unicodedata
asc = lambda s, n: unicodedata.normalize('NFKD', s).encode('ascii', 'ignore').strip()[:n - 1].ljust(n, b'\0')

def clave(s):  # as fichas.c and fichas.ps1 do: MK-81057 and 81057 are one; GS-7103 is printed SG-7103 on its own disc
    s = re.sub(r'[^A-Z0-9]', '', s.upper())
    return re.sub(r'^MK', '', re.sub(r'^(SGS|GS|SG)', 'G', s))

def main(dat, bin_, csv):
    t, n, filas = open(dat, encoding='utf8').read(), {}, set()
    for b in re.split(r'\ngame \(', t)[1:]:
        nombre = re.search(r'name "([^"]*)"', b)[1]
        s = re.search(r'\n\tserial "([^"]*)"', b)
        r = re.search(r'rom \( name "[^"]*" size (\d+) crc \w+ md5 (\w+)', b)
        if not s or 'Proto' in nombre: continue
        k = clave(s[1])
        limpio = re.sub(r' \((Disc|CD) \w+\)( \([^)]*\))?', '', nombre)
        n.setdefault(k[:11], limpio)
        if r: filas.add((k, nombre, r[1], r[2].upper()))
        base = re.sub(r'(?<=\d)(50|08|06|09|18|05|13)$', '', k) if re.match(r'\d{7}$', k) else k  # MK-8105750 on the disc, or MK-81057 for all
        if base != k: n.setdefault(base[:11], limpio)
    o = b'SNNO' + struct.pack('>I', len(n))
    for k in sorted(n, key=lambda k: asc(k, 12)): o += asc(k, 12) + asc(n[k], 68)
    open(bin_, 'wb').write(o)
    open(csv, 'w', encoding='utf8', newline='\r\n').write('clave;nombre;bytes;md5\n' + ''.join(';'.join(x) + '\n' for x in sorted(filas)))
    print(len(n), 'numeros,', len(filas), 'discos')
if __name__ == '__main__': main(*sys.argv[1:])
