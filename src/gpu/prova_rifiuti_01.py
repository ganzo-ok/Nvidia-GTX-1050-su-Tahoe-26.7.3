#!/usr/bin/env python3
"""Rifiuto dei lavori alterati (Test 40, solo con conferma): sudo python3 -I prova_rifiuti_01.py. Confronto bit a bit con la CPU; tempi a confronto."""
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
    # programma o intestazione alterati dopo la firma: rifiutati prima di arrivare alla GPU
    for nome, pos in (('codice', 130), ('intestazione (tempo massimo)', 101)):
        w = pg.lavoro_mappa(x + 1.0, casuali(1000)).firma(); w.m[pos] ^= 1; w.firma = lambda: None
        try: g._esegui(lambda: w); ok = False
        except pg.ErroreGpu as e: ok = 'firma' in str(e); print('   ', e)
        esito('rifiuta %s alterato' % nome, ok)
    a1 = casuali(1000); r = g.mappa(x + 1.0, a1)
    esito('dopo i rifiuti la sessione funziona', g.stato()[0] == 1 and max(abs(p - (v + 1.0)) for p, v in zip(r, a1)) < 1e-6)
    print('stato', g.stato())
print('TUTTO GIUSTO' if tutto else 'CI SONO ERRORI'); sys.exit(0 if tutto else 1)
