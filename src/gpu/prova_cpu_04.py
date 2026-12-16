#!/usr/bin/env python3
"""Senza GPU: i lavori della rev. 04 differiscono dalla rev. 03 solo in versione e firma."""
import array, hashlib, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_03 as p3, pascalgpu_04 as p4
random.seed(4); cas = lambda n: array.array('f', (random.uniform(-2, 2) for _ in range(n)))
def confronta(a, b):
    a, b = a.firma(), b.firma(); x, y = a.bytes(), b.bytes(); c = b.dati - b.base
    assert x[:4] == y[:4] and x[4] == 2 and y[4] == 3 and x[5:16] == y[5:16] and x[48:] == y[48:]
    assert hashlib.sha256(y[:16] + bytes(32) + y[48:c]).digest() == y[16:48]
    assert b.firma().bytes() == y
for m, k, n in ((1, 1, 1), (3, 5, 7), (17, 9, 130), (257, 33, 512)):
    A, B = cas(m * k), cas(k * n); confronta(p3.lavoro_matmul(A, B, m, k, n)[0], p4.lavoro_matmul(A, B, m, k, n)[0])
for n in (1, 127, 5000):
    a, b = cas(n), cas(n); x, y = p3.ingresso(0), p3.ingresso(1); confronta(p3.lavoro_mappa(x * y + 1.0, a, b), p4.lavoro_mappa(x * y + 1.0, a, b))
print('lavori versione 3: tutto giusto')
