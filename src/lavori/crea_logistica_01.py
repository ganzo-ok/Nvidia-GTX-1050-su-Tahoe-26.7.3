#!/usr/bin/env python3
"""Lavori lunghi (Test 33): mappa logistica x = 3.9*(x - x*x), 16 passi srotolati (32 FFMA) per giro, GIRI giri, 65536 thread.
Dati a VA 0xA00000: A (65536 float) +0, R +0x40000, guardia di 4 KiB. Simula il programma con le codifiche decodificate.
Uso: python3 -I crea_logistica_01.py <giri> <uscita.pjob> [ms massimi]"""
import ctypes, hashlib, os, struct, sys
asm = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../AUDIT_SRC_03/gm107.asm.h')).read()
DATA, NA = 0xA00000, 65536
A, R, NT = DATA, DATA + 0x40000, 32
PT = 7 << 16
def f(v, b, n):
    assert 0 <= v < 1 << n, (v, n); return v << b
mov32i = lambda d, i: 0x0100000000000000 | f(i, 20, 32) | 0xf000 | PT | d
s2r = lambda d, sv: 0xf0c8000000000000 | f(sv, 20, 8) | PT | d
shli = lambda d, a, n: 0x3848000000000000 | f(n, 20, 19) | PT | a << 8 | d
iadd = lambda d, a, b: 0x5c10000000000000 | f(b, 20, 8) | PT | a << 8 | d
iadd32i = lambda d, a, i: 0x1c00000000000000 | f(i & 0xffffffff, 20, 32) | PT | a << 8 | d
ffma = lambda d, a, b, c, negb=0: 0x5980000000000000 | f(negb, 48, 1) | f(c, 39, 8) | f(b, 20, 8) | PT | a << 8 | d
isetp_ne0 = lambda a: 0x5b6a03800ff70007 | a << 8                    # isetp ne u32 and $p0 1 $rA 0 1
bra_p0 = lambda off: 0xe24000000000000f | (off & 0xffffff) << 20     # $p0 bra (scostamento dalla parola successiva)
MEM = 7 << 58 | 4 << 53 | 1 << 52 | PT
ld = lambda d, a: 0x8000000000000000 | MEM | a << 8 | d
st = lambda a, d: 0xa000000000000000 | MEM | a << 8 | d
EXIT, NOP = 0xe300000000000000 | PT | 0xf, 0x50b0000000070f00
S = lambda stl=15, wr=7, rd=7, wt=0: stl | wr << 5 | rd << 8 | wt << 11
assert len(asm) > 1000
if asm:   # riscontri con codici già presenti in Mesa
    for got, want in [(ffma(0, 5, 4, 4, 1), '5981020000470500'), (ffma(5, 4, 5, 0), '5980000000570405'), (iadd32i(3, 2, -1), '1c0ffffffff70203'),
                      (isetp_ne0(3), '5b6a03800ff70307'), (isetp_ne0(2), '5b6a03800ff70207'), (bra_p0(0x20), 'e24000000200000f'),
                      (bra_p0(0x1c0), 'e24000001c00000f')]:
        assert '%016x' % got == want and ('0x' + want) in asm, ('%016x' % got, want)
PASSI = 16
def programma(giri):
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 5), S(wt=2)),
           (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S()), (iadd32i(4, 2, A), S()),
           (iadd32i(8, 2, R), S()), (mov32i(5, 0), S()), (mov32i(9, 0), S()),
           (mov32i(12, struct.unpack('<I', struct.pack('<f', 3.9))[0]), S()), (mov32i(13, giri), S()), (ld(10, 4), S(wr=0)),
           (NOP, S(wt=1)), (NOP, S()), (NOP, S())]
    while len(seq) % 3: seq.append((NOP, S()))
    top = len(seq)                                                  # indice di istruzione: sempre inizio di un pacchetto
    for _ in range(PASSI): seq += [(ffma(11, 10, 10, 10, 1), S(6)), (ffma(10, 11, 12, 255), S(6))]
    seq += [(iadd32i(13, 13, -1), S()), (isetp_ne0(13), S())]
    bra_i = len(seq); seq += [(0, S())]
    seq += [(st(8, 10), S()), (EXIT, S())]
    while len(seq) % 3: seq.append((NOP, S()))
    word = lambda i: i // 3 * 4 + 1 + i % 3                         # posizione della parola dell'istruzione i
    seq[bra_i] = (bra_p0((word(top) - (word(bra_i) + 1)) * 8), S())
    out = []
    for i in range(0, len(seq), 3):
        out.append(sum(x[1] << 21 * k for k, x in enumerate(seq[i:i + 3]))); out += [x[0] for x in seq[i:i + 3]]
    return out
