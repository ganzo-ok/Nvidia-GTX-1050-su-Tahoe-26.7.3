#!/usr/bin/env python3
"""Genera gr_mt_01.h (ANALISI_30): programma R[i] = A[i]*B[i] + 1.0 con i = ctaid*32 + tid, QMD V02_01 per 512 gruppi da 32 thread.
Codifiche: emit_gm107.cpp (Mesa 24.0.0); riscontri in gm107.asm.h dove ci sono. Simula il programma sulla CPU.
Uso: python3 -I genera_mt_01.py <AUDIT_SRC_03> <uscita.h>"""
import re, struct, sys
src, out = sys.argv[1], sys.argv[2]
asm = open(src + '/gm107.asm.h').read()
def f(v, b, n): assert 0 <= v < 1 << n, (v, n); return v << b
PT = f(7, 16, 3)
mov32i = lambda d, i: 0x0100000000000000 | f(i, 20, 32) | f(0xf, 12, 4) | PT | d
s2r = lambda d, sv: 0xf0c8000000000000 | f(sv, 20, 8) | PT | d
shli = lambda d, a, n: 0x3848000000000000 | f(n, 20, 19) | PT | f(a, 8, 8) | d
iadd = lambda d, a, b: 0x5c10000000000000 | f(b, 20, 8) | PT | f(a, 8, 8) | d
iadd32i = lambda d, a, i: 0x1c00000000000000 | f(i, 20, 32) | PT | f(a, 8, 8) | d
ffma = lambda d, a, b, c: 0x5980000000000000 | f(c, 39, 8) | f(b, 20, 8) | PT | f(a, 8, 8) | d
MEM = f(7, 58, 3) | f(4, 53, 3) | f(1, 52, 1) | PT
ld = lambda d, a: 0x8000000000000000 | MEM | f(a, 8, 8) | d
st = lambda a, d: 0xa000000000000000 | MEM | f(a, 8, 8) | d
EXIT, NOP = 0xe300000000000000 | PT | 0xf, 0x50b0000000070f00
def S(stl=15, wr=7, rd=7, wt=0): return stl | wr << 5 | rd << 8 | wt << 11
def sched(*s): return sum(x << 21 * i for i, x in enumerate(s))
hx = lambda x: '0x%016x' % x
# riscontri con codici già presenti in Mesa
for got, want in [(shli(4, 4, 0x14), '0x3848000001470404'), (iadd(4, 2, 3), '0x5c10000000370204'), (iadd(1, 4, 1), '0x5c10000000170401'),
                  (iadd32i(7, 7, 0x3ff00000), '0x1c03ff0000070707'), (iadd32i(1, 1, 0x7ff00000), '0x1c07ff0000070101'),
                  (ffma(5, 4, 5, 0), '0x5980000000570405'), (mov32i(3, 0xffffffff), '0x010ffffffff7f003'), (NOP, '0x50b0000000070f00')]:
    assert hx(got) == want and want in asm, (hx(got), want)
assert S(15, 1) == 0x72f and S(15, 7, 7, 3) == 0x1fef and S(13) == 0x7ed            # controllo: gm107.asm
assert st(0, 2) == 0xbc90000000070002                                               # provato sulla GPU (Test 30)
A, B, R = 0x520000, 0x530000, 0x540000
NTHR, NGRP = 32, 512
seq = [(s2r(0, 0x21), S(15, wr=0)), (s2r(1, 0x25), S(15, wr=1)), (shli(2, 1, 5), S(15, wt=2)),
       (iadd(2, 2, 0), S(15, wt=1)), (shli(2, 2, 2), S()), (iadd32i(4, 2, A), S()),
       (iadd32i(6, 2, B), S()), (iadd32i(8, 2, R), S()), (mov32i(5, 0), S()),
       (mov32i(7, 0), S()), (mov32i(9, 0), S()), (mov32i(12, 0x3f800000), S()),
       (ld(10, 4), S(15, wr=0)), (ld(11, 6), S(15, wr=1)), (ffma(13, 10, 11, 12), S(15, wt=3)),
       (st(8, 13), S()), (EXIT, S()), (NOP, S())]
