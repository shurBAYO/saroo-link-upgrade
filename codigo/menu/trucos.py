#!/usr/bin/env python3
# SATURNET - Copyright (C) 2026 shurBAYO
# SPDX-License-Identifier: GPL-3.0-only
# The card's /SAROO/trucos.bin, out of libretro-database's "cht/Sega - Saturn" (CC BY-SA 4.0): python3 trucos.py <folder> <out>
# Only cheats the agent can do whole: writes of 16 bits (1) and 8 (3) in work RAM. One with a condition (D) or anything
# else stays out entire: half of it would write when it should not.
import re, struct, sys, unicodedata
from pathlib import Path
asc = lambda s, n: unicodedata.normalize('NFKD', s).encode('ascii', 'ignore').strip()[:n - 1].ljust(n, b'\0')

def codigos(t):
    p = [x for x in re.split(r'[^0-9A-Za-z?]+', t) if x]
    q = []
    for x in p: q += [x[:8], x[8:]] if len(x) == 12 else [x]
    if not q or len(q) % 2: return None
    o = []
    for a, v in zip(q[::2], q[1::2]):
        if not re.fullmatch(r'[0-9A-Fa-f]{8}', a) or not re.fullmatch(r'[0-9A-Fa-f]{4}', v): return None
        a, v = int(a, 16), int(v, 16); k, d = a >> 28, a & 0xfffffff
        if k in (0xF, 0xB): continue            # an Action Replay's own start-up: the agent needs none
        if k not in (1, 3) or (k == 1 and d & 1): return None
        if not (0x200000 <= d < 0x300000 or 0x6000000 <= d < 0x6100000): return None
        o.append((a, v & 0xff if k == 3 else v))
    return o or None

def main(src, out):
    L, si, no = [], 0, 0
    for f in sorted(Path(src).glob('*.cht')):
        t = f.read_text('utf8', 'replace'); d = dict(re.findall(r'^\s*cheat(\d+_(?:desc|code))\s*=\s*"([^"]*)"', t, re.M)); b, n = b'', 0
        for k in sorted({int(x.split('_')[0]) for x in d}):
            c = codigos(d.get(f'{k}_code', ''))
            if not c or n >= 128: no += 1; continue
            b += asc(d.get(f'{k}_desc', '') or f'Cheat {k + 1}', 44) + struct.pack('>I', len(c)) + b''.join(struct.pack('>II', *x) for x in c); n += 1
        si += n
        if n: L.append((f.stem, b, n))
    at = 8 + 80 * len(L); cab, dat = b'SNTR' + struct.pack('>I', len(L)), b''
    assert at <= 0x8000 and all(len(b) <= 0x10000 for _, b, _ in L)
    for s, b, n in L: cab += asc(s, 64) + struct.pack('>IIII', at + len(dat), len(b), n, 0); dat += b
    Path(out).write_bytes(cab + dat); print(len(L), 'listas,', si, 'trucos,', no, 'fuera,', len(cab + dat), 'bytes')
if __name__ == '__main__': main(*sys.argv[1:])
