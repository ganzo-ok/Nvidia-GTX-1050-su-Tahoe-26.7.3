#!/usr/bin/env python3
"""Rev. 03: compilatore della rev. 10 (exp2/log2 precisi) e operazioni EXP2, LOG2 (Test 49).
Rev. 02: nel prodotto, attesa della lettura di R8 da parte delle scritture prima di cambiarlo (Test 45: righe sbagliate con molti gruppi).
Genera i programmi GPU con PARAMETRI in c[0] per l'interfaccia C (pascalgpu_c_01) e li verifica nel simulatore.
Scrive out_04/pg_kernel_03.h solo se tutte le prove passano. Uso: python3 -I genera_kernel_03.py"""
import array, ctypes, math, os, random, re, struct, sys
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, D)
import pascalgpu_10 as p9
from pjob_07 import (S, NOP, EXIT, DATA2, assembla, pad3, salto, bra, bra_p0, se, bt, fl, ffma, iadd, iadd32i, isetp_ne0, ld, ld4, st, st4,
                     mov32i, movc, s2r, shli, fmnmx, f, PT, simula, libm)
F = libm.fmaf
shl = lambda d, a, b: 0x5c48000000000000 | f(b, 20, 8) | PT | a << 8 | d          # SHL Rd, Ra, Rb (emitSHL, registro)

# ---- 1. operazioni elemento per elemento: il compilatore della rev. 09 con le basi lette da c[0] (parametri: ingressi..., uscita)
src = open(os.path.join(D, 'pascalgpu_10.py')).read()
fn = src[src.index('def compila_mappa'):src.index('_p1.compila_mappa = compila_mappa')]
vecchia = "    for k, b in enumerate(base): seq += [(iadd32i(4 + 2 * k, 2, b), S()), (mov32i(5 + 2 * k, 0), S())]"
assert fn.count(vecchia) == 1
fn = fn.replace(vecchia, "    for k, b in enumerate(base): seq += [(movc(3, 4 * k), S()), (iadd(4 + 2 * k, 2, 3), S()), (mov32i(5 + 2 * k, 0), S())]")
ns = dict(vars(p9)); ns['movc'] = movc; exec(fn, ns); compila_mappa_par = ns['compila_mappa']
x, y, z = p9.ingresso(0), p9.ingresso(1), p9.ingresso(2)
OPS = [('ADD', x + y, 2), ('SUB', x - y, 2), ('MUL', x * y, 2), ('DIV', x / y, 2), ('SQRT', p9.radice(x), 1), ('FMA', p9.fma(x, y, z), 3),
       ('MIN', p9.minimo(x, y), 2), ('MAX', p9.massimo(x, y), 2), ('ABS', p9.assoluto(x), 1), ('EXP2', p9.exp2(x), 1), ('LOG2', p9.log2(x), 1)]
kern = {}
for nome, e, nin in OPS:
    w, regs = compila_mappa_par(e, 0, [0] * (nin + 1)); kern['OP_' + nome] = (w, min(regs, 64), nin + 1)

# ---- 2. riduzioni: parametri [A, B, R, giri-1]; ciclo "mentre" (anche 0 giri)
def riduzione(op):
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 7), S(wt=3)), (iadd(2, 2, 0), S()), (shli(2, 2, 2), S()),
           (movc(3, 0), S()), (iadd(4, 2, 3), S()), (mov32i(5, 0), S()), (movc(3, 4), S()), (iadd(6, 2, 3), S()), (mov32i(7, 0), S()),
           (movc(3, 8), S()), (iadd(8, 2, 3), S()), (mov32i(9, 0), S()), (mov32i(11, bt(1.0)), S()), (movc(10, 12), S())]
    seq.append((ld(12, 4), S(wr=0)))
    if op == 'PUNTO': seq += [(ld(13, 6), S(wr=1)), (NOP, S(wt=3)), (ffma(12, 12, 13, 255), S())]
    else: seq.append((NOP, S(wt=1)))
    pad3(seq); top = len(seq)
    seq.append((isetp_ne0(10), S())); salta = len(seq); seq.append(None)
    seq += [(iadd32i(4, 4, p9.T * 4), S()), (iadd32i(6, 6, p9.T * 4), S()), (ld(14, 4), S(wr=0))]
    if op == 'PUNTO': seq += [(ld(15, 6), S(wr=1)), (NOP, S(wt=3)), (ffma(12, 14, 15, 12), S())]
    else: seq += [(NOP, S(wt=1)), ({'SOMMA': ffma(12, 14, 11, 12), 'MAX': fmnmx(12, 12, 14, 1), 'MIN': fmnmx(12, 12, 14, 0)}[op], S())]
    seq.append((iadd32i(10, 10, -1), S())); i = len(seq); seq.append((bra(salto(seq, i, top)), S()))
    fine = len(seq); seq[salta] = (se(0, bra(salto(seq, salta, fine)), 1), S())          # @!P0: fine del ciclo
    seq += [(st(8, 12), S()), (EXIT, S())]
    return assembla(seq)
