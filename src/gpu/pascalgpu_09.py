"""pascalgpu 09 – come la rev. 08 (Test 44), con la radice scalata già sotto 2^-100 (nel Test 44, tra 2^-126 e ~2^-120, il resto
x - s*s finiva tra i denormali: 0,086 % dei valori a 1 ulp). Rev. 08: come la rev. 07, con divisione e radice corrette nei casi speciali (0, infiniti, NaN, denormali) e una
correzione in più per la radice. Uso: import pascalgpu_09 as pg  (kext 0.29.0)"""
import array, ctypes, os, struct, sys
_D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, _D)
import pascalgpu as _p1, pascalgpu_04 as _p4, pascalgpu_07 as _p7, pascalgpu_08 as _p8
from pascalgpu import Nodo, _n, _ingressi, ErroreGpu, ingresso, fma
from pascalgpu_07 import radice, minimo, massimo, assoluto, exp2, log2, T, lavoro_riduzione, finale, Matrice
from pjob_06 import (S, NOP, EXIT, DATA2, assembla, bt, fl, ffma, iadd, iadd32i, ld, mov32i, s2r, shli, st, mufu, fmnmx, rro_ex2,
                     RCP, RSQ, SQRT, EX2, LG2, fsetp, fmul, se, LT, EQ, GE, NEU, libm)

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
            elif x.op == 'log2': r = mu(a[0], LG2)
            elif x.op == 'exp2':
                t = nuovo(); seq.append((rro_ex2(t, a[0]), S())); r = mu(t, EX2)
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

_p1.compila_mappa = compila_mappa; _p4.compila_mappa = compila_mappa; _p7.compila_mappa = compila_mappa; _p8.compila_mappa = compila_mappa

class Gpu(_p7.Gpu): pass
