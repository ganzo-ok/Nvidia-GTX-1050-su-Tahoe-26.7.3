#!/usr/bin/env python3
"""Clock effettivo dal lavoro clk_*.pjob: python3 -I verifica_clk_01.py <uscita.bin> <lancia.txt> <giri>"""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pjob_01 import libm, bt, fl
b = open(sys.argv[1], 'rb').read(); ns = int(re.search(r'media (\d+)', open(sys.argv[2]).read()).group(1)); giri = int(sys.argv[3])
x = fl(bt(0.3)); c = fl(bt(3.9))
for _ in range(giri * 16): x = libm.fmaf(libm.fmaf(x, -x, x), c, 0.0)
r = struct.unpack('<32I', b[:128]); d = struct.unpack('<32I', b[0x400:0x480])
print('risultati giusti', sum(v == bt(x) for v in r), 'su 32; cicli min', min(d), 'max', max(d))
print('ns %d; frequenza stimata %.1f MHz (cicli massimi / tempo tra i semafori)' % (ns, max(d) / ns * 1000))
print('cicli per giro (32 FFMA dipendenti) %.2f' % (max(d) / giri))