for op in ('SOMMA', 'PUNTO', 'MAX', 'MIN'): kern['RID_' + op] = (riduzione(op), 16, 4)

# ---- 3. prodotto a blocchi: parametri [A', B, R, interno, M2*4, N2*4, log2(N2)+5] (come pascalgpu_02, senza costanti)
def matmul():
    acc = lambda i, j: 24 + 4 * i + j
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (s2r(3, 0x26), S(wr=2)), (NOP, S(wt=7)),
           (shli(2, 3, 9), S()), (shli(0, 0, 4), S()), (iadd(2, 2, 0), S()),
           (movc(12, 0), S()), (shli(4, 1, 5), S()), (iadd(4, 4, 12), S()), (mov32i(5, 0), S()),
           (movc(12, 4), S()), (iadd(6, 2, 12), S()), (mov32i(7, 0), S()),
           (movc(13, 24), S()), (shl(8, 1, 13), S()), (iadd(8, 8, 2), S()), (movc(12, 8), S()), (iadd(8, 8, 12), S()), (mov32i(9, 0), S()),
           (movc(10, 12), S()), (movc(11, 16), S()), (movc(3, 20), S())]
    seq += [(mov32i(acc(i, j), 0), S()) for i in range(8) for j in range(4)]
    pad3(seq); top = len(seq)
    seq += [(ld4(12, 4, 0), S(4, wr=0, rd=3)), (ld4(16, 4, 16), S(4, wr=1, rd=4)), (ld4(20, 6), S(4, wr=2, rd=5)),
            (iadd(4, 4, 11), S(wt=0x18)), (iadd(6, 6, 3), S(wt=0x20)), (iadd32i(10, 10, -1), S(wt=7))]
    seq += [(ffma(acc(i, j), 12 + i, 20 + j, acc(i, j)), S(1)) for i in range(8) for j in range(4)]
    seq.append((isetp_ne0(10), S())); i = len(seq); seq.append((bra_p0(salto(seq, i, top)), S()))
    # rev. 02 (Test 45): la scrittura legge R8 in ritardo; prima di cambiare R8 si aspetta la sua barriera di lettura (0)
    for i in range(8): seq += [(st4(8, acc(i, 0)), S(rd=0))] + ([(iadd(8, 8, 3), S(wt=1))] if i < 7 else [])
    seq.append((EXIT, S()))
    return assembla(seq)
