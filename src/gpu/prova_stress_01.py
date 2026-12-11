#!/usr/bin/env python3
"""Test 46: prove di resistenza (pascalgpu_09, kext 0.29.0). sudo python3 -I prova_stress_01.py MODO
  --piccoli N      N lavori piccoli di fila (mappa da 1000 elementi), ognuno controllato
  --carico S       S secondi di prodotti 2048 con A e B nella GPU, tutti uguali al primo e al riferimento C; temperatura
  --tieni S        resta collegato S secondi lanciando lavori (per la prova di contemporaneita')
  --prova-apri     prova a collegarsi: stampa COLLEGATO o OCCUPATO"""
import array, ctypes, os, random, re, subprocess, sys, time
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_09 as pg
rif = ctypes.CDLL(os.path.join(D, 'out_01/librif.dylib')); P = lambda a: (ctypes.c_float * len(a)).from_buffer(a)
random.seed(46); cas = lambda n: array.array('f', (random.uniform(-2, 2) for _ in range(n)))
def temp():
    t = subprocess.run(['ioreg', '-w0', '-rc', 'PascalPost'], capture_output=True, text=True).stdout
    m = re.search(r'"PS-job-temp-after" = (\d+)', t); return int(m.group(1)) if m else -1
modo = sys.argv[1] if len(sys.argv) > 1 else ''
if modo == '--prova-apri':
    try:
        with pg.Gpu() as g: print('COLLEGATO', g.stato())
    except pg.ErroreGpu as e: print('OCCUPATO' if 'occupato' in str(e) else 'ERRORE', '-', e)
    sys.exit(0)
x, y = pg.ingresso(0), pg.ingresso(1)
with pg.Gpu() as g:
    if modo == '--piccoli':
        n = int(sys.argv[2]); a, b = cas(1000), cas(1000); w = array.array('f', bytes(4000)); rif.rif_poli(P(a), P(b), P(w), 1000)
        e = 2.0 * x * x + y - 1.5; t0 = time.time(); bad = 0
        for i in range(n):
            if g.mappa(e, a, b).tobytes() != w.tobytes(): bad += 1
        t = time.time() - t0
        print('lavori piccoli: %d, sbagliati %d, %.2f ms l\'uno, temperatura %d C; stato %s' % (n, bad, t / n * 1e3, temp(), g.stato()))
        print('TUTTO GIUSTO' if bad == 0 else 'CI SONO ERRORI'); sys.exit(0 if bad == 0 else 1)
    if modo == '--carico':
        S = float(sys.argv[2]); n = 2048; a, b = cas(n * n), cas(n * n)
        w = array.array('f', bytes(4 * n * n)); t = time.time(); rif.rif_matmul(P(a), P(b), P(w), n, n, n); print('riferimento C: %.1f s' % (time.time() - t), flush=True)
        A, B = g.carica(a, n, n), g.carica(b, n, n); primo = g.matmul(A, B).tobytes(); ok = primo == w.tobytes()
        print('primo prodotto uguale al riferimento: %s; temperatura %d C' % (ok, temp()), flush=True)
        t0 = time.time(); k = 0; diversi = 0; tmax = 0; gmax = 0
        while time.time() - t0 < S:
            if g.matmul(A, B).tobytes() != primo: diversi += 1
            k += 1; gmax = max(gmax, g.ns)
            if k % 20 == 0:
                tc = temp(); tmax = max(tmax, tc); print('  %5.1f s: %d prodotti, diversi %d, temperatura %d C, GPU %.1f ms' % (time.time() - t0, k, diversi, tc, g.ns / 1e6), flush=True)
        tc = temp(); tmax = max(tmax, tc)
        print('carico: %d prodotti 2048 in %.0f s, diversi dal primo %d, temperatura massima letta %d C, GPU piu lenta %.1f ms; stato %s' % (k, time.time() - t0, diversi, tmax, gmax / 1e6, g.stato()))
        g.libera(A); g.libera(B); fine = ok and diversi == 0
        print('TUTTO GIUSTO' if fine else 'CI SONO ERRORI'); sys.exit(0 if fine else 1)
    if modo == '--tieni':
        S = float(sys.argv[2]); a, b = cas(100000), cas(100000); t0 = time.time(); k = 0; ref = g.mappa(x * y + 1.0, a, b).tobytes(); bad = 0
        while time.time() - t0 < S:
            bad += g.mappa(x * y + 1.0, a, b).tobytes() != ref; k += 1
        print('tenuto %.0f s: %d lavori, diversi %d' % (S, k, bad)); print('TUTTO GIUSTO' if bad == 0 else 'CI SONO ERRORI'); sys.exit(0 if bad == 0 else 1)
print('modo sconosciuto'); sys.exit(2)
