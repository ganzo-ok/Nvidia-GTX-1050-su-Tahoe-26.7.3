"""pascalgpu 10 – come la rev. 09, con exp2 e log2 calcolati con FFMA (senza MUFU.EX2/LG2 approssimati): da misurare (Test 48).
Uso: import pascalgpu_10 as pg
Rev. 09: come la rev. 08 (Test 44), con la radice scalata già sotto 2^-100 (nel Test 44, tra 2^-126 e ~2^-120, il resto
x - s*s finiva tra i denormali: 0,086 % dei valori a 1 ulp). Rev. 08: come la rev. 07, con divisione e radice corrette nei casi speciali (0, infiniti, NaN, denormali) e una
correzione in più per la radice.   (kext 0.29.0)"""
import array, ctypes, os, struct, sys
_D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, _D)
import pascalgpu as _p1, pascalgpu_04 as _p4, pascalgpu_07 as _p7, pascalgpu_08 as _p8, pascalgpu_09 as _p9
from pascalgpu import Nodo, _n, _ingressi, ErroreGpu, ingresso, fma
from pascalgpu_07 import radice, minimo, massimo, assoluto, exp2, log2, T, lavoro_riduzione, finale, Matrice
from pjob_07 import shri
from pjob_06 import (S, NOP, EXIT, DATA2, assembla, bt, fl, ffma, iadd, iadd32i, ld, mov32i, s2r, shli, st, mufu, fmnmx, rro_ex2,
                     RCP, RSQ, SQRT, EX2, LG2, fsetp, fmul, se, LT, EQ, GE, NEU, libm)

EXP2C = [1.3215486660556053e-06, 1.5252733646775596e-05, 0.0001540352968731895, 0.0013333557872101665, 0.009618128649890423, 0.05550410971045494, 0.24022650718688965, 0.6931471824645996, 1.0]          # ln2^k/k!, k = 8..0 (float32)
LOGC = [0.09090909361839294, 0.1111111119389534, 0.1428571492433548, 0.20000000298023224, 0.3333333432674408, 1.0]           # 1/11, 1/9, ..., 1
DUE_LN2 = (2.885390043258667, 3.851926067000022e-08)   # 2/ln2 = alto + basso

