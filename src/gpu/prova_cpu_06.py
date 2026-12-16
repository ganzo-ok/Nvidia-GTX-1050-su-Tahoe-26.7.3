#!/usr/bin/env python3
"""Senza GPU: libreria rev. 06 con un kext finto che applica le regole dei lavori v4 ed esegue i programmi nel simulatore."""
import array, collections, hashlib, os, random, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_06 as pg
from pjob_04 import simula, libm, bt, fl, DATA2
F = libm.fmaf
class Finta(pg.Gpu):
    def __enter__(s):
        s.gen = getattr(s, 'gen', 0) + 1; s.libero = [(0, pg.ZONA)]; s.tenute = []; s.mem = collections.defaultdict(int); s.lavori = 0; return s
    def __exit__(s, *a): pass
    def _kext(s, w, f):
        j = w.bytes(); h = struct.unpack_from('<14I', j, 48); gx, gy, gz, bx, by, bz, regs, code, data, init, oo, ol, par, tmo = h
        ioff, flags = struct.unpack_from('<2I', j, 104)
        assert j[4] == 4 and flags == 1 and ioff % 4096 == 0 and init % 4096 == 0 and ioff + init <= data == pg.ZONA and oo + ol <= data
        assert hashlib.sha256(j[:16] + bytes(32) + j[48:128 + code]).digest() == j[16:48]
        for i, v in enumerate(struct.unpack_from('<%dI' % (init // 4), j, 128 + code)): s.mem[DATA2 + ioff + 4 * i] = v
        w_ = struct.unpack_from('<%dQ' % (code // 8), j, 128)
        for cz in range(gz):
            for cy in range(gy):
                for cx in range(gx):
                    for t in range(bx): simula(w_, t, cx, s.mem, ctay=cy)
        for i in range(ol // 4): struct.pack_into('<I', f, 4 * i, s.mem[DATA2 + oo + 4 * i])
        s.lavori += 1; return 0, [1000, 0, s.lavori, 0], ol
random.seed(5); cas = lambda n: array.array('f', (random.uniform(-2, 2) for _ in range(n)))
def rif(A, B, m, k, n):
    r = array.array('f', bytes(4 * m * n))
    for i in range(m):
        for c in range(n):
            x = 0.0
            for q in range(k): x = F(A[i * k + q], B[q * n + c], x)
            r[i * n + c] = x
    return r
with Finta() as g:
    a, b, e = cas(5 * 9), cas(9 * 130), cas(130 * 3)
    A = g.carica(a, 5, 9); B = g.carica(b, 9, 130)
    assert g.leggi(A).tobytes() == a.tobytes() and g.leggi(B).tobytes() == b.tobytes()
    C = g.matmul(A, B, tieni=True); c = g.leggi(C); assert c.tobytes() == rif(a, b, 5, 9, 130).tobytes(), 'A·B'
    D = g.matmul(C, e, colonne=3, tieni=True); assert g.leggi(D).tobytes() == rif(c, e, 5, 130, 3).tobytes(), 'catena C·E'
    assert g.matmul(a, B, 5, 9, 130).tobytes() == c.tobytes(), 'array · matrice'
    n0 = g.lavori; C2 = g.matmul(A, B, tieni=True); assert g.lavori == n0 + 1 and g.leggi(C2).tobytes() == c.tobytes(), 'trasposta tenuta: un solo lavoro'
    g.libera(C2)
    assert g.matmul(A, b, colonne=130).tobytes() == c.tobytes(), 'matrice · array'
    liberi = list(g.libero); X = g.carica(cas(16), 4, 4); g.libera(X); assert g.libero == liberi, 'libera'
    # memoria piena: le trasposte tenute si liberano da sole
    assert A.T and C.T and len(g.tenute) == 2, 'trasposte tenute'
    G = []
    try:
        while True: G.append(g.nuova(256, 256))
    except pg.ErroreGpu: pass
    assert A.T is None and C.T is None and not g.tenute and len(G) > 200, ('trasposte lasciate', len(G))
    for m in G: g.libera(m)
    for m in (A, B, C, D): g.libera(m)
    assert g.libero == [(0, pg.ZONA)], g.libero
    for cattivo in (lambda: g.leggi(A), lambda: g.matmul(cas(6), cas(6), 2, 3, 3, tieni=True) and g.matmul(g.carica(cas(6), 2, 3), g.carica(cas(6), 2, 3))):
        try: cattivo(); raise SystemExit('doveva fallire')
        except pg.ErroreGpu: pass
    print('lavori nel kext finto:', g.lavori)
print('prove sulla CPU (rev. 06): tutte superate')