libm = ctypes.CDLL(None); libm.fmaf.restype = ctypes.c_float; libm.fmaf.argtypes = [ctypes.c_float] * 3
fl = lambda v: struct.unpack('<f', struct.pack('<I', v))[0]
bt = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]
def simula(prog, tid, cta, mem):
    r = [0] * 256; p0 = False; pc = 0; n = 0
    while True:
        if pc % 4 == 0: pc += 1
        x = prog[pc]; d, a, b, top = x & 255, x >> 8 & 255, x >> 20 & 255, x >> 48; nx = pc + 1; n += 1
        assert n < 100000 and x & (7 << 16) in (PT, 0)
        if top == 0xf0c8: r[d] = {0x21: tid, 0x25: cta}[b]
        elif top == 0x3848: r[d] = r[a] << (x >> 20 & 31) & 0xffffffff
        elif top == 0x5c10: r[d] = r[a] + r[b] & 0xffffffff
        elif top >> 8 == 0x1c: r[d] = r[a] + (x >> 20 & 0xffffffff) & 0xffffffff
        elif top >> 8 == 1: r[d] = x >> 20 & 0xffffffff
        elif top == 0x9c90: r[d] = mem[r[a] | r[a + 1] << 32]
        elif top & 0xff80 == 0x5980:
            c = x >> 39 & 255; sb = -fl(r[b]) if x >> 48 & 1 else fl(r[b])
            r[d] = bt(libm.fmaf(fl(r[a]), sb, 0.0 if c == 255 else fl(r[c])))
        elif x & 0xffffffffffff00ff == 0x5b6a03800ff70007: p0 = r[a] != 0
        elif top == 0xbc90: mem[r[a] | r[a + 1] << 32] = r[d]
        elif top >> 8 == 0xe3: return
        elif top >> 4 == 0xe24:
            o = x >> 20 & 0xffffff; o -= (o >> 23) << 24
            if p0: nx = pc + 1 + o // 8
        else: assert x == NOP, hex(x)
        pc = nx
        if pc % 4 == 0: pc += 1
x0 = lambda i: struct.unpack('<f', struct.pack('<f', (i + 1) / (NA + 1)))[0]
def main():
    giri, path = int(sys.argv[1], 0), sys.argv[2]; tmo = int(sys.argv[3]) if len(sys.argv) > 3 else 10000
    assert 1 <= giri < 1 << 31
    for g in (1, 2, 3):                                             # controprova: programma simulato contro il calcolo diretto
        prog = programma(g); mem = {A + 4 * i: bt(x0(i)) for i in range(NA)}
        for i in (0, 31, 32, 4095, 65535):
            simula(prog, i % 32, i // 32, mem); x = x0(i)
            for _ in range(g * PASSI): x = libm.fmaf(libm.fmaf(x, -x, x), 3.9, 0.0)
            assert mem[R + 4 * i] == bt(x), (g, i)
    words = programma(giri); code = struct.pack('<%dQ' % len(words), *words); assert len(code) % 32 == 0
    init = b''.join(struct.pack('<f', x0(i)) for i in range(NA)) + b'\xef\xbe\xad\xde' * ((0x40000 + 0x1000) // 4)
    data = len(init); body = code + init; h = bytearray(128)
    struct.pack_into('<4I', h, 0, 0x424f4a50, 1, 128 + len(body), 128); h[16:48] = hashlib.sha256(body).digest()
    struct.pack_into('<14I', h, 48, NA // NT, 1, 1, NT, 1, 1, 16, len(code), data, len(init), 0x40000, 0x41000, 0, tmo)
    open(path, 'xb').write(bytes(h) + body)
    print(path, 'giri', giri, 'FFMA totali %.3g' % (NA * 2 * PASSI * giri), 'codice', len(code), 'byte; simulazione ok')
main()
