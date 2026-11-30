"""pascalgpu 07 – come la rev. 06 (kext 0.29.0), con altre funzioni (ANALISI_34). Uso: import pascalgpu_07 as pg

    x, y = pg.ingresso(0), pg.ingresso(1)
    g.mappa(x / y + pg.radice(x), a, b); g.mappa(pg.massimo(x, 0.0), a); g.mappa(pg.assoluto(x - y), a, b)
    g.somma(v); g.punto(a, b); g.massimo_di(v); g.minimo_di(v)

Divisione: 1/y approssimato (MUFU.RCP) + 2 correzioni FFMA; radice: MUFU.SQRT; exp2/log2: MUFU approssimati.
La loro precisione si misura nel Test 43; con y = 0 o x < 0 il risultato va controllato (NON garantito).
Riduzioni: 16384 somme parziali sulla GPU in ordine fisso, poi la CPU le somma in ordine: risultato ripetibile."""
import array, ctypes, os, struct, sys
_D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, _D)
import pascalgpu as _p1, pascalgpu_04 as _p4, pascalgpu_06 as _p6
from pascalgpu import Nodo, _n, _ingressi, ErroreGpu, ingresso, fma
from pascalgpu_04 import Lavoro, _l, _f32, _ind
from pascalgpu_06 import Matrice
from pjob_05 import (S, NOP, EXIT, DATA2, assembla, bra_p0, bt, fl, ffma, iadd, iadd32i, isetp_ne0, ld, mov32i, pad3, s2r, salto, shli, st,
                     mufu, fmnmx, rro_ex2, RCP, SQRT, EX2, LG2, libm)

def _div(s, o): return Nodo('/', s, _n(o))
def _rdiv(s, o): return Nodo('/', _n(o), s)
Nodo.__truediv__ = _div; Nodo.__rtruediv__ = _rdiv
def radice(x): return Nodo('sqrt', _n(x))
def minimo(a, b): return Nodo('min', _n(a), _n(b))
def massimo(a, b): return Nodo('max', _n(a), _n(b))
def assoluto(x): return Nodo('abs', _n(x))
def exp2(x): return Nodo('exp2', _n(x))
def log2(x): return Nodo('log2', _n(x))

def compila_mappa(expr, n, base):
    """come pascalgpu.compila_mappa, con / sqrt min max abs exp2 log2"""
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
                one = cost(1.0); r0 = mu(a[1], RCP)
                e0 = nuovo(); seq.append((ffma(e0, a[1], r0, one, 1), S()))       # 1 - y*r0
                r1 = nuovo(); seq.append((ffma(r1, e0, r0, r0), S()))
                q0 = nuovo(); seq.append((ffma(q0, a[0], r1, 255), S()))
                e1 = nuovo(); seq.append((ffma(e1, q0, a[1], a[0], 1), S()))      # x - q0*y
                r = nuovo(); seq.append((ffma(r, e1, r1, q0), S()))
            elif x.op == 'sqrt': r = mu(a[0], SQRT)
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

_p1.compila_mappa = compila_mappa; _p4.compila_mappa = compila_mappa      # mappa() della rev. 04 usa questo compilatore

T = 16384                                                # thread delle riduzioni: 128 gruppi da 128
def compila_riduzione(op, giri, A, B, R):
    """op 'somma' | 'punto' | 'max' | 'min'. Thread g: acc = v[g] (punto: a[g]*b[g]+0), poi i = 1..giri-1 in ordine; R[g] = acc."""
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 7), S(wt=3)), (iadd(2, 2, 0), S()), (shli(2, 2, 2), S()),
           (iadd32i(4, 2, A), S()), (mov32i(5, 0), S()), (iadd32i(6, 2, B), S()), (mov32i(7, 0), S()),
           (iadd32i(8, 2, R), S()), (mov32i(9, 0), S()), (mov32i(11, bt(1.0)), S())]
    seq.append((ld(12, 4), S(wr=0)))
    if op == 'punto': seq += [(ld(13, 6), S(wr=1)), (NOP, S(wt=3)), (ffma(12, 12, 13, 255), S())]
    else: seq.append((NOP, S(wt=1)))
    if giri > 1:
        seq += [(mov32i(10, giri - 1), S())]; pad3(seq); top = len(seq)
        seq += [(iadd32i(4, 4, T * 4), S()), (iadd32i(6, 6, T * 4), S()), (ld(14, 4), S(wr=0))]
        if op == 'punto': seq += [(ld(15, 6), S(wr=1)), (NOP, S(wt=3)), (ffma(12, 14, 15, 12), S())]
        else:
            seq.append((NOP, S(wt=1)))
            seq.append(({'somma': ffma(12, 14, 11, 12), 'max': fmnmx(12, 12, 14, 1), 'min': fmnmx(12, 12, 14, 0)}[op], S()))
        seq += [(iadd32i(10, 10, -1), S()), (isetp_ne0(10), S())]
        i = len(seq); seq.append((bra_p0(salto(seq, i, top)), S()))
    seq += [(st(8, 12), S()), (EXIT, S())]
    return assembla(seq)

def lavoro_riduzione(op, a, b=None):
    a = _f32(a); n = len(a)
    if not n or (op == 'punto' and (b is None or len(b) != n)): raise ErroreGpu('vettori vuoti o di lunghezza diversa')
    giri = -(-n // T); passo = (4 * giri * T + 0xfff) & ~0xfff; nv = 2 if op == 'punto' else 1
    if passo * nv + 4 * T > 0x4000000: raise ErroreGpu('più di 64 MiB di dati')
    w = Lavoro(compila_riduzione(op, giri, DATA2, DATA2 + passo, DATA2 + passo * nv), passo * nv + 4 * T, passo * nv, passo * nv, 4 * T,
               (T // 128, 1, 1), (128, 1, 1), 16)
    riemp = 0.0 if op in ('somma', 'punto') else a[0]          # neutro: 0 per somme, il primo valore per max/min
    for k, v in enumerate([a] + ([_f32(b)] if op == 'punto' else [])):
        _l.prep_righe(_ind(v), w.dati + k * passo, 1, n, n, n)
        if giri * T > n:
            coda = array.array('f', [riemp]) * (giri * T - n); _l.prep_righe(_ind(coda), w.dati + k * passo + 4 * n, 1, len(coda), len(coda), len(coda))
    return w

def finale(op, parziali):
    """ultimo passo sulla CPU, in ordine, in float32 (stesse regole del passo GPU)"""
    acc = parziali[0]
    for p in parziali[1:]:
        if op in ('somma', 'punto'): acc = libm.fmaf(p, 1.0, acc)
        elif op == 'max': acc = acc if p != p else p if acc != acc else max(acc, p)
        else: acc = acc if p != p else p if acc != acc else min(acc, p)
    return fl(bt(acc))

class Gpu(_p6.Gpu):
    def _riduci(s, op, a, b=None):
        p = s._esegui(lambda: lavoro_riduzione(op, a, b)); return finale(op, p)
    def somma(s, v): return s._riduci('somma', v)
    def punto(s, a, b): return s._riduci('punto', a, b)
    def massimo_di(s, v): return s._riduci('max', v)
    def minimo_di(s, v): return s._riduci('min', v)
