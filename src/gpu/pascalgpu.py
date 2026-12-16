"""pascalgpu 01 – usare la GTX 1050 come motore di calcolo da un programma Python (kext PascalPost 0.26.0, sessione aperta).

    import pascalgpu as pg
    with pg.Gpu() as g:                                   # serve sudo e una sessione aperta (gpu_apri.sh)
        x, y = pg.ingresso(0), pg.ingresso(1)
        r = g.mappa(2.0 * x * x + y - 1.5, a, b)          # a, b: array('f'); calcola elemento per elemento
        c = g.matmul(A, B, righe, interno, colonne)       # prodotto di matrici float32, per righe

Precisione: float32 con FMA (una sola somma o prodotto = FMA con 1 o 0). Le moltiplicazioni sommano +0: un risultato -0 diventa +0.
Limite: 64 MiB di dati per lavoro, 10 s. Solo VRAM: i programmi non vedono la RAM del Mac."""
import array, ctypes, hashlib, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pjob_03 import (S, NOP, EXIT, DATA2, assembla, bra_p0, bt, ffma, iadd, iadd32i, isetp_ne0, ld, mov32i, pad3, s2r, salto, shli, st)

class ErroreGpu(Exception): pass

# ---------------------------------------------------------------- espressioni
class Nodo:
    def __init__(s, op, *a): s.op, s.a = op, a
    def __add__(s, o): return Nodo('+', s, _n(o))
    __radd__ = __add__
    def __sub__(s, o): return Nodo('-', s, _n(o))
    def __rsub__(s, o): return Nodo('-', _n(o), s)
    def __mul__(s, o): return Nodo('*', s, _n(o))
    __rmul__ = __mul__
    def __neg__(s): return Nodo('-', _n(0.0), s)
def _n(v): return v if isinstance(v, Nodo) else Nodo('c', float(v))
def ingresso(i): return Nodo('in', i)
def fma(a, b, c): return Nodo('fma', _n(a), _n(b), _n(c))

def _ingressi(n, s):
    if n.op == 'in': s.add(n.a[0])
    else:
        for x in n.a:
            if isinstance(x, Nodo): _ingressi(x, s)
    return s

def compila_mappa(expr, n, base):
    """Programma per R[i] = expr(A0[i], A1[i], ...); base: indirizzi [ingresso 0, 1, ..., uscita]."""
    nin = len(base) - 1
    assert sorted(_ingressi(expr, set())) == list(range(nin)), 'ingressi non consecutivi'
    assert nin <= 8
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (shli(2, 1, 7), S(wt=2)), (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S())]
    for k, b in enumerate(base):                       # indirizzi a 64 bit in R4:5, R6:7, ...
        seq += [(iadd32i(4 + 2 * k, 2, b), S()), (mov32i(5 + 2 * k, 0), S())]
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
    def emetti(x):
        if id(x) in memo: return memo[id(x)]
        if x.op == 'in': r = reg0 + x.a[0]
        elif x.op == 'c': r = 255 if bt(x.a[0]) == 0 else cost(x.a[0])
        else:
            a = [emetti(y) for y in x.a]; r = nuovo()
            if x.op == '+': seq.append((ffma(r, a[0], cost(1.0), a[1]), S()))
            elif x.op == '-': seq.append((ffma(r, a[1], cost(1.0), a[0], 1), S()))      # a1*(-1) + a0
            elif x.op == '*': seq.append((ffma(r, a[0], a[1], 255), S()))
            else: seq.append((ffma(r, a[0], a[1], a[2]), S()))
        memo[id(x)] = r
        return r
    r = emetti(expr)
    seq += [(st(4 + 2 * nin, r), S()), (EXIT, S())]
    return assembla(seq), max(prossimo[0], 32)

def _log2(v): 
    assert v > 0 and v & (v - 1) == 0; return v.bit_length() - 1
def _pot2(v): return 1 << max(v - 1, 0).bit_length()

