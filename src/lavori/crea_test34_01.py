#!/usr/bin/env python3
"""Lavori del Test 34 (ANALISI_32 A). Uso: python3 -I crea_test34_01.py <cartella>"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pjob_01 import *
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
P = lambda n: os.path.join(out, n)
NA = 65536; DEAD = b'\xef\xbe\xad\xde'
x0 = lambda i: struct.unpack('<f', struct.pack('<f', (i + 1) / (NA + 1)))[0]
def logistica(prologo, r_c, r_g):            # corpo comune: x in R10, A in R4:5, R in R8:9
    pass
# --- parametri: giri, costante, base A, base R da c[0]
def prog_par():
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 5), S(wt=2)),
           (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S()), (movc(14, 8), S()),
           (movc(15, 12), S()), (iadd(4, 2, 14), S()), (iadd(8, 2, 15), S()),
           (mov32i(5, 0), S()), (mov32i(9, 0), S()), (movc(13, 0), S()),
           (movc(12, 4), S()), (ld(10, 4), S(wr=0)), (NOP, S(wt=1))]
    pad3(seq); top = len(seq)
    for _ in range(16): seq += [(ffma(11, 10, 10, 10, 1), S(6)), (ffma(10, 11, 12, 255), S(6))]
    seq += [(iadd32i(13, 13, -1), S()), (isetp_ne0(13), S())]
    i = len(seq); seq.append((bra_p0(salto(seq, i, top)), S()))
    seq += [(st(8, 10), S()), (EXIT, S())]
    return assembla(seq)
initL = b''.join(struct.pack('<f', x0(i)) for i in range(NA)) + DEAD * ((0x40000 + 0x1000) // 4)
pw = prog_par()
def par(g, c): return struct.pack('<IIII', g, bt(c), DATA, DATA + 0x40000)
for g, c in ((1, 3.9), (2, 3.7)):
    mem = {DATA + 4 * i: bt(x0(i)) for i in range(NA)}; c32 = fl(bt(c))
    for i in (0, 33, 65535):
        simula(pw, i % 32, i // 32, mem, par(g, c)); x = x0(i)
        for _ in range(16 * g): x = libm.fmaf(libm.fmaf(x, -x, x), c32, 0.0)
        assert mem[DATA + 0x40000 + 4 * i] == bt(x)
for g in (16, 256):
    scrivi(P('par_%d.pjob' % g), pw, len(initL), initL, 0x40000, 0x41000, (NA // 32, 1, 1), (32, 1, 1), params=par(g, 3.9))
# --- clock: un gruppo da 32 thread; R = x finale, D = cicli tra due letture di SR_CLOCKLO
def prog_clk(giri):
    seq = [(s2r(0, 0x21), S(wr=0)), (NOP, S(wt=1)), (shli(2, 0, 2), S()),
           (iadd32i(4, 2, DATA), S()), (iadd32i(8, 2, DATA + 0x400), S()), (mov32i(5, 0), S()),
           (mov32i(9, 0), S()), (mov32i(12, bt(3.9)), S()), (mov32i(13, giri), S()),
           (mov32i(10, bt(0.3)), S()), (s2r(16, 0x50), S(wr=0)), (NOP, S(wt=1))]
    pad3(seq); top = len(seq)
    for _ in range(16): seq += [(ffma(11, 10, 10, 10, 1), S(6)), (ffma(10, 11, 12, 255), S(6))]
    seq += [(iadd32i(13, 13, -1), S()), (isetp_ne0(13), S())]
    i = len(seq); seq.append((bra_p0(salto(seq, i, top)), S()))
    seq += [(s2r(17, 0x50), S(wr=0)), (iadd(18, 17, 16, 1), S(wt=1)), (st(4, 10), S()), (st(8, 18), S()), (EXIT, S())]
    return assembla(seq)
mem = {}; simula(prog_clk(2), 5, 0, mem); x = fl(bt(0.3))
for _ in range(32): x = libm.fmaf(libm.fmaf(x, -x, x), fl(bt(3.9)), 0.0)
assert mem[DATA + 20] == bt(x) and mem[DATA + 0x400 + 20] > 0
for g in (20000, 200000): scrivi(P('clk_%d.pjob' % g), prog_clk(g), 0x1000, DEAD * 1024, 0, 0x1000, (1, 1, 1), (32, 1, 1), regs=24)
# --- protezioni (errori voluti: non lanciare senza conferma)
def prog_w(va, lettura=False):
    seq = [(mov32i(4, va & 0xffffffff), S()), (mov32i(5, va >> 32), S()), (mov32i(2, 0x12345678), S()),
           ((ld(3, 4) if lettura else st(4, 2)), S(wr=0) if lettura else S()), (NOP, S(wt=1) if lettura else S()), (EXIT, S())]
    return assembla(seq)
base = dict(data=0x1000, init=DEAD * 1024, ooff=0, olen=0x1000, grid=(1, 1, 1), block=(1, 1, 1))
scrivi(P('ERR_scrive_fuori.pjob'), prog_w(0xE01000), **base, tmo=2000)
scrivi(P('ERR_scrive_codice.pjob'), prog_w(0x800000), **base, tmo=2000)
scrivi(P('ERR_legge_fuori.pjob'), prog_w(0x40000000, True), **base, tmo=2000)
seq = [(NOP, S()), (NOP, S()), (NOP, S())]; top = 0
i = len(seq); seq.append((bra(salto(seq, i, i)), S())); seq.append((EXIT, S()))
scrivi(P('ERR_ciclo_infinito.pjob'), assembla(seq), **base, tmo=500)
