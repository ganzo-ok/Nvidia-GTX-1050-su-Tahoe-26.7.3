#!/usr/bin/env python3
"""Test 43: altre funzioni (pascalgpu rev. 07, kext 0.29.0). sudo python3 -I prova_gpu_08.py
Bit per bit: min, max, abs, riduzioni (stesso ordine del riferimento C). Misurati (non bit per bit): divisione, radice, exp2, log2."""
import array, ctypes, math, os, struct, sys, time
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_07 as pg
R = ctypes.CDLL(os.path.join(D, 'out_03/librif2.dylib')); acc = ctypes.CDLL('/System/Library/Frameworks/Accelerate.framework/Accelerate')
P = lambda a: (ctypes.c_float * len(a)).from_buffer(a); L = ctypes.c_long
R.rif_casuali.argtypes = [ctypes.c_void_p, L, ctypes.c_uint64, ctypes.c_int, ctypes.c_int, ctypes.c_int]
R.rif_riduzione.restype = ctypes.c_float; R.rif_riduzione.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p, L, L]
acc.cblas_sdot.restype = ctypes.c_float
tutto = True; ms = lambda t: '%.2f ms' % (t * 1e3)
def esito(nome, ok, extra=''):
    global tutto; tutto = tutto and ok; print('%-44s %s  %s' % (nome, 'GIUSTO' if ok else 'SBAGLIATO', extra), flush=True)
def nota(nome, extra): print('%-44s %s  %s' % (nome, 'MISURA', extra), flush=True)
def cas(n, seme, e0, e1, segno=1):
    v = array.array('f', bytes(4 * n)); R.rif_casuali(P(v), n, seme, e0, e1, segno); return v
def vuoto(n): return array.array('f', bytes(4 * n))
def ulp(g, r):
    u, m, w = L(), ctypes.c_int64(), L(); R.rif_ulp(P(g), P(r), len(g), ctypes.byref(u), ctypes.byref(m), ctypes.byref(w)); return u.value, m.value, w.value
x, y = pg.ingresso(0), pg.ingresso(1); N = 4000000
with pg.Gpu() as g:
    a, b = cas(N, 1, -20, 20), cas(N, 2, -20, 20)
    mn, mx, ab = vuoto(N), vuoto(N), vuoto(N); R.rif_minmaxabs(P(a), P(b), P(mn), P(mx), P(ab), N)
    esito('minimo(x, y), 4 M', g.mappa(pg.minimo(x, y), a, b).tobytes() == mn.tobytes())
    esito('massimo(x, y), 4 M', g.mappa(pg.massimo(x, y), a, b).tobytes() == mx.tobytes())
    esito('assoluto(y - x), 4 M', g.mappa(pg.assoluto(y - x), a, b).tobytes() == ab.tobytes())
    for nome, e, ref, va in (('x / y', x / y, lambda r: R.rif_div(P(a), P(b), P(r), N), (a, b)),
                             ('radice(x), x > 0', pg.radice(x), lambda r: R.rif_sqrt(P(pa), P(r), N), None),
                             ('exp2(x), x in [-8, 8)', pg.exp2(x), lambda r: R.rif_exp2(P(ea), P(r), N), None),
                             ('log2(x), x > 0', pg.log2(x), lambda r: R.rif_log2(P(pa), P(r), N), None)):
        if va is None:
            pa = cas(N, 3, -40, 40, 0); ea = array.array('f', (v * 8.0 if abs(v) < 1 else 0.5 for v in cas(N, 4, -12, 0)))
            va = (ea,) if 'exp2' in nome else (pa,)
        t = time.time(); r = g.mappa(e, *va); t = time.time() - t; w = vuoto(N); ref(w); u, m, k = ulp(r, w)
        nota(nome + ', 4 M', 'identici %.4f%%, errore massimo %d ulp%s; %s' % (100.0 * u / N, m, (' (x=%r y=%r gpu=%r cpu=%r)' % (va[0][k], va[1][k] if len(va) > 1 else '', r[k], w[k])) if k >= 0 else '', ms(t)))
    sp = [0.0, -0.0, 1.0, -1.0, math.inf, -math.inf, math.nan, 1e-40, -1e-40, 3e38, 1e-38, 2.0]
    sa = array.array('f', [p for p in sp for q in sp]); sb = array.array('f', [q for p in sp for q in sp])
    r = g.mappa(x / y, sa, sb); w = vuoto(len(sa)); R.rif_div(P(sa), P(sb), P(w), len(sa))
    diversi = ['%r/%r: gpu %r cpu %r' % (sa[i], sb[i], r[i], w[i]) for i in range(len(sa)) if struct.pack('f', r[i]) != struct.pack('f', w[i]) and not (r[i] != r[i] and w[i] != w[i])]
    nota('x / y casi speciali (144)', 'diversi %d' % len(diversi)); [print('      ' + d) for d in diversi]
    s1 = array.array('f', sp); r = g.mappa(pg.radice(x), s1); w = vuoto(len(s1)); R.rif_sqrt(P(s1), P(w), len(s1))
    diversi = ['sqrt(%r): gpu %r cpu %r' % (s1[i], r[i], w[i]) for i in range(len(s1)) if struct.pack('f', r[i]) != struct.pack('f', w[i]) and not (r[i] != r[i] and w[i] != w[i])]
    nota('radice casi speciali (12)', 'diversi %d' % len(diversi)); [print('      ' + d) for d in diversi]
    for n in (1000, 1000000, 8000000):
        u, v = cas(n, 10 + n, -3, 3), cas(n, 20 + n, -3, 3)
        for op, nome, fun, rif_acc in ((0, 'somma', lambda: g.somma(u), lambda: (lambda o: (acc.vDSP_sve(P(u), L(1), ctypes.byref(o), L(n)), o.value)[1])(ctypes.c_float())),
                                       (1, 'punto', lambda: g.punto(u, v), lambda: acc.cblas_sdot(n, P(u), 1, P(v), 1)),
                                       (2, 'massimo', lambda: g.massimo_di(u), lambda: (lambda o: (acc.vDSP_maxv(P(u), L(1), ctypes.byref(o), L(n)), o.value)[1])(ctypes.c_float())),
                                       (3, 'minimo', lambda: g.minimo_di(u), lambda: (lambda o: (acc.vDSP_minv(P(u), L(1), ctypes.byref(o), L(n)), o.value)[1])(ctypes.c_float()))):
            if op == 1 and n == 8000000: continue
            t = time.time(); r = fun(); t = time.time() - t; want = R.rif_riduzione(op, P(u), P(v), n, pg.T)
            tc = time.time(); ra = rif_acc(); tc = time.time() - tc
            esito('%s, %d elementi' % (nome, n), struct.pack('f', r) == struct.pack('f', want),
                  'GPU %r (%s in tutto, GPU %s); Accelerate %r (%s)' % (r, ms(t), ms(g.ns / 1e9), ra, ms(tc)))
    print('stato', g.stato())
print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
