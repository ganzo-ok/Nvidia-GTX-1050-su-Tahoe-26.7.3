#!/usr/bin/env python3
"""Test 42: kext 0.29.0 (BAR1 mappata una volta) e libreria rev. 06 (trasposte tenute). sudo python3 -I prova_gpu_07.py [--segna | --controlla]
--segna: riempie tutta la zona dati (64 MiB) con un disegno; --controlla: rilegge tutta la zona e vuole solo zeri."""
import array, ctypes, os, random, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_06 as pg
rif = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out_01/librif.dylib'))
acc = ctypes.CDLL('/System/Library/Frameworks/Accelerate.framework/Accelerate')
P = lambda a: (ctypes.c_float * len(a)).from_buffer(a)
random.seed(41); casuali = lambda n: array.array('f', (random.uniform(-2, 2) for _ in range(n)))
ms = lambda t: '%.2f ms' % (t * 1e3); tutto = True
def esito(nome, ok, extra=''):
    global tutto; tutto = tutto and ok; print('%-40s %s  %s' % (nome, 'GIUSTO' if ok else 'SBAGLIATO', extra), flush=True)
def kext_tempi():
    t = subprocess.run(['ioreg', '-w0', '-rc', 'PascalPost'], capture_output=True, text=True).stdout
    return ' '.join('%s=%s' % (k, v) for k, v in re.findall(r'"PS-job-(map-kept|map-us|setup-us|wait-us|total-us|in-us|out-us)" = (\d+)', t))
def prodotto(A, B, m, k, n):
    w = array.array('f', bytes(4 * m * n)); rif.rif_matmul(P(A), P(B), P(w), m, k, n); return w
def cpu(A, B, m, k, n):
    v = array.array('f', bytes(4 * m * n)); t = time.time()
    acc.cblas_sgemm(101, 111, 111, m, n, k, ctypes.c_float(1), P(A), k, P(B), n, ctypes.c_float(0), P(v), n); return time.time() - t
with pg.Gpu() as g:
    if '--segna' in sys.argv or '--controlla' in sys.argv:
        M = g.nuova(4096, 4096)                       # tutta la zona: 4096 x 4096 x 4 = 64 MiB
        assert M.off == 0 and M.Mp * M.Np * 4 == pg.ZONA
        if '--segna' in sys.argv:
            d = array.array('f', (float(i % 1000 + 1) for i in range(4096 * 4096)))
            g._scrivi(0, lambda x: pg._l.prep_righe(pg._ind(d), x, 4096, 4096, 4096, 4096), pg.ZONA)
            esito('zona segnata e riletta (64 MiB)', g.leggi(M).tobytes() == d.tobytes())
        else:
            r = g.leggi(M); esito('zona dati tutta a zero (64 MiB)', r.tobytes() == bytes(pg.ZONA))
        print('stato', g.stato()); print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
    t = time.time(); x = g.nuova(1, 1); g._scrivi(x.off, lambda d: None, 4096); t = time.time() - t; g.libera(x)
    print('lavoro minimo (carica 4 KiB): %s; kext: %s' % (ms(t), kext_tempi()))
    t = time.time(); x = g.nuova(1, 1); g.leggi(x); t = time.time() - t; g.libera(x)
    print('lavoro minimo (legge 512 byte): %s; kext: %s' % (ms(t), kext_tempi()))
    for n in (5, 1000, 1024, 2048):
        a, b = casuali(n * n), casuali(n * n); want = prodotto(a, b, n, n, n)
        t = time.time(); A = g.carica(a, n, n); B = g.carica(b, n, n); tc = time.time() - t
        t = time.time(); r = g.matmul(A, B); t = time.time() - t
        esito('%d: A, B nella GPU, risultato letto' % n, r.tobytes() == want.tobytes(),
              'carica %s; prodotto %s (GPU %s); CPU %s; kext: %s' % (ms(tc), ms(t), ms(g.ns / 1e9), ms(cpu(a, b, n, n, n)), kext_tempi()))
        t = time.time(); r = g.matmul(A, B); t = time.time() - t
        esito('%d: di nuovo, trasposta di A tenuta' % n, r.tobytes() == want.tobytes(), 'prodotto %s (GPU %s); kext: %s' % (ms(t), ms(g.ns / 1e9), kext_tempi()))
        if n >= 1024:
            g.libera(B)                                # a 2048 ogni matrice occupa 16 MiB: A, B_i, A trasposta, risultato = 64 MiB
            ok = True; t = time.time()
            for i in range(5):
                bi = casuali(n * n); ok = ok and g.matmul(A, bi, colonne=n).tobytes() == prodotto(a, bi, n, n, n).tobytes()
            esito('%d: A nella GPU, 5 B diverse' % n, ok, 'media %s (compresi i confronti sulla CPU)' % ms((time.time() - t) / 5))
            B = g.carica(b, n, n)
            t = time.time(); C = g.matmul(A, B, tieni=True); tC = time.time() - t
            g.libera(A); g.libera(B)                   # restano C ed E: C trasposta e D stanno nei 64 MiB
            e = casuali(n * n); E = g.carica(e, n, n)
            t = time.time(); D = g.matmul(C, E, tieni=True); tD = time.time() - t; gD = g.ns; kD = kext_tempi()
            d = g.leggi(D)
            esito('%d: catena D = (A·B)·E nella GPU' % n, d.tobytes() == prodotto(want, e, n, n, n).tobytes(),
                  'A·B %s, (A·B)·E con trasposta %s (GPU %s); kext: %s' % (ms(tC), ms(tD), ms(gD / 1e9), kD))
            for m in (C, D, E): g.libera(m)
        else: g.libera(A); g.libera(B)
    esito('memoria della GPU tutta restituita', g.libero == [(0, pg.ZONA)], str(g.libero))
    x, y = pg.ingresso(0), pg.ingresso(1); a1, b1 = casuali(1000), casuali(1000); w = array.array('f', bytes(4000)); rif.rif_poli(P(a1), P(b1), P(w), 1000)
    esito('mappa (lavori v3) nella stessa sessione', g.mappa(2.0 * x * x + y - 1.5, a1, b1).tobytes() == w.tobytes())
    print('stato', g.stato())
print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
