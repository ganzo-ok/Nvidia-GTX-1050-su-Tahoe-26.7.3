#!/usr/bin/env python3
"""Test 44: divisione e radice con casi speciali (pascalgpu rev. 08, kext 0.29.0). sudo python3 -I prova_gpu_09.py
GIUSTO = identico bit per bit a IEEE (C, -ffp-contract=off); i NaN contano uguali tra loro."""
import array, ctypes, math, os, struct, sys, time
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_08 as pg
R = ctypes.CDLL(os.path.join(D, 'out_03/librif2.dylib')); P = lambda a: (ctypes.c_float * len(a)).from_buffer(a); L = ctypes.c_long
R.rif_casuali.argtypes = [ctypes.c_void_p, L, ctypes.c_uint64, ctypes.c_int, ctypes.c_int, ctypes.c_int]
tutto = True; ms = lambda t: '%.2f ms' % (t * 1e3)
def esito(nome, ok, extra=''):
    global tutto; tutto = tutto and ok; print('%-46s %s  %s' % (nome, 'GIUSTO' if ok else 'SBAGLIATO', extra), flush=True)
def cas(n, seme, e0, e1, segno=1):
    v = array.array('f', bytes(4 * n)); R.rif_casuali(P(v), n, seme, e0, e1, segno); return v
def vuoto(n): return array.array('f', bytes(4 * n))
def ulp(g, r):
    u, m, w = L(), ctypes.c_int64(), L(); R.rif_ulp(P(g), P(r), len(g), ctypes.byref(u), ctypes.byref(m), ctypes.byref(w)); return u.value, m.value, w.value
def confronta(nome, r, w, va):
    u, m, k = ulp(r, w); n = len(r)
    esito(nome, u == n, 'identici %d su %d (%.4f%%), errore massimo %d ulp%s' % (u, n, 100.0 * u / n, m,
          (' es. %s gpu=%r ieee=%r' % ('/'.join(repr(v[k]) for v in va), r[k], w[k])) if k >= 0 else ''))
x, y = pg.ingresso(0), pg.ingresso(1); N = 4000000
with pg.Gpu() as g:
    for nome, e0, e1 in (('normali (2^-20..2^20)', -20, 20), ('tutto l\'intervallo (2^-140..2^127)', -140, 127)):
        a, b = cas(N, 31, e0, e1), cas(N, 32, e0, e1)
        t = time.time(); r = g.mappa(x / y, a, b); t = time.time() - t; w = vuoto(N); R.rif_div(P(a), P(b), P(w), N)
        confronta('x / y, %s, 4 M' % nome, r, w, (a, b)); print('    tempo in tutto %s' % ms(t))
        p = cas(N, 33, e0, e1, 0); r = g.mappa(pg.radice(x), p); w = vuoto(N); R.rif_sqrt(P(p), P(w), N)
        confronta('radice, %s, 4 M' % nome, r, w, (p,))
    sp = [0.0, -0.0, 1.0, -1.0, math.inf, -math.inf, math.nan, 1e-40, -1e-40, 3e38, -3e38, 1e-38, 2.0, 1e-30, 1e30, 7.0,
          2.0 ** 126, 2.0 ** -126, 3e-39, 1e-45, 2.0 ** 60, 1e20]
    sa = array.array('f', [p for p in sp for q in sp]); sb = array.array('f', [q for p in sp for q in sp])
    w = vuoto(len(sa)); R.rif_div(P(sa), P(sb), P(w), len(sa)); r = g.mappa(x / y, sa, sb)
    confronta('x / y, casi speciali (%d)' % len(sa), r, w, (sa, sb))
    for i in range(len(sa)):
        if struct.pack('f', r[i]) != struct.pack('f', w[i]) and not (r[i] != r[i] and w[i] != w[i]): print('      %r / %r: gpu %r ieee %r' % (sa[i], sb[i], r[i], w[i]))
    s1 = array.array('f', sp + [4.0, 0.5, 5e-39]); w = vuoto(len(s1)); R.rif_sqrt(P(s1), P(w), len(s1)); r = g.mappa(pg.radice(x), s1)
    confronta('radice, casi speciali (%d)' % len(s1), r, w, (s1,))
    for i in range(len(s1)):
        if struct.pack('f', r[i]) != struct.pack('f', w[i]) and not (r[i] != r[i] and w[i] != w[i]): print('      sqrt(%r): gpu %r ieee %r' % (s1[i], r[i], w[i]))
    a, b = cas(N, 41, -20, 20), cas(N, 42, -20, 20); r = g.mappa(1.0 / x + y / 3.0, a, b)
    print('%-46s %s' % ('1/x + y/3, 4 M (solo che giri)', 'GIUSTO' if len(r) == N else 'SBAGLIATO'))
    print('stato', g.stato())
print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
