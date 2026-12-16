#!/usr/bin/env python3
"""Senza GPU: exp2 e log2 della rev. 10 nel simulatore (pjob_07) contro exp2f/log2f della libreria C del Mac. Misura: identici e ulp."""
import array, ctypes, math, os, struct, sys
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_10 as pg
from pjob_07 import simula, fl, bt, DATA2
R = ctypes.CDLL(os.path.join(D, 'out_03/librif2.dylib')); P = lambda a: (ctypes.c_float * len(a)).from_buffer(a); L = ctypes.c_long
R.rif_casuali.argtypes = [ctypes.c_void_p, L, ctypes.c_uint64, ctypes.c_int, ctypes.c_int, ctypes.c_int]
def esegui(e, v):
    w = pg._p4.lavoro_mappa(e, v).firma(); j = w.bytes(); h = struct.unpack_from('<14I', j, 48); code, data, init, oo = h[7], h[8], h[9], h[10]
    prog = struct.unpack('<%dQ' % (code // 8), j[128:128 + code]); d = bytearray(j[128 + code:128 + code + init]) + bytearray(data - init)
    mem = {DATA2 + i: q for i, q in zip(range(0, data, 4), struct.unpack('<%dI' % (data // 4), d))}
    for i in range(len(v)): simula(prog, i % 128, i // 128, mem)
    return array.array('f', struct.pack('<%dI' % len(v), *[mem[DATA2 + oo + 4 * i] for i in range(len(v))]))
def misura(nome, got, want):
    u, m, k = L(), ctypes.c_int64(), L(); R.rif_ulp(P(got), P(want), len(got), ctypes.byref(u), ctypes.byref(m), ctypes.byref(k))
    print('%-34s identici %.2f%%, errore massimo %d ulp%s' % (nome, 100.0 * u.value / len(got), m.value, (' (x=%r sim=%r c=%r)' % (V[k.value], got[k.value], want[k.value])) if k.value >= 0 else ''))
    return m.value
x = pg.ingresso(0); peggio = 0; N = 3000
for nome, e0, e1, segno, f in (('exp2, x in [-1, 1)', -12, 0, 1, None), ('exp2, x in [-150, 128)', -4, 8, 1, None), ('log2, x da 2^-140 a 2^127', -140, 127, 0, None),
                               ('log2, x vicino a 1', 0, 0, 0, 'vicino')):
    V = array.array('f', bytes(4 * N))
    if f == 'vicino': V = array.array('f', (1.0 + (i - N // 2) * 2.0 ** -20 for i in range(N)))
    else: R.rif_casuali(P(V), N, 100 + e0, e0, e1 if e1 > e0 else e0 + 1, segno)
    if 'x in [-150' in nome: V = array.array('f', (max(-150.0, min(127.9, v)) for v in V))
    w = array.array('f', bytes(4 * N)); (R.rif_exp2 if nome.startswith('exp2') else R.rif_log2)(P(V), P(w), N)
    peggio = max(peggio, misura(nome, esegui(pg.exp2(x) if nome.startswith('exp2') else pg.log2(x), V), w))
sp = [0.0, -0.0, 1.0, -1.0, math.inf, -math.inf, math.nan, 1e-40, -1e-40, 3e38, 0.5, 2.0, 128.0, -149.0, -150.0, -126.0, 127.99, 1e-45]
V = array.array('f', sp)
for nome, e, ref in (('exp2 casi speciali', pg.exp2(x), R.rif_exp2), ('log2 casi speciali', pg.log2(x), R.rif_log2)):
    w = array.array('f', bytes(4 * len(V))); ref(P(V), P(w), len(V)); g = esegui(e, V)
    diversi = [(V[i], g[i], w[i]) for i in range(len(V)) if struct.pack('f', g[i]) != struct.pack('f', w[i]) and not (g[i] != g[i] and w[i] != w[i])]
    print('%-34s diversi %d %s' % (nome, len(diversi), diversi))
    peggio = max(peggio, 99 if any(abs(fl(bt(a)) - fl(bt(b))) > 1e-6 * max(1, abs(b)) or (a == a) != (b == b) for _, a, b in diversi) else 0)
print('prove sulla CPU (rev. 10): errore massimo %d ulp' % peggio)
print('SUPERATE' if peggio <= 1 else 'NON SUPERATE'); sys.exit(0 if peggio <= 1 else 1)