prog = []
for i in range(0, len(seq), 3):
    prog.append(sched(*[x[1] for x in seq[i:i + 3]])); prog += [x[0] for x in seq[i:i + 3]]
# simulatore: decodifica le parole generate, indipendente dai nomi usati sopra
def run(tid, cta, mem):
    r = [0] * 256
    for k, x in enumerate(prog):
        if k % 4 == 0: continue
        d, a, b, top = x & 255, x >> 8 & 255, x >> 20 & 255, x >> 48
        if top == 0xf0c8: r[d] = {0x21: tid, 0x25: cta}[x >> 20 & 255]
        elif top == 0x3848: r[d] = r[a] << (x >> 20 & 0x1f) & 0xffffffff
        elif top == 0x5c10: r[d] = r[a] + r[b] & 0xffffffff
        elif top >> 8 == 0x1c: r[d] = r[a] + (x >> 20 & 0xffffffff) & 0xffffffff
        elif top >> 8 == 0x01: r[d] = x >> 20 & 0xffffffff
        elif top == 0x9c90: r[d] = mem[r[a] | r[a + 1] << 32]
        elif top & 0xff80 == 0x5980:
            fl = lambda v: struct.unpack('<f', struct.pack('<I', v))[0]
            r[d] = struct.unpack('<I', struct.pack('<f', fl(r[a]) * fl(r[b]) + fl(r[x >> 39 & 255])))[0]
        elif top == 0xbc90: mem[r[a] | r[a + 1] << 32] = r[d]
        elif top >> 8 == 0xe3: return
        else: assert x == NOP, hx(x)
u = lambda v: struct.unpack('<I', struct.pack('<f', float(v)))[0]
mem = {}
for i in range(NTHR * NGRP): mem[A + 4 * i] = u(i); mem[B + 4 * i] = u(i % 7 + 1)
n0 = len(mem)
for c in range(NGRP):
    for t in range(NTHR): run(t, c, mem)
assert len(mem) == n0 + NTHR * NGRP
for i in range(NTHR * NGRP): assert mem[R + 4 * i] == u(i * (i % 7 + 1) + 1) and i * (i % 7 + 1) + 1 < 1 << 24
defs = {m[0]: (int(m[2]), int(m[1])) for m in re.findall(r'#define NVC1C0_QMDV02_01_(\w+)\s+MW\((\d+):(\d+)\)', open(src + '/clc1c0qmd.h').read())}
q = 0
for n, v in dict(QMD_MAJOR_VERSION=2, QMD_VERSION=1, SM_GLOBAL_CACHING_ENABLE=1, RELEASE_MEMBAR_TYPE=1, CWD_MEMBAR_TYPE=1,
                 API_VISIBLE_CALL_LIMIT=1, PROGRAM_OFFSET=0, CTA_RASTER_WIDTH=NGRP, CTA_RASTER_HEIGHT=1, CTA_RASTER_DEPTH=1,
                 CTA_THREAD_DIMENSION0=NTHR, CTA_THREAD_DIMENSION1=1, CTA_THREAD_DIMENSION2=1, REGISTER_COUNT=16,
                 SHADER_LOCAL_MEMORY_CRS_SIZE=0x800).items():
    lo, hi = defs[n]; assert v < 1 << (hi - lo + 1); q |= v << lo
w = struct.unpack('<64I', q.to_bytes(256, 'little'))
with open(out, 'w') as o:
    o.write('// generato da genera_mt_01.py\nstatic constexpr uint32_t kMtA = 0x%x, kMtB = 0x%x, kMtR = 0x%x, kMtN = %d, kMtWords = %d;\n' % (A, B, R, NTHR * NGRP, len(prog)))
    o.write('static const uint64_t kMtProg[kMtWords] = {\n' + ''.join('    0x%016xULL,\n' % x for x in prog) + '};\n')
    o.write('static const uint32_t kMtQmd[64] = {\n' + ''.join('    ' + ', '.join('0x%08x' % x for x in w[i:i + 8]) + ',\n' for i in range(0, 64, 8)) + '};\n')
print(len(prog), 'parole;', NTHR * NGRP, 'thread simulati: risultati uguali a quelli attesi')
for x in prog: print('%016x' % x)
print([(i, hex(x)) for i, x in enumerate(w) if x])
