"""Rev. 07 (exp2/log2 precisi): SHR immediato (emitSHR, .S32 a 0x30) e simulazione. Rev. 06 (casi speciali): FSETP, FMUL, esecuzione condizionata da predicato (@P / @!P) e loro simulazione; MUFU simulato con denormali azzerati come sulla GPU (Test 43). Rev. 05 (ANALISI_34): MUFU, FMNMX, RRO e loro simulazione (MUFU simulato col valore float32 esatto). Rev. 04 (matmul a blocchi): ld4/st4 a 128 bit con scostamento. Rev. 03 (libreria pascalgpu): simula con CTAID.y. Rev. 02 (0.26.0): versione 2 dei lavori (dati a VA 0x1000000, fino a 64 MiB). Assemblatore minimo Maxwell/Pascal e scrittore di .pjob (ANALISI_31/32). Codifiche da emit_gm107.cpp (Mesa 24.0.0)."""
import ctypes, hashlib, struct
DATA, DATA2 = 0xA00000, 0x1000000; PT = 7 << 16
def f(v, b, n):
    assert 0 <= v < 1 << n, (v, n); return v << b
mov32i = lambda d, i: 0x0100000000000000 | f(i, 20, 32) | 0xf000 | PT | d
movc = lambda d, off, buf=0: 0x4c98078000000000 | f(buf, 34, 5) | f(off >> 2, 20, 14) | PT | d   # MOV Rd, c[buf][off]
s2r = lambda d, sv: 0xf0c8000000000000 | f(sv, 20, 8) | PT | d
shli = lambda d, a, n: 0x3848000000000000 | f(n, 20, 19) | PT | a << 8 | d
iadd = lambda d, a, b, negb=0: 0x5c10000000000000 | f(negb, 48, 1) | f(b, 20, 8) | PT | a << 8 | d
iadd32i = lambda d, a, i: 0x1c00000000000000 | f(i & 0xffffffff, 20, 32) | PT | a << 8 | d
ffma = lambda d, a, b, c, negb=0: 0x5980000000000000 | f(negb, 48, 1) | f(c, 39, 8) | f(b, 20, 8) | PT | a << 8 | d
isetp_ne0 = lambda a: 0x5b6a03800ff70007 | a << 8
bra_p0 = lambda off: 0xe24000000000000f | (off & 0xffffff) << 20
bra = lambda off: 0xe24000000007000f | (off & 0xffffff) << 20
MEM = 7 << 58 | 4 << 53 | 1 << 52 | PT
ld = lambda d, a: 0x8000000000000000 | MEM | a << 8 | d
st = lambda a, d: 0xa000000000000000 | MEM | a << 8 | d
# 128 bit: bit 53..55 = 6 invece di 4 (emitLDSTs); scostamento a 32 bit da bit 20 (emitADDR)
ld4 = lambda d, a, off=0: (ld(d, a) ^ 2 << 53) | f(off, 20, 32)
st4 = lambda a, d, off=0: (st(a, d) ^ 2 << 53) | f(off, 20, 32)
# MUFU (emitMUFU): op 4 RCP, 5 RSQ, 2 EX2 (dopo RRO), 3 LG2, 8 SQRT (GM200+); latenza variabile: barriera di scrittura
mufu = lambda d, a, op: 0x5080000000000000 | f(op, 20, 4) | PT | a << 8 | d
RCP, RSQ, EX2, LG2, SQRT = 4, 5, 2, 3, 8
# FMNMX (emitFMNMX): predicato PT a 0x27 = minimo; bit 0x2a (predicato negato) = massimo; abs a 0x2e (a) e 0x31 (b)
fmnmx = lambda d, a, b, mx=0, absab=0: 0x5c60000000000000 | 7 << 39 | f(mx, 42, 1) | f(absab, 46, 1) | f(absab, 49, 1) | f(b, 20, 8) | PT | a << 8 | d
rro_ex2 = lambda d, b: 0x5c90000000000000 | 1 << 39 | f(b, 20, 8) | PT | d      # RRO.EX2 (emitRRO), sorgente a 0x14
# FSETP (emitFSETP): condizione a 0x30 (LT 1, EQ 2, LE 3, GT 4, NE 5, GE 6, ...U = +8), operazione con il predicato sorgente a 0x2d
# (AND 0, OR 1, XOR 2), predicato sorgente a 0x27, abs b 0x2c, abs a 0x07, destinazione a 0x03, seconda destinazione PT
LT, EQ, LE, GT, NE, GE, NEU = 1, 2, 3, 4, 5, 6, 13
fsetp = lambda p, a, b, cond, absa=0, absb=0, bop=0, psrc=7: (0x5bb0000000000000 | f(cond, 48, 4) | f(bop, 45, 2) | f(absb, 44, 1) | f(psrc, 39, 3) |
                                                            f(b, 20, 8) | PT | a << 8 | f(absa, 7, 1) | f(p, 3, 3) | 7)
