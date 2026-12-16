#!/usr/bin/env python3
"""Lista MMIO del contesto GR (33 coppie) dalla traccia grezza; verifica che siano le scritture consecutive del golden (regs.txt).
Uso: python3 -I genera_mmio_01.py <traccia.txt> <regs.txt> <uscita.h>"""
import sys
m = {}
for n, l in enumerate(open(sys.argv[1]), 1):
    if n < 750640: continue
    if n > 750712: break
    f = l.split()
    if f[0] == 'W' and 0xd02f4000 <= int(f[4], 16) < 0xd02f4200: m[int(f[4], 16) - 0xd02f4000] = int(f[5], 16)
p = [(m[i], m[i + 4]) for i in range(0, max(m) + 1, 8)]
assert len(p) == 33 and len(m) == 66
W = []
for l in open(sys.argv[2]):
    f = l.split()
    if 645049 <= int(f[0]) <= 649606 and f[2] == 'W4': W.append((int(f[3], 16), int(f[4], 16)))
assert any(W[i:i + 33] == p for i in range(len(W))), 'non consecutive nel golden'
with open(sys.argv[3], 'w') as o:
    o.write('// generato da genera_mmio_01.py: lista MMIO per contesto (33 coppie indirizzo, valore)\nstatic const uint32_t kGrMmio[][2] = {\n')
    o.write(''.join('    { 0x%06x, 0x%08x },\n' % x for x in p) + '};\n')
print('33 coppie, identiche a 33 scritture consecutive del golden')
