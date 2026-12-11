#!/usr/bin/env python3
"""Test 48: exp2 e log2 precisi (pascalgpu rev. 10, kext 0.29.0). sudo python3 -I prova_gpu_11.py
GIUSTO = errore massimo <= 1 ulp rispetto a exp2f/log2f del Mac su 4 M valori; casi speciali identici."""
import array, ctypes, math, os, struct, sys, time
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_10 as pg
R = ctypes.CDLL(os.path.join(D, 'out_03/librif2.dylib')); P = lambda a: (ctypes.c_float * len(a)).from_buffer(a); L = ctypes.c_long
R.rif_casuali.argtypes = [ctypes.c_void_p, L, ctypes.c_uint64, ctypes.c_int, ctypes.c_int, ctypes.c_int]
tutto = True; N = 4000000; x = pg.ingresso(0)
def esito(nome, ok, extra=''):
    global tutto; tutto = tutto and ok; print('%-40s %s  %s' % (nome, 'GIUSTO' if ok else 'SBAGLIATO', extra), flush=True)
def cas(n, seme, e0, e1, segno):
    v = array.array('f', bytes(4 * n)); R.rif_casuali(P(v), n, seme, e0, e1, segno); return v
with pg.Gpu() as g:
    prove = [('exp2, x in [-1, 1)', pg.exp2(x), R.rif_exp2, cas(N, 1, -24, 0, 1)),
             ('exp2, x in [-150, 128)', pg.exp2(x), R.rif_exp2, array.array('f', (v * 150.0 if v < 0 else v * 128.0 for v in cas(N, 2, -8, 0, 1)))),
             ('log2, x da 2^-149 a 2^128', pg.log2(x), R.rif_log2, cas(N, 3, -149, 127, 0)),
             ('log2, x vicino a 1', pg.log2(x), R.rif_log2, array.array('f', (1.0 + v for v in cas(N, 4, -24, -6, 1))))]
    for nome, e, ref, V in prove:
        t = time.time(); r = g.mappa(e, V); t = time.time() - t; w = array.array('f', bytes(4 * N)); ref(P(V), P(w), N)
        u, m, k = L(), ctypes.c_int64(), L(); R.rif_ulp(P(r), P(w), N, ctypes.byref(u), ctypes.byref(m), ctypes.byref(k))
        esito(nome + ', 4 M', m.value <= 1, 'identici %.3f%%, errore massimo %d ulp%s; %.1f ms in tutto' % (100.0 * u.value / N, m.value,
              (' (x=%r gpu=%r mac=%r)' % (V[k.value], r[k.value], w[k.value])) if k.value >= 0 else '', t * 1e3))
    sp = array.array('f', [0.0, -0.0, 1.0, -1.0, math.inf, -math.inf, math.nan, 1e-40, -1e-40, 3e38, 0.5, 2.0, 128.0, -149.0, -150.0, -126.0, 127.99, 1e-45, 4.0, 1024.0])
    for nome, e, ref in (('exp2 casi speciali', pg.exp2(x), R.rif_exp2), ('log2 casi speciali', pg.log2(x), R.rif_log2)):
        w = array.array('f', bytes(4 * len(sp))); ref(P(sp), P(w), len(sp)); r = g.mappa(e, sp)
        d = ['%r: gpu %r mac %r' % (sp[i], r[i], w[i]) for i in range(len(sp)) if struct.pack('f', r[i]) != struct.pack('f', w[i]) and not (r[i] != r[i] and w[i] != w[i])]
        esito('%s (%d)' % (nome, len(sp)), not d, '; '.join(d))
    print('stato', g.stato())
print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
