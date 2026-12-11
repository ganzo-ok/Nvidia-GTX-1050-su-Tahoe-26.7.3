#!/usr/bin/env python3
"""Senza GPU: i lavori della rev. 03 devono essere identici byte per byte a quelli della rev. 02; misura dei tempi."""
import array, os, random, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_02 as p2, pascalgpu_03 as p3
random.seed(3); cas = lambda n: array.array('f', (random.uniform(-2, 2) for _ in range(n)))
for m, k, n in ((1, 1, 1), (3, 5, 7), (17, 9, 130), (8, 6, 300), (64, 64, 64), (200, 300, 100), (257, 33, 512)):
    A, B = cas(m * k), cas(k * n); j2, N2 = p2.lavoro_matmul(A, B, m, k, n); w, M = p3.lavoro_matmul(A, B, m, k, n)
    assert N2 == M and w.firma().bytes() == j2, (m, k, n)
    f = cas(m * N2); atteso = b''.join(f[r * N2:r * N2 + n].tobytes() for r in range(m)); assert p3.compatta(f, m, n, N2).tobytes() == atteso
    assert p3.lavoro_matmul(list(A), list(B), m, k, n)[0].firma().bytes() == j2
for n in (1, 127, 128, 1000, 5000):
    a, b = cas(n), cas(n); x, y = p3.ingresso(0), p3.ingresso(1); e = 2.0 * x * x + y - 1.5
    assert p3.lavoro_mappa(e, a, b).firma().bytes() == p2.lavoro_mappa(e, a, b), n
x, y = p3.ingresso(0), p3.ingresso(1); a = cas(10)
for c in (lambda: p3.lavoro_mappa(x + y, a, a[:5]), lambda: p3.lavoro_matmul(a, a, 3, 5, 7), lambda: p3.lavoro_matmul([], [], 0, 1, 1)):
    try: c(); raise SystemExit('doveva fallire')
    except p3.ErroreGpu: pass
A = cas(2048 * 2048)
t = time.time(); p2.lavoro_matmul(A, A, 2048, 2048, 2048); t2 = time.time() - t
t = time.time(); w, _ = p3.lavoro_matmul(A, A, 2048, 2048, 2048); ta = time.time() - t; t = time.time(); w.firma(); tb = time.time() - t
print('2048: rev. 02 %.0f ms; rev. 03 %.0f ms + SHA %.0f ms' % (t2 * 1e3, ta * 1e3, tb * 1e3)); print('lavori identici: tutto giusto')
