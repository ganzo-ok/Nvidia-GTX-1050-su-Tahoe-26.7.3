#!/usr/bin/env python3
"""Senza GPU: divisione e radice della rev. 09 nel simulatore (MUFU con denormali azzerati come sulla GPU) contro IEEE (C)."""
import array, ctypes, math, os, struct, sys
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_09 as pg
from pjob_06 import simula, fl, bt, DATA2
R = ctypes.CDLL(os.path.join(D, 'out_03/librif2.dylib')); P = lambda a: (ctypes.c_float * len(a)).from_buffer(a)
def esegui(e, *v):
    w = pg._p4.lavoro_mappa(e, *v).firma(); j = w.bytes(); h = struct.unpack_from('<14I', j, 48); code, data, init, oo = h[7], h[8], h[9], h[10]
    prog = struct.unpack('<%dQ' % (code // 8), j[128:128 + code]); d = bytearray(j[128 + code:128 + code + init]) + bytearray(data - init)
    mem = {DATA2 + i: q for i, q in zip(range(0, data, 4), struct.unpack('<%dI' % (data // 4), d))}
    for i in range(len(v[0])): simula(prog, i % 128, i // 128, mem)
    return [mem[DATA2 + oo + 4 * i] for i in range(len(v[0]))]
sp = [0.0, -0.0, 1.0, -1.0, math.inf, -math.inf, math.nan, 1e-40, -1e-40, 3e38, -3e38, 1e-38, 2.0, 1e-30, 1e30, 7.0, 2.0 ** 126, 2.0 ** -126, 3e-39, 1e-45, 2.0 ** 60, 1e20]
sa = array.array('f', [p for p in sp for q in sp]); sb = array.array('f', [q for p in sp for q in sp])
x, y = pg.ingresso(0), pg.ingresso(1)
w = array.array('f', bytes(4 * len(sa))); R.rif_div(P(sa), P(sb), P(w), len(sa)); got = esegui(x / y, sa, sb)
cattivi = [(sa[i], sb[i], fl(got[i]), w[i]) for i in range(len(sa)) if got[i] != bt(w[i]) and not (w[i] != w[i] and fl(got[i]) != fl(got[i]))]
print('divisione, %d casi speciali: diversi da IEEE %d' % (len(sa), len(cattivi))); [print('   %r / %r: sim %r ieee %r' % c) for c in cattivi]
s1 = array.array('f', sp + [4.0, 2.0, 0.5, 1e-45, 3e-39, 5e-39]); w = array.array('f', bytes(4 * len(s1))); R.rif_sqrt(P(s1), P(w), len(s1)); got = esegui(pg.radice(x), s1)
cattivi2 = [(s1[i], fl(got[i]), w[i]) for i in range(len(s1)) if got[i] != bt(w[i]) and not (w[i] != w[i] and fl(got[i]) != fl(got[i]))]
print('radice, %d casi speciali: diversi da IEEE %d' % (len(s1), len(cattivi2))); [print('   sqrt(%r): sim %r ieee %r' % c) for c in cattivi2]
assert not cattivi2 and not cattivi, 'casi diversi'
for e0, e1 in ((-140, -118), (-118, -96), (-30, 30)):                 # radice nella zona del Test 44 e in quella normale
    v = array.array('f', bytes(4 * 3000)); R.rif_casuali.argtypes = [ctypes.c_void_p, ctypes.c_long, ctypes.c_uint64, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    R.rif_casuali(P(v), len(v), 77 + e0, e0, e1, 0); w = array.array('f', bytes(4 * len(v))); R.rif_sqrt(P(v), P(w), len(v)); got = esegui(pg.radice(x), v)
    d = sum(1 for i in range(len(v)) if got[i] != bt(w[i])); print('radice casuale 2^%d..2^%d: diversi %d su %d' % (e0, e1, d, len(v))); assert d == 0
print('prove sulla CPU (rev. 09): tutte superate (sui casi diversi elencati: risultati denormali, da misurare sulla GPU)')
