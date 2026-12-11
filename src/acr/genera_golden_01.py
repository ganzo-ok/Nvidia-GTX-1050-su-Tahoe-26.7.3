#!/usr/bin/env python3
"""Genera gr_golden_01.h dalla traccia (regs.txt, 645049-649606) e verifica contro sw_ctx, sw_bundle_init, sw_method_init.
Uso: python3 -I genera_golden_01.py <regs.txt> <firmware/nvidia> <golden_nouveau_01.bin> <uscita.h>"""
import hashlib, struct, sys
regs, fw, gold, out = sys.argv[1:5]
ops = []
for l in open(regs):
    f = l.split(); n = int(f[0])
    if not 645049 <= n <= 649606: continue
    a, v = int(f[3], 16), int(f[4], 16)
    if f[2] == 'W4' and 0x400000 <= a < 0x600000: ops.append((a, v))
    elif f[2][0] == 'W': assert a in (0x070000,) or 0x9000 <= a < 0xa000 or a < 0x1000 or a >= 0x700000, hex(a)
    elif a == 0x40060c: ops.append((0xffffffff, 0))          # gf100_gr_wait_idle
W = [o for o in ops if o[0] != 0xffffffff]
rd = lambda p: open(fw + '/' + p, 'rb').read()
ctx = [(a, v) for a, _, v in struct.iter_unpack('<III', rd('gp107/gr/sw_ctx.bin'))]
assert W[:len(ctx)] == ctx, 'sw_ctx'
bun = list(struct.iter_unpack('<II', rd('gp102/gr/sw_bundle_init.bin')))
exp, cur = [(0x400208, 0x80000000)], None
for a, v in bun:
    if cur != v: exp.append((0x400204, v)); cur = v
    exp.append((0x400200, a))
exp.append((0x400208, 0))
i = W.index((0x400208, 0x80000000)); assert W[i:i + len(exp)] == exp, 'sw_bundle_init'
m, cur = [], None
for a, v in struct.iter_unpack('<II', rd('gp102/gr/sw_method_init.bin')):
    if cur != v: m.append((0x40448c, v)); cur = v
    m.append((0x404488, 0x80000000 | a))
j = next(k for k, o in enumerate(W) if o[0] == 0x40448c); assert W[j:j + len(m)] == m, 'sw_method_init'
g = open(gold, 'rb').read(); assert len(g) == 0x62400
with open(out, 'w') as o:
    o.write('// generato da genera_golden_01.py: %d scritture, %d attese (0xffffffff)\n' % (len(W), len(ops) - len(W)))
    o.write('static const uint32_t kGolden[][2] = {\n' + ''.join('    { 0x%06x, 0x%08x },\n' % x for x in ops) + '};\n')
    o.write('// immagine golden di nouveau (TEST_25), sha256 %s: solo parole non zero { indice, valore }\n' % hashlib.sha256(g).hexdigest())
    nz = [(k, x) for k, (x,) in enumerate(struct.iter_unpack('<I', g)) if x]
    o.write('static const uint32_t kGoldenRefWords = %d;\nstatic const uint32_t kGoldenRef[][2] = {\n' % (len(g) // 4))
    o.write(''.join('    { %d, 0x%08x },\n' % x for x in nz) + '};\n')
print(len(W), 'scritture', len(ops) - len(W), 'attese', len(nz), 'parole di riferimento; sw_* identici')
print('non da sw_*:', len(W) - len(ctx) - len(exp) - len(m))