fmul = lambda d, a, b: 0x5c68000000000000 | f(b, 20, 8) | PT | a << 8 | d                   # emitFMUL, registro
se = lambda p, istr, neg=0: (istr & ~(15 << 16)) | f(p, 16, 3) | f(neg, 19, 1)             # @Pp istr (neg: @!Pp)
shri = lambda d, a, n, segno=1: 0x3828000000000000 | f(segno, 48, 1) | f(n, 20, 19) | PT | a << 8 | d   # SHR Rd, Ra, n (emitSHR)
EXIT, NOP = 0xe300000000000000 | PT | 0xf, 0x50b0000000070f00
S = lambda stl=15, wr=7, rd=7, wt=0: stl | wr << 5 | rd << 8 | wt << 11
assert movc(1, 0x20) == 0x4c98078000870001 and iadd(1, 1, 2, 1) == 0x5c11000000270101
assert bra(0x80) == 0xe24000000807000f
word = lambda i: i // 3 * 4 + 1 + i % 3
def pad3(seq):
    while len(seq) % 3: seq.append((NOP, S()))
def salto(seq, da, a):                       # scostamento del salto all'istruzione a, dall'istruzione da
    return (word(a) - (word(da) + 1)) * 8
def assembla(seq):
    pad3(seq); out = []
    for i in range(0, len(seq), 3):
        out.append(sum(x[1] << 21 * k for k, x in enumerate(seq[i:i + 3]))); out += [x[0] for x in seq[i:i + 3]]
    return out
def scrivi(path, words, data, init, ooff, olen, grid, block, regs=16, params=b'', tmo=10000, ver=1):
    code = struct.pack('<%dQ' % len(words), *words); assert len(code) % 32 == 0
    while len(params) % 16: params += b'\0'
    assert len(params) <= 4096 and len(init) <= data <= (0x400000 if ver == 1 else 0x4000000) and ooff + olen <= data
    body = code + params + init; h = bytearray(128)
    struct.pack_into('<4I', h, 0, 0x424f4a50, ver, 128 + len(body), 128); h[16:48] = hashlib.sha256(body).digest()
    struct.pack_into('<14I', h, 48, *grid, *block, regs, len(code), data, len(init), ooff, olen, len(params), tmo)
    open(path, 'xb').write(bytes(h) + body); print('creato', path, 128 + len(body), 'byte')
