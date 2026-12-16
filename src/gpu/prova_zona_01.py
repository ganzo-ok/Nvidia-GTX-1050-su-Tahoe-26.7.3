#!/usr/bin/env python3
"""Test 41: rilegge tutta la zona dati (64 MiB) e dice dove ci sono byte diversi da zero. Con --atteso N: giusto solo se tutti
i byte diversi da zero stanno nei primi N byte (lavoro v1 mt_01: N = 0x31000) e, se c'e' --confronta FILE, se coincidono col file."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_05 as pg
a = sys.argv; N = int(a[a.index('--atteso') + 1], 0) if '--atteso' in a else 0
with pg.Gpu() as g:
    M = g.nuova(4096, 4096); b = g.leggi(M).tobytes()
    nz = [i for i in range(0, len(b), 4096) if b[i:i + 4096].count(0) != 4096]
    print('pagine non a zero: %d' % len(nz), ('da 0x%x a 0x%x' % (nz[0], nz[-1] + 4096)) if nz else '')
    ok = all(p < N for p in nz) if nz else True
    if '--confronta' in a:
        f = open(a[a.index('--confronta') + 1], 'rb').read(); ok = ok and b[:len(f)] == f; print('primi %d byte uguali al file: %s' % (len(f), b[:len(f)] == f))
    print('stato', g.stato()); print('TUTTO GIUSTO' if ok else 'CI SONO ERRORI'); sys.exit(0 if ok else 1)