kern['MATMUL'] = (matmul(), 64, 7)
# ---- 4. trasposta: parametri [R, T, log2(Np)+2, log2(Mt)+2]; r = CTAID.x*128 + TID.x, k = CTAID.y
kern['TRASPOSTA'] = (assembla([(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (s2r(3, 0x26), S(wr=2, wt=0)), (shli(2, 1, 7), S(wt=6)),
    (iadd(2, 2, 0), S()), (movc(12, 8), S()), (shl(10, 2, 12), S()), (shli(11, 3, 2), S()), (iadd(10, 10, 11), S()),
    (movc(12, 0), S()), (iadd(4, 10, 12), S()), (mov32i(5, 0), S()), (movc(12, 12), S()), (shl(13, 3, 12), S()), (shli(11, 2, 2), S()),
    (iadd(13, 13, 11), S()), (movc(12, 4), S()), (iadd(6, 13, 12), S()), (mov32i(7, 0), S()),
    (ld(8, 4), S(wr=0)), (st(6, 8), S(wt=1)), (EXIT, S())]), 16, 4)
kern['VUOTO'] = (assembla([(EXIT, S())]), 16, 0)

# ---- prove nel simulatore (SHL simulato qui: pjob_06 non lo conosce)
import pjob_07 as pjob_06
_vecchia = pjob_06.simula
def simula2(prog, tid, cta, mem, par=b'', ctay=0):
    prog = list(prog); orig = {}
    for i, w in enumerate(prog):
        if i % 4 and w >> 48 == 0x5c48: orig[i] = w
    if not orig: return _vecchia(prog, tid, cta, mem, par, ctay)
    # SHL con registro: si esegue a pezzi, sostituendo ogni SHL con uno SHL immediato calcolato al momento
    regs = {}
    for i, w in orig.items(): prog[i] = NOP
    return _sim_shl(prog, orig, tid, cta, mem, par, ctay)
def _sim_shl(prog, orig, tid, cta, mem, par, ctay):
    # semplice: si ricostruisce l'interprete con SHL; copia ridotta di pjob_06.simula
    r = [0] * 256; pr = [False] * 7 + [True]; pc = 0; n = 0
    while True:
        if pc % 4 == 0: pc += 1
        w = orig.get(pc)
        if w is not None:
            r[w & 255] = r[w >> 8 & 255] << (r[w >> 20 & 255] & 31) & 0xffffffff; pc += 1; n += 1; continue
        x = prog[pc]
        if x == NOP: pc += 1; continue
        # un passo dell'interprete originale: programma di un'istruzione + EXIT, con lo stato copiato
        uno = [0, x, EXIT, NOP]; stato = {'r': r, 'pr': pr}
        nx = _passo(uno, x, r, pr, tid, cta, mem, par, ctay, pc)
        if nx is None: return n
        pc = nx; n += 1; assert n < 400000
def _passo(uno, x, r, pr, tid, cta, mem, par, ctay, pc):
    top = x >> 48; d, a, b = x & 255, x >> 8 & 255, x >> 20 & 255; g = x >> 16 & 7
    if top >> 8 == 0xe3: return None
    if top >> 4 == 0xe24:
        o = x >> 20 & 0xffffff; o -= (o >> 23) << 24
        return pc + 1 + o // 8 if pr[g] != bool(x >> 19 & 1) else pc + 1
    if g != 7 and pr[g] == bool(x >> 19 & 1): return pc + 1
    pjob_06_esegui(x, r, pr, tid, cta, mem, par, ctay); return pc + 1
def pjob_06_esegui(x, r, pr, tid, cta, mem, par, ctay):
    # esegue una sola istruzione con l'interprete di pjob_06 ricopiando registri e predicati
    prog = [0, x, EXIT, NOP]; mem2 = mem
    st_r, st_p = list(r), list(pr)
    def ok(): pass
    # interprete con stato iniziale: si sfrutta una copia di pjob_06.simula che accetta lo stato
    _sim_stato(prog, st_r, st_p, tid, cta, mem2, par, ctay); r[:] = st_r; pr[:] = st_p
src6 = open(os.path.join(D, 'pjob_07.py')).read()
s6 = src6[src6.index('def simula('):]
s6 = s6.replace('def simula(prog, tid, cta, mem, par=b\'\', ctay=0):\n    r = [0] * 256; pr = [False] * 7 + [True]; pc = 0; n = 0',
                'def _sim_stato(prog, r, pr, tid, cta, mem, par=b\'\', ctay=0):\n    pc = 0; n = 0')
assert '_sim_stato' in s6
ns6 = dict(vars(pjob_06)); exec(s6, ns6); _sim_stato = ns6['_sim_stato']
simula = simula2

random.seed(45); cas = lambda n: array.array('f', (random.uniform(-4, 4) for _ in range(n)))
def mem_da(*vettori):
    m = {}; base = []
    off = 0
    for v in vettori:
        base.append(DATA2 + off)
        for i, q in enumerate(v): m[DATA2 + off + 4 * i] = bt(q)
        off += (4 * len(v) + 0xfff) & ~0xfff
    return m, base, DATA2 + off
def par(*v): return struct.pack('<%dI' % len(v), *v)
# operazioni: 256 elementi
n = 256; a, b, c = cas(n), cas(n), cas(n); a2 = array.array('f', (abs(v) + 0.1 for v in a))
rif = {'ADD': lambda p, q, r: F(q, 1.0, p), 'SUB': lambda p, q, r: F(q, -1.0, p), 'MUL': lambda p, q, r: F(p, q, 0.0), 'FMA': lambda p, q, r: F(p, q, r),
       'MIN': lambda p, q, r: min(p, q), 'MAX': lambda p, q, r: max(p, q), 'ABS': lambda p, q, r: abs(p),
       'DIV': lambda p, q, r: fl(bt(ctypes.c_float(p / q).value)), 'SQRT': lambda p, q, r: fl(bt(ctypes.c_float(math.sqrt(p)).value))}
def rif_rev10(e, v):
    w_, _ = p9.compila_mappa(e, len(v), [DATA2 + 0x100000, DATA2 + 0x200000]); mm = {DATA2 + 0x100000 + 4 * i: bt(q) for i, q in enumerate(v)}
    for t in range(len(v)): simula(w_, t % 128, t // 128, mm)
    return [fl(mm.get(DATA2 + 0x200000 + 4 * i, 0)) for i in range(len(v))]
for nome, e, nin in OPS:
    vin = [a2 if nome in ('SQRT', 'LOG2') else a, b, c][:nin]; m, base, uscita = mem_da(*vin, array.array('f', bytes(4 * n)))
    if nome in ('EXP2', 'LOG2'): r10 = rif_rev10(e, vin[0]); rif[nome] = (lambda rr: (lambda p, q, r_, _i=[0]: rr[_i.__setitem__(0, _i[0] + 1) or _i[0] - 1]))(r10)
    w = kern['OP_' + nome][0]
    for t in range(n): simula(w, t % 128, t // 128, m, par(*base))
    for i in range(n):
        want = bt(rif[nome](vin[0][i], vin[1][i] if nin > 1 else 0, vin[2][i] if nin > 2 else 0))
        assert m[base[-1] + 4 * i] == want, (nome, i)
print('operazioni elemento per elemento: giuste (11; EXP2 e LOG2 uguali alla rev. 10)')
for op in ('SOMMA', 'PUNTO', 'MAX', 'MIN'):
    for m_ in (5, 16384, 40000):
        giri = -(-m_ // p9.T); u = list(cas(m_)) + [0.0 if op in ('SOMMA', 'PUNTO') else 0.0] * (giri * p9.T - m_)
        if op in ('MAX', 'MIN'): u[m_:] = [u[0]] * (giri * p9.T - m_)
        v = list(cas(giri * p9.T)); mm, base, _ = mem_da(u, v, [0.0] * p9.T)
        w = kern['RID_' + op][0]
        for t in range(0, p9.T, 211):
            simula(w, t % 128, t // 128, mm, par(base[0], base[1], base[2], giri - 1))
            accv = F(u[t], v[t], 0.0) if op == 'PUNTO' else u[t]
            for i in range(1, giri):
                q = u[t + i * p9.T]
                accv = F(q, v[t + i * p9.T], accv) if op == 'PUNTO' else F(q, 1.0, accv) if op == 'SOMMA' else (max(accv, q) if op == 'MAX' else min(accv, q))
            assert mm[base[2] + 4 * t] == bt(accv), (op, m_, t)
print('riduzioni: giuste (4 x 3 dimensioni)')
for righe, K, N in ((3, 5, 7), (17, 9, 130)):
    M2, N2 = (righe + 7) & ~7, max(128, 1 << max(N - 1, 0).bit_length())
    A, B = cas(righe * K), cas(K * N)
    AT = [0.0] * (K * M2); Bp = [0.0] * (K * N2)
    for r_ in range(righe):
        for k in range(K): AT[k * M2 + r_] = A[r_ * K + k]
    for k in range(K):
        for cc in range(N): Bp[k * N2 + cc] = B[k * N + cc]
    mm, base, _ = mem_da(AT, Bp, [0.0] * (M2 * N2)); w = kern['MATMUL'][0]
    pp = par(base[0], base[1], base[2], K, M2 * 4, N2 * 4, int(math.log2(N2)) + 5)
    for cy in range(N2 // 128):
        for cx in range(M2 // 8):
            for t in range(32): simula(w, t, cx, mm, pp, ctay=cy)
    for r_ in range(righe):
        for cc in range(N):
            s = 0.0
            for k in range(K): s = F(A[r_ * K + k], B[k * N + cc], s)
            assert mm[base[2] + 4 * (r_ * N2 + cc)] == bt(s), (righe, K, N, r_, cc)
print('prodotto a blocchi: giusto (2 dimensioni)')
Np, Mt, righe, K = 128, 128, 5, 9
Rm = cas(Mt * Np); mm, base, _ = mem_da(Rm, [0.0] * (K * Mt)); w = kern['TRASPOSTA'][0]
for k in range(K):
    for t in range(128): simula(w, t, 0, mm, par(base[0], base[1], int(math.log2(Np)) + 2, int(math.log2(Mt)) + 2), ctay=k)
for k in range(K):
    for r_ in range(Mt): assert mm[base[1] + 4 * (k * Mt + r_)] == bt(Rm[r_ * Np + k]), (k, r_)
print('trasposta: giusta')
os.makedirs(os.path.join(D, 'out_04'), exist_ok=True)
with open(os.path.join(D, 'out_04', 'pg_kernel_03.h'), 'x') as h:
    h.write('// generato da src/gpu/genera_kernel_03.py (programmi GP107 con parametri in c[0]); verificati nel simulatore\n#include <stdint.h>\n')
    h.write('typedef struct { const char *nome; const uint64_t *codice; uint32_t parole; uint32_t regs; uint32_t nparam; } PgKernel;\n')
    for k, (w, regs, np_) in kern.items():
        h.write('static const uint64_t kPg_%s[%d] = {\n' % (k, len(w)))
        for i in range(0, len(w), 4): h.write('  ' + ', '.join('0x%016xull' % q for q in w[i:i + 4]) + ',\n')
        h.write('};\n')
    h.write('enum { %s, PG_K_TOTALE };\n' % ', '.join('PG_K_' + k for k in kern))
    h.write('static const PgKernel kPgKernel[PG_K_TOTALE] = {\n' + ''.join('  { "%s", kPg_%s, %d, %d, %d },\n' % (k, k, len(w), regs, np_) for k, (w, regs, np_) in kern.items()) + '};\n')
print('scritto out_04/pg_kernel_03.h (%d programmi)' % len(kern))