libm = ctypes.CDLL(None); libm.fmaf.restype = ctypes.c_float; libm.fmaf.argtypes = [ctypes.c_float] * 3
fl = lambda v: struct.unpack('<f', struct.pack('<I', v))[0]
bt = lambda v: struct.unpack('<I', struct.pack('<f', v))[0]
def simula(prog, tid, cta, mem, par=b'', ctay=0):
    r = [0] * 256; pr = [False] * 7 + [True]; pc = 0; n = 0
    while True:
        if pc % 4 == 0: pc += 1
        x = prog[pc]; d, a, b, top = x & 255, x >> 8 & 255, x >> 20 & 255, x >> 48; nx = pc + 1; n += 1
        assert n < 200000
        z = lambda i: 0 if i == 255 else r[i]
        g = x >> 16 & 7
        if top >> 8 != 0xe3 and top >> 4 != 0xe24 and g != 7 and pr[g] == bool(x >> 19 & 1): pc = nx; continue   # predicato falso: salta
        if top == 0xf0c8: r[d] = {0x21: tid, 0x25: cta, 0x26: ctay, 0x50: n}[b]
        elif top == 0x4c98: assert (x >> 34 & 31) == 0; r[d] = struct.unpack_from('<I', par, (x >> 20 & 0x3fff) * 4)[0]
        elif top == 0x3848: r[d] = r[a] << (x >> 20 & 31) & 0xffffffff
        elif top in (0x3828, 0x3829):
            v = r[a]; n_ = x >> 20 & 31
            if top & 1 and v >> 31: v -= 1 << 32
            r[d] = (v >> n_) & 0xffffffff
        elif top in (0x5c10, 0x5c11): r[d] = (r[a] + (-r[b] if top & 1 else r[b])) & 0xffffffff
        elif top >> 8 == 0x1c: r[d] = r[a] + (x >> 20 & 0xffffffff) & 0xffffffff
        elif top >> 8 == 1: r[d] = x >> 20 & 0xffffffff
        elif top in (0x9cd0, 0xbcd0) or (x >> 53) in ((0x8000000000000000 | MEM ^ 2 << 53) >> 53, (0xa000000000000000 | MEM ^ 2 << 53) >> 53):
            assert d % 4 == 0 and (r[a] + (x >> 20 & 0xffffffff)) % 16 == 0
            for j in range(4):
                ad = (r[a] | r[a + 1] << 32) + (x >> 20 & 0xffffffff) + 4 * j
                if x >> 61 == 4: r[d + j] = mem[ad]
                else: mem[ad] = r[d + j]
        elif top & 0xfffe == 0x5080:
            v = -fl(r[a]) if top & 1 else fl(r[a]); v = abs(v) if x >> 46 & 1 else v; op = x >> 20 & 15; inf = float('inf')
            if abs(v) < 2.0 ** -126: v = 0.0 * (1 if bt(v) >> 31 == 0 else -1)          # denormali azzerati (Test 43)
            if op == 4: o = __import__('math').copysign(inf, v) if v == 0 else 1.0 / v
            elif op == 5: o = __import__('math').copysign(inf, v) if v == 0 else (float('nan') if v < 0 else 1.0 / v ** 0.5)
            elif op == 8: o = float('nan') if v < 0 else v ** 0.5
            elif op == 3: o = -inf if v == 0 else (float('nan') if v < 0 else __import__('math').log2(v))
            elif op == 2: o = 2.0 ** v if v < 128 else inf
            else: raise AssertionError('mufu %d' % op)
            if o == o and abs(o) < 2.0 ** -126: o = 0.0 * (1 if o >= 0 and bt(v) >> 31 == 0 else -1)
            r[d] = bt(o) if abs(o) < 3.5e38 or o != o else bt(inf if o > 0 else -inf)
        elif top & 0xfffc == 0x5c60:
            p, q = fl(r[a]), fl(r[b])
            if x >> 46 & 1: p = abs(p)
            if x >> 49 & 1: q = abs(q)
            o = q if p != p else p if q != q else (max(p, q) if x >> 42 & 1 else min(p, q)); r[d] = bt(o)
        elif top == 0x5c90: r[d] = r[b]
        elif top == 0x9c90: r[d] = mem[r[a] | r[a + 1] << 32]
        elif top & 0xff80 == 0x5980:
            c = x >> 39 & 255; sb = -fl(r[b]) if x >> 48 & 1 else fl(r[b])
            r[d] = bt(libm.fmaf(fl(r[a]), sb, 0.0 if c == 255 else fl(r[c])))
        elif x & 0xffffffffffff00ff == 0x5b6a03800ff70007: pr[0] = r[a] != 0
        elif top >> 4 == 0x5bb:
            p, q = fl(r[a]), fl(0 if b == 255 else r[b])
            if x >> 7 & 1: p = abs(p)
            if x >> 44 & 1: q = abs(q)
            c = top & 15; un = p != p or q != q
            v = (un if c >= 8 else False) or (not un and [False, p < q, p == q, p <= q, p > q, p != q, p >= q, True][c & 7] if c != 15 else True)
            ps = pr[x >> 39 & 7] ^ bool(x >> 42 & 1); v = [v and ps, v or ps, v != ps][x >> 45 & 3]
            if (x >> 3 & 7) != 7: pr[x >> 3 & 7] = v
        elif top == 0x5c68: r[d] = bt(ctypes.c_float(fl(r[a]) * fl(r[b])).value)          # prodotto esatto in double, un solo arrotondamento
        elif top == 0xbc90: mem[r[a] | r[a + 1] << 32] = r[d]
        elif top >> 8 == 0xe3: return n
        elif top >> 4 == 0xe24:
            o = x >> 20 & 0xffffff; o -= (o >> 23) << 24
            if pr[g] != bool(x >> 19 & 1): nx = pc + 1 + o // 8
        else: assert x == NOP, hex(x)
        pc = nx
        if pc % 4 == 0: pc += 1
