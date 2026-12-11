#!/usr/bin/env python3
"""Prove senza GPU: esegue i lavori della libreria nel simulatore e confronta con il calcolo diretto (FMA della libm)."""
import array, os, random, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_02 as pg
from pjob_04 import simula, libm, fl, bt, DATA2
def apri(job):
    h = struct.unpack_from('<14I', job, 48); gx, gy, gz, bx, by, bz, regs, code, data, init, oo, ol, par, tmo = h
    w = struct.unpack('<%dQ' % (code // 8), job[128:128 + code]); d = bytearray(job[128 + code:128 + code + init]) + bytearray(data - init)
    return h, w, {DATA2 + i: v for i, v in zip(range(0, data, 4), struct.unpack('<%dI' % (data // 4), d))}
random.seed(1); f32 = lambda v: fl(bt(v)); F = libm.fmaf
n = 300
a = array.array('f', (random.uniform(-5, 5) for _ in range(n))); b = array.array('f', (random.uniform(-5, 5) for _ in range(n))); c = array.array('f', (random.uniform(-5, 5) for _ in range(n)))
x, y, z = pg.ingresso(0), pg.ingresso(1), pg.ingresso(2)
casi = [(x + y, lambda p, q, r: F(p, 1.0, q)), (x - y, lambda p, q, r: F(q, -1.0, p)), (x * y, lambda p, q, r: F(p, q, 0.0)),
        (2.0 * x * x + y - 1.5, lambda p, q, r: F(f32(1.5), -1.0, F(F(F(p, 2.0, 0.0), p, 0.0), 1.0, q))),
        (pg.fma(x, y, z) * z, lambda p, q, r: F(F(p, q, r), r, 0.0)), (-x + y, lambda p, q, r: F(F(p, -1.0, 0.0), 1.0, q))]
for k, (e, g) in enumerate(casi):
    nin = len(pg._ingressi(e, set())); v = [a, b, c][:nin]; job = pg.lavoro_mappa(e, *v); h, w, mem = apri(job)
    for i in (0, 1, 127, 128, 255, 299):
        simula(w, i % 128, i // 128, mem)
        got, want = mem[DATA2 + h[10] + 4 * i], bt(g(a[i], b[i], c[i]))
        assert got == want, (k, i, hex(got), hex(want))
for righe, K, N in ((3, 5, 7), (4, 8, 33), (2, 1, 1), (5, 16, 64), (17, 9, 130), (8, 6, 300)):
    A = array.array('f', (random.uniform(-2, 2) for _ in range(righe * K))); B = array.array('f', (random.uniform(-2, 2) for _ in range(K * N)))
    job, N2 = pg.lavoro_matmul(A, B, righe, K, N); h, w, mem = apri(job)
    for t in range((N2 // 4) * h[0]):                     # tutti i thread di tutti i gruppi
        cx = t % h[0]; resto = t // h[0]; simula(w, resto % 32, cx, mem, ctay=resto // 32)
    for r in range(righe):
        for col in range(N):
            s = 0.0
            for k in range(K): s = F(A[r * K + k], B[k * N + col], s)
            assert mem[DATA2 + h[10] + 4 * (r * N2 + col)] == bt(s), (righe, K, N, r, col)
    for i in range(0, h[10] // 4):   # ingressi non toccati
        assert struct.pack('<I', mem[DATA2 + 4 * i]) == job[128 + h[7] + 4 * i:128 + h[7] + 4 * i + 4]
for cattivo in (lambda: pg.lavoro_mappa(x + y, a), lambda: pg.lavoro_mappa(x + y, a, b[:5]), lambda: pg.lavoro_matmul(a, b, 3, 5, 7)):
    try: cattivo(); raise SystemExit('doveva fallire')
    except (pg.ErroreGpu, AssertionError): pass
print('prove sulla CPU: tutte superate')
