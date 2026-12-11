#!/usr/bin/env python3
"""Prove della libreria sulla GPU (Test 40): sudo python3 -I prova_gpu_04.py. Confronto bit a bit con la CPU; tempi a confronto."""
import array, ctypes, os, random, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_04 as pg
rif = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out_01/librif.dylib'))
acc = ctypes.CDLL('/System/Library/Frameworks/Accelerate.framework/Accelerate')
P = lambda a: (ctypes.c_float * len(a)).from_buffer(a)
random.seed(7); casuali = lambda n: array.array('f', (random.uniform(-2, 2) for _ in range(n)))
fasi = lambda g: ' [' + ', '.join('%s %.1f' % (k, v * 1e3) for k, v in g.tempi.items()) + ' ms]'
ms = lambda t: '%.2f ms' % (t * 1e3); tutto = True
def esito(nome, ok, extra=''):
    global tutto; tutto = tutto and ok; print('%-34s %s  %s' % (nome, 'GIUSTO' if ok else 'SBAGLIATO', extra), flush=True)
x, y = pg.ingresso(0), pg.ingresso(1)
with pg.Gpu() as g:
    for n in (1000, 100000, 4000000):
        a, b = casuali(n), casuali(n); w = array.array('f', bytes(4 * n)); rif.rif_poli(P(a), P(b), P(w), n)
        t = time.time(); r = g.mappa(2.0 * x * x + y - 1.5, a, b); t = time.time() - t
        esito('mappa 2x^2+y-1.5, %d elementi' % n, r.tobytes() == w.tobytes(), 'GPU %s, in tutto %s' % (ms(g.ns / 1e9), ms(t)) + fasi(g))
    for m, k, n in ((3, 5, 7), (64, 64, 64), (200, 300, 100), (512, 512, 512), (1024, 1024, 1024), (1001, 777, 900), (2048, 2048, 2048), (1024, 1024, 1024), (2048, 2048, 2048)):
        A, B = casuali(m * k), casuali(k * n); w = array.array('f', bytes(4 * m * n)); rif.rif_matmul(P(A), P(B), P(w), m, k, n)
        t = time.time(); r = g.matmul(A, B, m, k, n); t = time.time() - t
        v = array.array('f', bytes(4 * m * n)); tc = time.time()
        acc.cblas_sgemm(101, 111, 111, m, n, k, ctypes.c_float(1), P(A), k, P(B), n, ctypes.c_float(0), P(v), n); tc = time.time() - tc
        esito('matmul %dx%dx%d' % (m, k, n), r.tobytes() == w.tobytes(),
              'GPU %s (%.1f GFLOP/s), in tutto %s; CPU Accelerate %s (%.1f GFLOP/s)' % (ms(g.ns / 1e9), 2.0 * m * n * k / g.ns, ms(t), ms(tc), 2e-9 * m * n * k / tc) + fasi(g))
    print('stato', g.stato())
print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
