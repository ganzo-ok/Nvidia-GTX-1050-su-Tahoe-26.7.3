#!/usr/bin/env python3
"""Crea un lavoro .pjob (ANALISI_31) con il calcolo del Test 31: R[i] = A[i]*B[i] + 1.0, 16384 thread.
Dati a VA 0xA00000: A +0, B +0x10000, R +0x20000 (guardia fino a 0x31000). Uso: python3 -I crea_mt_01.py <uscita.pjob>
Con --verifica <uscita.bin> controlla il risultato salvato da pascalctl cp-lancia."""
import hashlib, struct, sys
DATA = 0xA00000; A, B, R = DATA, DATA + 0x10000, DATA + 0x20000; N, NT = 16384, 32
f = lambda v, b, n: v << b if 0 <= v < 1 << n else sys.exit('campo fuori limite')
PT = 7 << 16
mov32i = lambda d, i: 0x0100000000000000 | f(i, 20, 32) | 0xf000 | PT | d
s2r = lambda d, sv: 0xf0c8000000000000 | f(sv, 20, 8) | PT | d
shli = lambda d, a, n: 0x3848000000000000 | f(n, 20, 19) | PT | a << 8 | d
iadd = lambda d, a, b: 0x5c10000000000000 | f(b, 20, 8) | PT | a << 8 | d
iadd32i = lambda d, a, i: 0x1c00000000000000 | f(i, 20, 32) | PT | a << 8 | d
ffma = lambda d, a, b, c: 0x5980000000000000 | f(c, 39, 8) | f(b, 20, 8) | PT | a << 8 | d
MEM = 7 << 58 | 4 << 53 | 1 << 52 | PT
ld = lambda d, a: 0x8000000000000000 | MEM | a << 8 | d
st = lambda a, d: 0xa000000000000000 | MEM | a << 8 | d
EXIT, NOP = 0xe300000000000000 | PT | 0xf, 0x50b0000000070f00
S = lambda stl=15, wr=7, rd=7, wt=0: stl | wr << 5 | rd << 8 | wt << 11
def programma():
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 5), S(wt=2)), (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S()),
           (iadd32i(4, 2, A), S()), (iadd32i(6, 2, B), S()), (iadd32i(8, 2, R), S()), (mov32i(5, 0), S()), (mov32i(7, 0), S()),
           (mov32i(9, 0), S()), (mov32i(12, 0x3f800000), S()), (ld(10, 4), S(wr=0)), (ld(11, 6), S(wr=1)), (ffma(13, 10, 11, 12), S(wt=3)),
           (st(8, 13), S()), (EXIT, S()), (NOP, S())]
    out = []
    for i in range(0, len(seq), 3):
        out.append(sum(x[1] << 21 * k for k, x in enumerate(seq[i:i + 3]))); out += [x[0] for x in seq[i:i + 3]]
    while len(out) % 4: out.append(NOP)
    return struct.pack('<%dQ' % len(out), *out)
fl = lambda v: struct.pack('<f', float(v))
def crea(path):
    code = programma(); data_len = 0x31000
    init = b''.join(fl(i) for i in range(N)) + b''.join(fl(i % 7 + 1) for i in range(N)) + b'\xef\xbe\xad\xde' * ((0x31000 - 0x20000) // 4)
    assert len(init) == data_len and len(code) % 32 == 0
    body = code + init
    h = bytearray(128)
    struct.pack_into('<4I', h, 0, 0x424f4a50, 1, 128 + len(body), 128)
    h[16:48] = hashlib.sha256(body).digest()
    # gx gy gz bx by bz regs code data init ooff olen param tmo
    struct.pack_into('<14I', h, 48, N // NT, 1, 1, NT, 1, 1, 16, len(code), data_len, len(init), 0, data_len, 0, 2000)
    open(path, 'xb').write(bytes(h) + body)
    print('creato', path, 128 + len(body), 'byte; codice', len(code), 'sha256', hashlib.sha256(body).hexdigest()[:16])
def verifica(path):
    b = open(path, 'rb').read(); assert len(b) == 0x31000
    a = b[:0x10000]; bb = b[0x10000:0x20000]; r = b[0x20000:0x30000]; g = b[0x30000:]
    exp = b''.join(fl(i * (i % 7 + 1) + 1) for i in range(N))
    ok = a == b''.join(fl(i) for i in range(N)) and bb == b''.join(fl(i % 7 + 1) for i in range(N)) and g == b'\xef\xbe\xad\xde' * 1024
    good = sum(r[4 * i:4 * i + 4] == exp[4 * i:4 * i + 4] for i in range(N))
    print('risultati giusti', good, 'su', N, '; ingressi e guardia', 'intatti' if ok else 'CAMBIATI'); sys.exit(0 if ok and good == N else 1)
if len(sys.argv) == 3 and sys.argv[1] == '--verifica': verifica(sys.argv[2])
elif len(sys.argv) == 2: crea(sys.argv[1])
else: sys.exit(__doc__)