def compila_matmul(interno, K2, N2, A, B, R):
    """R[r][c] = somma_k A[r][k]*B[k][c] nell'ordine k = 0..interno-1 con FMA; righe = CTAID.y, colonna = CTAID.x*32 + TID.x."""
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (s2r(3, 0x26), S(wr=2)),
           (shli(2, 1, 5), S(wt=2)), (iadd(2, 2, 0), S(wt=1)), (shli(2, 2, 2), S()),
           (shli(10, 3, _log2(K2) + 2), S(wt=4)), (iadd32i(4, 10, A), S()), (mov32i(5, 0), S()),
           (iadd32i(6, 2, B), S()), (mov32i(7, 0), S()), (shli(11, 3, _log2(N2) + 2), S()),
           (iadd(11, 11, 2), S()), (iadd32i(8, 11, R), S()), (mov32i(9, 0), S()),
           (mov32i(12, 0), S()), (mov32i(13, interno), S())]
    pad3(seq); top = len(seq)
    seq += [(ld(14, 4), S(wr=0, rd=2)), (ld(15, 6), S(wr=1, rd=3)), (ffma(12, 14, 15, 12), S(wt=3)),
            (iadd32i(4, 4, 4), S(wt=4)), (iadd32i(6, 6, N2 * 4), S(wt=8)), (iadd32i(13, 13, -1), S()), (isetp_ne0(13), S())]
    i = len(seq); seq.append((bra_p0(salto(seq, i, top)), S()))
    seq += [(st(8, 12), S()), (EXIT, S())]
    return assembla(seq)

def pjob(words, data, init, ooff, olen, grid, block, regs, tmo=10000):
    code = struct.pack('<%dQ' % len(words), *words); body = code + init; h = bytearray(128)
    if data > 0x4000000: raise ErroreGpu('più di 64 MiB di dati')
    struct.pack_into('<4I', h, 0, 0x424f4a50, 2, 128 + len(body), 128); h[16:48] = hashlib.sha256(body).digest()
    struct.pack_into('<14I', h, 48, *grid, *block, regs, len(code), data, len(init), ooff, olen, 0, tmo)
    return bytes(h) + body

