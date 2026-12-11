#!/usr/bin/env python3
"""Genera gr_init_01.h dalla traccia di nouveau (TEST_25/log/regs.txt, righe 526255-526901) e verifica contro sw_nonctx.bin.
Uso: python3 -I genera_grinit_01.py <regs.txt> <sw_nonctx.bin> <uscita.h>"""
import struct, sys
rows, idle = [], None
for l in open(sys.argv[1]):
    f = l.split(); n = int(f[0])
    if not 526255 <= n <= 526901: continue
    if n == 526641: assert f[3] == '400700'; rows.append((0xffffffff, 0)); continue   # gf100_gr_wait_idle
    if f[2] == 'W4' and f[3][0] in '45' and len(f[3]) == 6: rows.append((int(f[3], 16), int(f[4], 16)))
d = open(sys.argv[2], 'rb').read()
nc = [struct.unpack_from('<II', d, i) for i in range(0, len(d), 8)]
assert not [x for x in nc if x not in rows]
k = [i for i, r in enumerate(rows) if r == nc[0]]           # stesse coppie, stesso ordine, di seguito
assert any(rows[i:i + len(nc)] == nc for i in k), 'sw_nonctx non consecutivo'
addr = [r for r in rows if r[0] in (0x4188b4, 0x4188b8)]
assert addr == [(0x4188b4, 0xffec00), (0x4188b8, 0xffee00)]
w = sum(r[0] != 0xffffffff for r in rows)
with open(sys.argv[3], 'w') as o:
    o.write('// generato da genera_grinit_01.py (%d scritture; 0xffffffff = attesa GR libero; 4188b4/4188b8 sostituiti dal kext)\n' % w)
    o.write('static const uint32_t kGrInit[][2] = {\n')
    for a, v in rows: o.write('    { 0x%06x, 0x%08x },\n' % (a, v))
    o.write('};\n')
print(w, 'scritture,', len(nc), 'coppie sw_nonctx consecutive')