def compila_mappa(expr, n, base):
    """rev. 08: / e radice con i casi speciali (0, infiniti, NaN, denormali) trattati a parte"""
    nin = len(base) - 1
    assert sorted(_ingressi(expr, set())) == list(range(nin)), 'ingressi non consecutivi'
    assert nin <= 8
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 7), S(wt=2)), (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S())]
    for k, b in enumerate(base): seq += [(iadd32i(4 + 2 * k, 2, b), S()), (mov32i(5 + 2 * k, 0), S())]
    reg0 = 24
    for k in range(nin): seq.append((ld(reg0 + k, 4 + 2 * k), S(wr=k % 5)))
    seq.append((NOP, S(wt=0x1f)))
    prossimo = [reg0 + nin]; const = {}; memo = {}
    def nuovo():
        r = prossimo[0]; prossimo[0] += 1
        if r > 62: raise ErroreGpu('espressione troppo lunga: troppi registri')
        return r
    def cost(v):
        b = bt(v)
        if b not in const: const[b] = nuovo(); seq.append((mov32i(const[b], b), S()))
        return const[b]
    def mu(a, op):                                       # latenza variabile: barriera 5 e attesa
        r = nuovo(); seq.append((mufu(r, a, op), S(wr=5))); seq.append((NOP, S(wt=0x20))); return r
    def emetti(x):
        if id(x) in memo: return memo[id(x)]
        if x.op == 'in': r = reg0 + x.a[0]
        elif x.op == 'c': r = 255 if bt(x.a[0]) == 0 else cost(x.a[0])
        else:
            a = [emetti(y) for y in x.a]
            if x.op == '/':
                # 1) |y| fuori da [2^-126, 2^126) (o x molto piccolo): x e y moltiplicati per 2^64 o 2^-64 (il quoziente non cambia)
                one = cost(1.0); xs, ys = nuovo(), nuovo()
                seq.extend([(iadd(xs, a[0], 255), S()), (iadd(ys, a[1], 255), S()),
                        # x molto piccolo (|x| < 2^-100) e |y| < 2^60: anche qui per 2^64, perche' il resto x - q*y non perda cifre
                        (fsetp(4, a[0], cost(2.0 ** -100), LT, absa=1), S()), (fsetp(4, a[1], cost(2.0 ** 60), LT, absa=1, bop=0, psrc=4), S()),
                        (fsetp(1, a[1], cost(2.0 ** -126), LT, absa=1, bop=1, psrc=4), S()), (fsetp(2, a[1], cost(2.0 ** 126), GE, absa=1), S()),
                        (se(1, fmul(ys, a[1], cost(2.0 ** 64))), S()), (se(1, fmul(xs, a[0], cost(2.0 ** 64))), S()),
                        (se(2, fmul(ys, a[1], cost(2.0 ** -64))), S()), (se(2, fmul(xs, a[0], cost(2.0 ** -64))), S())])
                # 2) via veloce (come la rev. 07, con FMUL per il segno)
                r0 = mu(ys, RCP)
                e0 = nuovo(); seq.append((ffma(e0, ys, r0, one, 1), S()))
                r1 = nuovo(); seq.append((ffma(r1, e0, r0, r0), S()))
                q0 = nuovo(); seq.append((fmul(q0, xs, r1), S()))
                e1 = nuovo(); seq.append((ffma(e1, q0, ys, xs, 1), S()))
                r = nuovo(); seq.append((ffma(r, e1, r1, q0), S()))
                # 3) risultato NaN (0, infiniti, NaN, trabocco) o x = 0: q = x * (1/y), che da' inf, 0 o NaN con il segno giusto
                seq.extend([(fsetp(3, r, r, NEU), S()), (fsetp(3, xs, 255, EQ, bop=1, psrc=3), S()), (se(3, fmul(r, xs, r0)), S())])
            elif x.op == 'sqrt':
                xs = nuovo(); seq.extend([(iadd(xs, a[0], 255), S()), (fsetp(1, a[0], cost(2.0 ** -100), LT, absa=1), S()),
                                      (se(1, fmul(xs, a[0], cost(2.0 ** 64))), S())])          # |x| < 2^-100: radice(x·2^64) = radice(x)·2^32
                s0 = mu(xs, SQRT); t = mu(xs, RSQ)
                e = nuovo(); seq.append((ffma(e, s0, s0, xs, 1), S()))                        # x - s0*s0
                h = nuovo(); seq.append((fmul(h, t, cost(0.5)), S()))
                r = nuovo(); seq.append((ffma(r, e, h, s0), S()))
                seq.extend([(fsetp(2, r, r, NEU), S()), (se(2, iadd(r, s0, 255)), S()),           # 0, infinito, negativi: resta s0
                        (se(1, fmul(r, r, cost(2.0 ** -32))), S())])
            elif x.op == 'exp2':                       # rev. 10: x = n + f, 2^f con polinomio (grado 8), 2^n in due meta' (denormali)
                one = cost(1.0); MAG = cost(12582912.0); xc, t, nf, f_, h, t1, n1, n2, t2 = [nuovo() for _ in range(9)]
                seq.extend([(fmnmx(xc, a[0], cost(128.0), 0), S()), (fmnmx(xc, xc, cost(-150.0), 1), S()),
                            (ffma(t, xc, one, MAG), S()), (ffma(nf, MAG, one, t, 1), S()), (ffma(f_, nf, one, xc, 1), S()),
                            (fmul(h, xc, cost(0.5)), S()), (ffma(t1, h, one, MAG), S()), (ffma(n1, MAG, one, t1, 1), S()),
                            (ffma(n2, n1, one, nf, 1), S()), (ffma(t2, n2, one, MAG), S()),
                            (iadd32i(t1, t1, (127 - 0x4b400000) & 0xffffffff), S()), (shli(t1, t1, 23), S()),     # 2^n1
                            (iadd32i(t2, t2, (127 - 0x4b400000) & 0xffffffff), S()), (shli(t2, t2, 23), S())])    # 2^n2
                p_ = nuovo(); seq.append((mov32i(p_, bt(EXP2C[0])), S()))
                for c_ in EXP2C[1:]: seq.append((ffma(p_, p_, f_, cost(c_)), S()))
                r = nuovo(); seq.extend([(fmul(r, p_, t1), S()), (fmul(r, r, t2), S()),
                                         (fsetp(5, a[0], a[0], NEU), S()), (se(5, iadd(r, a[0], 255)), S())])                 # NaN resta NaN
            elif x.op == 'log2':                       # rev. 10: x = m * 2^e, m in [0.707, 1.414); log2(m) = 2 atanh(t)/ln2, t = (m-1)/(m+1)
                one = cost(1.0); MAG = cost(12582912.0); xs, cc, i_, e_, mb, ef, num, den = [nuovo() for _ in range(8)]
                seq.extend([(iadd(xs, a[0], 255), S()), (iadd(cc, 255, 255), S()),
                            (fsetp(1, a[0], cost(2.0 ** -126), LT, absa=1), S()),
                            (se(1, fmul(xs, a[0], cost(2.0 ** 24))), S()), (se(1, iadd(cc, cost(-24.0), 255)), S()),
                            (iadd32i(i_, xs, (-0x3f3504f3) & 0xffffffff), S()), (shri(e_, i_, 23), S()), (shli(i_, e_, 23), S()),
                            (iadd(mb, xs, i_, 1), S()),                                                       # m = x / 2^e
                            (iadd32i(e_, e_, 0x4b400000), S()), (ffma(ef, MAG, one, e_, 1), S()), (ffma(ef, cc, one, ef), S()),
                            (ffma(num, one, one, mb, 1), S()), (ffma(den, mb, one, one), S())])
                r0 = mu(den, RCP); e0, r1, q0, e1, tq, t2, s_ = [nuovo() for _ in range(7)]
                seq.extend([(ffma(e0, den, r0, one, 1), S()), (ffma(r1, e0, r0, r0), S()), (fmul(q0, num, r1), S()),
                            (ffma(e1, q0, den, num, 1), S()), (ffma(tq, e1, r1, q0), S()), (fmul(t2, tq, tq), S())])
                # resto della divisione, compresa la parte di m+1 persa nell'arrotondamento: t = tq + tlo
                rr, dm1, dlo, tlo, c1, cor, ts, X = [nuovo() for _ in range(8)]
                seq.extend([(ffma(rr, tq, den, num, 1), S()), (ffma(dm1, one, one, den, 1), S()), (ffma(dlo, dm1, one, mb, 1), S()),
                            (ffma(rr, tq, dlo, rr, 1), S()), (fmul(tlo, rr, r1), S()), (mov32i(s_, bt(LOGC[0])), S())])
                for c_ in LOGC[1:-1]: seq.append((ffma(s_, s_, t2, cost(c_)), S()))          # 1/3 + t^2/5 + ...
                hi, lo = DUE_LN2
                l_ = nuovo(); r = nuovo()
                seq.extend([(fmul(c1, t2, s_), S()), (fmul(cor, c1, tq), S()), (ffma(ts, tlo, one, cor), S()),
                            (fmul(X, ts, cost(hi)), S()), (ffma(X, tq, cost(lo), X), S()), (ffma(l_, tq, cost(hi), X), S()),   # (2/ln2)(tq + tlo + cor)
                            (ffma(r, l_, one, ef), S()),
                            (fsetp(2, a[0], 255, LT), S()), (fsetp(2, a[0], a[0], NEU, bop=1, psrc=2), S()), (se(2, mov32i(r, 0x7fc00000)), S()),
                            (fsetp(3, a[0], 255, EQ), S()), (se(3, mov32i(r, 0xff800000)), S()),
                            (fsetp(4, a[0], cost(float('inf')), EQ), S()), (se(4, iadd(r, a[0], 255)), S())])
            else:
                r = nuovo()
                if x.op == '+': seq.append((ffma(r, a[0], cost(1.0), a[1]), S()))
                elif x.op == '-': seq.append((ffma(r, a[1], cost(1.0), a[0], 1), S()))
                elif x.op == '*': seq.append((ffma(r, a[0], a[1], 255), S()))
                elif x.op == 'fma': seq.append((ffma(r, a[0], a[1], a[2]), S()))
                elif x.op == 'min': seq.append((fmnmx(r, a[0], a[1], 0), S()))
                elif x.op == 'max': seq.append((fmnmx(r, a[0], a[1], 1), S()))
                elif x.op == 'abs': seq.append((fmnmx(r, a[0], a[0], 0, 1), S()))
                else: raise ErroreGpu('operazione sconosciuta: %s' % x.op)
        memo[id(x)] = r
        return r
    r = emetti(expr)
    seq += [(st(4 + 2 * nin, r), S()), (EXIT, S())]
    return assembla(seq), max(prossimo[0], 32)

_p1.compila_mappa = compila_mappa; _p4.compila_mappa = compila_mappa; _p7.compila_mappa = compila_mappa; _p8.compila_mappa = compila_mappa; _p9.compila_mappa = compila_mappa

class Gpu(_p7.Gpu): pass
