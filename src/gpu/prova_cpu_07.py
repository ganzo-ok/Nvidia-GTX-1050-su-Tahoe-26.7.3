#!/usr/bin/env python3
"""Senza GPU: nuove funzioni della rev. 07 nel simulatore (MUFU simulato col valore float32 esatto: si verificano flusso e
registri, NON la precisione della GPU)."""
import array, math, os, random, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_07 as pg
from pjob_05 import simula, libm, fl, bt, DATA2
F = libm.fmaf; f32 = lambda v: fl(bt(v))
def apri(w):
    j = w.firma().bytes(); h = struct.unpack_from('<14I', j, 48); gx, gy, gz, bx, by, bz, regs, code, data, init, oo, ol, par, tmo = h
    prog = struct.unpack('<%dQ' % (code // 8), j[128:128 + code]); d = bytearray(j[128 + code:128 + code + init]) + bytearray(data - init)
    return h, prog, {DATA2 + i: v for i, v in zip(range(0, data, 4), struct.unpack('<%dI' % (data // 4), d))}
random.seed(7); n = 300
a = array.array('f', (random.uniform(0.1, 5) for _ in range(n))); b = array.array('f', (random.uniform(-5, 5) for _ in range(n)))
x, y = pg.ingresso(0), pg.ingresso(1)
def div(p, q):
    r0 = f32(1.0 / q); e0 = F(q, -r0, 1.0); r1 = F(e0, r0, r0); q0 = F(p, r1, 0.0); e1 = F(q0, -q, p); return F(e1, r1, q0)
casi = [(x / y, lambda p, q: div(p, q)), (pg.radice(x), lambda p, q: f32(p ** 0.5)), (pg.minimo(x, y), lambda p, q: min(p, q)),
        (pg.massimo(x, y), lambda p, q: max(p, q)), (pg.assoluto(y - x), lambda p, q: abs(F(p, -1.0, q))), (pg.log2(x), lambda p, q: f32(math.log2(p))),
        (pg.exp2(x - 3.0), lambda p, q: f32(2.0 ** F(3.0, -1.0, p))), (1.0 / x + pg.massimo(y, 0.0) * 2.0, lambda p, q: F(F(max(q, 0.0), 2.0, 0.0), 1.0, div(1.0, p)))]
for k, (e, g) in enumerate(casi):
    v = [a, b][:len(pg._ingressi(e, set()))]
    w = pg._p4.lavoro_mappa(e, *v); h, prog, mem = apri(w)
    for i in (0, 1, 127, 128, 299):
        simula(prog, i % 128, i // 128, mem); got = mem[DATA2 + h[10] + 4 * i]; want = bt(g(a[i], b[i]))
        assert got == want, (k, i, hex(got), hex(want))
for op in ('somma', 'punto', 'max', 'min'):
    for m in (5, 16384, 40000):
        u = array.array('f', (random.uniform(-3, 3) for _ in range(m))); z = array.array('f', (random.uniform(-3, 3) for _ in range(m)))
        w = pg.lavoro_riduzione(op, u, z); h, prog, mem = apri(w)
        for t in range(pg.T): simula(prog, t % 128, t // 128, mem)
        par = [fl(mem[DATA2 + h[10] + 4 * t]) for t in range(pg.T)]
        giri = -(-m // pg.T); pad = list(u) + [0.0 if op in ('somma', 'punto') else u[0]] * (giri * pg.T - m); pz = list(z) + [0.0] * (giri * pg.T - m)
        for t in range(0, pg.T, 997):
            acc = F(pad[t], pz[t], 0.0) if op == 'punto' else pad[t]
            for i in range(1, giri):
                q = pad[t + i * pg.T]
                acc = F(q, pz[t + i * pg.T], acc) if op == 'punto' else F(q, 1.0, acc) if op == 'somma' else (max(acc, q) if op == 'max' else min(acc, q))
            assert bt(par[t]) == bt(acc), (op, m, t)
        r = pg.finale(op, par)
        if op == 'max': assert r == max(u), op
        if op == 'min': assert r == min(u), op
        if op == 'somma': assert abs(r - math.fsum(u)) < 1e-2 * max(1, m ** 0.5), (op, r, math.fsum(u))
print('prove sulla CPU (rev. 07): tutte superate')