# ---------------------------------------------------------------- preparazione dei lavori (senza GPU)
def lavoro_mappa(expr, *vettori):
    expr = _n(expr); n = len(vettori[0]) if vettori else 0
    if not n or any(len(v) != n for v in vettori): raise ErroreGpu('vettori vuoti o di lunghezza diversa')
    nt = -(-n // 128) * 128                              # thread arrotondati a gruppi da 128
    if nt // 128 > 65535: raise ErroreGpu('troppi elementi (massimo 8388480)')
    passo = (4 * nt + 0xfff) & ~0xfff
    base = [DATA2 + k * passo for k in range(len(vettori) + 1)]
    words, regs = compila_mappa(expr, n, base)
    init = b''.join(array.array('f', v).tobytes().ljust(passo, b'\0') for v in vettori)
    return pjob(words, len(init) + passo, init, len(init), 4 * n, (nt // 128, 1, 1), (128, 1, 1), min(regs, 64))

def lavoro_matmul(A, B, righe, interno, colonne):
    if len(A) != righe * interno or len(B) != interno * colonne: raise ErroreGpu('dimensioni delle matrici errate')
    K2, N2 = _pot2(interno), max(32, _pot2(colonne))
    if righe > 65535 or N2 // 32 > 65535: raise ErroreGpu('matrice troppo grande')
    pag = lambda v: (v + 0xfff) & ~0xfff
    sa, sb, sr = pag(4 * righe * K2), pag(4 * interno * N2), pag(4 * righe * N2)
    words = compila_matmul(interno, K2, N2, DATA2, DATA2 + sa, DATA2 + sa + sb)
    fa = array.array('f', A); fb = array.array('f', B)
    ia = b''.join(fa[r * interno:(r + 1) * interno].tobytes().ljust(4 * K2, b'\0') for r in range(righe)).ljust(sa, b'\0')
    ib = b''.join(fb[k * colonne:(k + 1) * colonne].tobytes().ljust(4 * N2, b'\0') for k in range(interno)).ljust(sb, b'\0')
    return pjob(words, sa + sb + sr, ia + ib, sa + sb, 4 * righe * N2, (N2 // 32, righe, 1), (32, 1, 1), 16), N2

# ---------------------------------------------------------------- collegamento al kext (IOKit)
class Gpu:
    def __init__(s):
        k = s.k = ctypes.CDLL('/System/Library/Frameworks/IOKit.framework/IOKit')
        k.IOServiceMatching.restype = ctypes.c_void_p; k.IOServiceMatching.argtypes = [ctypes.c_char_p]
        k.IOServiceGetMatchingService.restype = ctypes.c_uint32; k.IOServiceGetMatchingService.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
        k.IOServiceOpen.argtypes = [ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32)]
        k.IOConnectCallMethod.argtypes = [ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_size_t,
                                          ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32), ctypes.c_void_p, ctypes.POINTER(ctypes.c_size_t)]
        k.IOServiceClose.argtypes = [ctypes.c_uint32]; s.c = None; s.ns = 0
    def __enter__(s):
        if os.geteuid() != 0: raise ErroreGpu('serve sudo')
        svc = s.k.IOServiceGetMatchingService(0, s.k.IOServiceMatching(b'PascalPost'))
        if not svc: raise ErroreGpu('kext PascalPost non caricato')
        task = ctypes.c_uint32.in_dll(ctypes.CDLL(None), 'mach_task_self_').value
        c = ctypes.c_uint32()
        r = s.k.IOServiceOpen(svc, task, 0, ctypes.byref(c))
        if r: raise ErroreGpu('kext occupato o non disponibile (0x%x)' % (r & 0xffffffff))
        s.c = c.value
        try:
            if s.stato()[0] != 1: raise ErroreGpu('sessione non aperta: usare gpu_apri.sh (se è bloccata: reset)')
        except BaseException:
            s.__exit__(); raise
        return s
    def __exit__(s, *a):
        if s.c: s.k.IOServiceClose(s.c); s.c = None
    def _chiama(s, sel, dati, nout, nscal):
        out = (ctypes.c_uint64 * 8)(); n = ctypes.c_uint32(nscal)
        res = ctypes.create_string_buffer(nout) if nout else None; ol = ctypes.c_size_t(nout)
        r = s.k.IOConnectCallMethod(s.c, sel, None, 0, dati, len(dati) if dati else 0, out, ctypes.byref(n), res, ctypes.byref(ol) if nout else None)
        return r & 0xffffffff, list(out[:nscal]), res
    def stato(s):
        r, v, _ = s._chiama(9, None, 0, 4)
        if r: raise ErroreGpu('stato: 0x%x' % r)
        return v
    def lancia(s, lavoro):
        """Esegue un .pjob (bytes) e restituisce i byte di uscita; s.ns = nanosecondi GPU."""
        nout = struct.unpack_from('<I', lavoro, 92)[0]
        r, v, res = s._chiama(7, lavoro, nout, 4)
        if r: raise ErroreGpu({0xe00002cd: 'sessione non aperta', 0xe00002d8: 'sessione bloccata: serve reset', 0xe00002c2: 'lavoro non valido',
                               0xe00002e2: 'firma del lavoro errata', 0xe00002be: 'GPU troppo calda o risorse finite',
                               0xe00002d5: 'occupato'}.get(r, 'errore') + ' (0x%x)' % r)
        if v[1]: raise ErroreGpu({1: 'tempo scaduto', 2: 'errore della GPU', 3: 'tempi incoerenti', 4: 'copia fallita'}.get(v[1], '?') +
                                 (': sessione bloccata, serve reset' if v[1] != 3 else ''))
        s.ns = v[0]
        return memoryview(res).cast('B')[:nout]
    def mappa(s, expr, *vettori):
        r = array.array('f'); r.frombytes(s.lancia(lavoro_mappa(expr, *vettori))); return r
    def matmul(s, A, B, righe, interno, colonne):
        job, N2 = lavoro_matmul(A, B, righe, interno, colonne)
        f = array.array('f'); f.frombytes(s.lancia(job))
        if N2 == colonne: return f
        out = array.array('f')
        for r in range(righe): out.extend(f[r * N2:r * N2 + colonne])
        return out
