#!/usr/bin/env python3
"""Test 47: errori VOLUTI con lavori v4 (confermati dall'utente). sudo python3 -I prova_errori_01.py --scrive-fuori | --ciclo
Stampa ATTESO se la libreria riceve l'errore previsto e segna le zone come perse."""
import os, sys, time
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_09 as pg
from pascalgpu_05 import Lavoro4
from pjob_06 import S, EXIT, assembla, mov32i, st, bra, salto, pad3
modo = sys.argv[1] if len(sys.argv) > 1 else ''
if modo == '--scrive-fuori':          # scrive a VA 0x40000000, fuori da ogni tabella della VMM dei programmi
    prog = assembla([(mov32i(4, 0x40000000), S()), (mov32i(5, 0), S()), (mov32i(6, 1), S()), (st(4, 6), S()), (EXIT, S())]); tmo = 2000; atteso = 'errore della GPU'
elif modo == '--ciclo':               # salto su se stesso, limite 1000 ms
    seq = [(mov32i(4, 0), S())]; pad3(seq); i = len(seq); seq.append((bra(salto(seq, i, i)), S())); prog = assembla(seq); tmo = 1000; atteso = 'tempo scaduto'
else: print('modo sconosciuto'); sys.exit(2)
with pg.Gpu() as g:
    M = g.carica([1.0] * 16, 4, 4); gen = g.gen; t = time.time()
    try:
        g._v4(Lavoro4(prog, 0, 0, 0, 0, (1, 1, 1), (32, 1, 1), 16, tmo)); print('NESSUN ERRORE (inatteso)'); sys.exit(1)
    except pg.ErroreGpu as e:
        t = time.time() - t; print('errore ricevuto dopo %.0f ms: %s' % (t * 1e3, e))
        persa = g.gen != gen and g.libero == []
        try: g.leggi(M); usata = True
        except pg.ErroreGpu as e2: usata = False; print('matrice di prima rifiutata: %s' % e2)
        ok = atteso in str(e) and persa and not usata
        print('ATTESO' if ok else 'NON COME PREVISTO'); sys.exit(0 if ok else 1)
