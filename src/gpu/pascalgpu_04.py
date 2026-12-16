"""pascalgpu 04 – come la rev. 03, con lavori versione 3 (kext 0.27.0: i dati non sono firmati). Uso: import pascalgpu_04 as pg
Stessi programmi GPU della rev. 02. g.tempi: secondi di preparazione, SHA-256, chiamata al kext (compreso il calcolo), risultato."""
import array, ctypes, hashlib, mmap, os, struct, sys, time
_D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, _D)
import pascalgpu_02 as _p2
from pascalgpu import ErroreGpu, ingresso, fma, compila_mappa, _ingressi, _n, _pot2
from pascalgpu_02 import compila_matmul, DATA2
_l = ctypes.CDLL(os.path.join(_D, 'out_02/libprep.dylib')); _v, _g = ctypes.c_void_p, ctypes.c_long
_l.prep_trasposta.argtypes = [_v, _v, _g, _g, _g]; _l.prep_righe.argtypes = [_v, _v, _g, _g, _g, _g]; _l.prep_sha.argtypes = [_v, ctypes.c_size_t, _v]
for _f in (_l.prep_trasposta, _l.prep_righe, _l.prep_sha): _f.restype = None

def _f32(v): return v if isinstance(v, array.array) and v.typecode == 'f' else array.array('f', v)
def _ind(v): return v.buffer_info()[0]                    # indirizzo; il chiamante tiene vivo l'array

class Lavoro:
    """Un .pjob v3 in memoria anonima (parte da zero, quindi i riempimenti sono gia' a posto)."""
    def __init__(s, words, data, init, ooff, olen, grid, block, regs, tmo=10000):
        if data > 0x4000000: raise ErroreGpu('più di 64 MiB di dati')
        code = struct.pack('<%dQ' % len(words), *words); s.lung = 128 + len(code) + init; s.olen = olen
        s.m = mmap.mmap(-1, s.lung); s.buf = (ctypes.c_char * s.lung).from_buffer(s.m); s.base = ctypes.addressof(s.buf); s.dati = s.base + 128 + len(code)
        s.m[128:128 + len(code)] = code
        struct.pack_into('<4I', s.m, 0, 0x424f4a50, 3, s.lung, 128)
        struct.pack_into('<14I', s.m, 48, *grid, *block, regs, len(code), data, init, ooff, olen, 0, tmo)
    def firma(s):                                         # intestazione (firma a zero) + codice; i dati sono esclusi
        s.m[16:48] = bytes(32); ncode = s.dati - s.base; s.m[16:48] = hashlib.sha256(s.m[:ncode]).digest(); return s
    def bytes(s): return s.m[:s.lung]

def lavoro_mappa(expr, *vettori):
    expr = _n(expr); n = len(vettori[0]) if vettori else 0
    if not n or any(len(v) != n for v in vettori): raise ErroreGpu('vettori vuoti o di lunghezza diversa')
    nt = -(-n // 128) * 128
    if nt // 128 > 65535: raise ErroreGpu('troppi elementi (massimo 8388480)')
    passo = (4 * nt + 0xfff) & ~0xfff; nv = len(vettori)
    words, regs = compila_mappa(expr, n, [DATA2 + k * passo for k in range(nv + 1)])
    w = Lavoro(words, passo * (nv + 1), passo * nv, passo * nv, 4 * n, (nt // 128, 1, 1), (128, 1, 1), min(regs, 64))
    for k, v in enumerate(vettori):
        v = _f32(v); _l.prep_righe(_ind(v), w.dati + k * passo, 1, n, n, n)
    return w

def lavoro_matmul(A, B, righe, interno, colonne):
    if min(righe, interno, colonne) < 1 or len(A) != righe * interno or len(B) != interno * colonne: raise ErroreGpu('dimensioni delle matrici errate')
    M2, N2 = (righe + 7) & ~7, max(128, _pot2(colonne))
    if M2 // 8 > 65535 or N2 // 128 > 65535: raise ErroreGpu('matrice troppo grande')
    pag = lambda v: (v + 0xfff) & ~0xfff
    sa, sb, sr = pag(4 * interno * M2), pag(4 * interno * N2), pag(4 * M2 * N2)
    if sa + sb + sr > 0x4000000: raise ErroreGpu('più di 64 MiB di dati')
    w = Lavoro(compila_matmul(interno, M2, N2, DATA2, DATA2 + sa, DATA2 + sa + sb), sa + sb + sr, sa + sb, sa + sb, 4 * righe * N2,
               (M2 // 8, N2 // 128, 1), (32, 1, 1), 64)
    A, B = _f32(A), _f32(B)
    _l.prep_trasposta(_ind(A), w.dati, righe, interno, M2)
    _l.prep_righe(_ind(B), w.dati + sa, interno, colonne, colonne, N2)
    return w, N2

def compatta(f, righe, colonne, N2):
    if N2 == colonne: return f
    out = array.array('f', bytes(4 * righe * colonne)); _l.prep_righe(_ind(f), _ind(out), righe, colonne, N2, colonne); return out

class Gpu(_p2.Gpu):
    tempi = {}
    def _esegui(s, crea):
        t0 = time.time(); w = crea(); t1 = time.time(); w.firma(); t2 = time.time()
        f = array.array('f', bytes(w.olen)); out = (ctypes.c_uint64 * 8)(); n = ctypes.c_uint32(4); ol = ctypes.c_size_t(w.olen)
        r = s.k.IOConnectCallMethod(s.c, 7, None, 0, w.base, w.lung, out, ctypes.byref(n), _ind(f), ctypes.byref(ol)) & 0xffffffff
        if r: raise ErroreGpu({0xe00002cd: 'sessione non aperta', 0xe00002d8: 'sessione bloccata: serve reset', 0xe00002c2: 'lavoro non valido',
                               0xe00002e2: 'firma del lavoro errata', 0xe00002be: 'GPU troppo calda o risorse finite', 0xe00002d5: 'occupato'}.get(r, 'errore') + ' (0x%x)' % r)
        if out[1]: raise ErroreGpu({1: 'tempo scaduto', 2: 'errore della GPU', 3: 'tempi incoerenti', 4: 'copia fallita'}.get(out[1], '?') +
                                   (': sessione bloccata, serve reset' if out[1] != 3 else ''))
        if ol.value != w.olen: raise ErroreGpu('risultato incompleto')
        s.ns = out[0]; s.tempi = {'prep': t1 - t0, 'sha': t2 - t1, 'kext': time.time() - t2}
        return f
    def mappa(s, expr, *vettori): return s._esegui(lambda: lavoro_mappa(expr, *vettori))
    def matmul(s, A, B, righe, interno, colonne):
        N2 = [0]
        def crea(): w, N2[0] = lavoro_matmul(A, B, righe, interno, colonne); return w
        f = s._esegui(crea); t = time.time(); f = compatta(f, righe, colonne, N2[0]); s.tempi['ris'] = time.time() - t
        return f
