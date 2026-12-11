#!/usr/bin/env python3
"""Lavori grandi (Test 36): R[i] = A[i]*2 + B[i], N thread (128 per gruppo), dati a VA 0x1000000 (versione 2).
Uso: crea_triade_01.py <N> <uscita.pjob> [tutto]   |   crea_triade_01.py --verifica <N> <uscita.bin> [tutto]
Uscita: solo R e guardia; con "tutto" anche A e B."""
import array, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pjob_02 import *
G = 4096
def prog(N):
    A, B, R = DATA2, DATA2 + 4 * N, DATA2 + 8 * N
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 7), S(wt=2)),
           (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S()), (iadd32i(4, 2, A), S()),
           (iadd32i(6, 2, B), S()), (iadd32i(8, 2, R), S()), (mov32i(5, 0), S()),
           (mov32i(7, 0), S()), (mov32i(9, 0), S()), (mov32i(12, bt(2.0)), S()),
           (ld(10, 4), S(wr=0)), (ld(11, 6), S(wr=1)), (ffma(13, 10, 12, 11), S(wt=3)), (st(8, 13), S()), (EXIT, S())]
    return assembla(seq)
def dati(N):
    a = array.array('f', (float(i % 4096) for i in range(N))); b = array.array('f', (float(i % 977) for i in range(N)))
    return a.tobytes(), b.tobytes()
def attesi(N): return array.array('f', (float((i % 4096) * 2 + i % 977) for i in range(N))).tobytes()
DEAD = b'\xef\xbe\xad\xde'
if sys.argv[1] == '--verifica':
    N = int(sys.argv[2]); r = open(sys.argv[3], 'rb').read(); tutto = len(sys.argv) > 4
    a, b = dati(N); base = 8 * N if tutto else 0
    ok_in = not tutto or r[:8 * N] == a + b
    R = r[base:base + 4 * N]; g = r[base + 4 * N:]; e = attesi(N)
    bad = 0 if R == e else sum(R[4 * i:4 * i + 4] != e[4 * i:4 * i + 4] for i in range(N))
    print('risultati giusti %d su %d; ingressi %s; guardia %s' % (N - bad, N, 'intatti' if ok_in else 'CAMBIATI', 'intatta' if g == DEAD * (G // 4) else 'CAMBIATA'))
    sys.exit(0 if not bad and ok_in and g == DEAD * (G // 4) else 1)
N = int(sys.argv[1]); tutto = len(sys.argv) > 3
assert N % 128 == 0 and N // 128 <= 65535 and 12 * N + G <= 0x4000000
w = prog(N); a, b = dati(N)
for i in (0, 1, 127, 128, N // 2 + 5, N - 1):
    m = {DATA2 + 4 * i: bt(float(i % 4096)), DATA2 + 4 * N + 4 * i: bt(float(i % 977))}
    simula(w, i % 128, i // 128, m); assert m[DATA2 + 8 * N + 4 * i] == bt(float((i % 4096) * 2 + i % 977))
init = a + b + DEAD * ((4 * N + G) // 4)
off, ln = (0, 12 * N + G) if tutto else (8 * N, 4 * N + G)
scrivi(sys.argv[2], w, len(init), init, off, ln, (N // 128, 1, 1), (128, 1, 1), ver=2)
