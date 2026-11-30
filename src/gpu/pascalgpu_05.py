"""pascalgpu 05 – matrici che restano nella GPU (kext PascalPost 0.28.0, lavori versione 4; ANALISI_33). Uso: import pascalgpu_05 as pg

    with pg.Gpu() as g:
        A = g.carica(a, righe, interno)              # matrice nella GPU (resta finché la sessione è aperta)
        B = g.carica(b, interno, colonne)
        C = g.matmul(A, B, tieni=True)               # risultato nella GPU
        D = g.matmul(C, e_array, colonne=7)          # array e matrici si possono mescolare
        r = g.leggi(D)                               # array('f') per righe
        g.libera(A)

Le funzioni della rev. 04 restano (mappa, matmul con soli array). Una matrice nella GPU ha righe e passo arrotondati a potenze
di 2 (minimo 128). Se un lavoro fallisce la sessione si blocca e tutte le matrici nella GPU sono perse (serve reset)."""
import array, ctypes, os, struct, sys, time
_D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, _D)
import pascalgpu_04 as _p4
from pascalgpu_04 import ErroreGpu, ingresso, fma, Lavoro, _l, _f32, _ind, lavoro_mappa, compatta
from pascalgpu import _log2
from pascalgpu_02 import compila_matmul
from pjob_04 import S, EXIT, DATA2, assembla, iadd, iadd32i, ld, mov32i, s2r, shli, st
ZONA = 0x4000000; PAG = 0x1000
_p2 = lambda v: max(128, 1 << max(v - 1, 0).bit_length())

class Lavoro4(Lavoro):
    """.pjob v4: scrive init byte a ioff nella zona dati (il resto resta com'e'), legge olen byte a ooff."""
    def __init__(s, words, init, ioff, ooff, olen, grid, block, regs, tmo=10000):
        if ioff % PAG or init % PAG or ioff + init > ZONA or ooff + olen > ZONA: raise ErroreGpu('zona dati fuori dai limiti')
        Lavoro.__init__(s, words, ZONA, init, ooff, olen, grid, block, regs, tmo)
        struct.pack_into('<I', s.m, 4, 4); struct.pack_into('<2I', s.m, 104, ioff, 1)

_VUOTO = assembla([(EXIT, S())])
def compila_trasposta(Np, Mt, R, T):
    """T[k][r] = R[r][k]; R passo Np, T passo Mt (potenze di 2). r = CTAID.x*128 + TID.x, k = CTAID.y."""
    return assembla([(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (s2r(3, 0x26), S(wr=2, wt=0)), (shli(2, 1, 7), S(wt=2)),
        (iadd(2, 2, 0), S(wt=4)), (shli(10, 2, _log2(Np) + 2), S()), (shli(11, 3, 2), S()), (iadd(10, 10, 11), S()),
        (iadd32i(4, 10, R), S()), (mov32i(5, 0), S()), (shli(12, 3, _log2(Mt) + 2), S()), (shli(13, 2, 2), S()),
        (iadd(12, 12, 13), S()), (iadd32i(6, 12, T), S()), (mov32i(7, 0), S()),
        (ld(8, 4), S(wr=0)), (st(6, 8), S(wt=1)), (EXIT, S())])

class Matrice:
    def __init__(s, g, off, righe, colonne):
        s.g, s.gen, s.off, s.righe, s.colonne = g, g.gen, off, righe, colonne; s.Mp, s.Np = _p2(righe), _p2(colonne)
    @property
    def va(s): return DATA2 + s.off
    def __repr__(s): return 'Matrice(%dx%d nella GPU)' % (s.righe, s.colonne)

class Gpu(_p4.Gpu):
    def __enter__(s):
        _p4.Gpu.__enter__(s); s.gen = getattr(s, 'gen', 0) + 1; s.libero = [(0, ZONA)]; return s
    # ---------------------------------------------------------- zona dati
    def _prendi(s, n):
        n = (n + PAG - 1) & ~(PAG - 1)
        for i, (a, l) in enumerate(s.libero):
            if l >= n:
                s.libero[i] = (a + n, l - n)
                if not s.libero[i][1]: del s.libero[i]
                return a
        raise ErroreGpu('memoria della GPU finita (64 MiB)')
    def _rendi(s, a, n):
        n = (n + PAG - 1) & ~(PAG - 1); s.libero.append((a, n)); s.libero.sort(); m = []
        for x, l in s.libero:
            if m and m[-1][0] + m[-1][1] == x: m[-1] = (m[-1][0], m[-1][1] + l)
            else: m.append((x, l))
        s.libero = m
    def _valida(s, *mm):
        for m in mm:
            if isinstance(m, Matrice) and (m.g is not s or m.gen != s.gen or m.off is None): raise ErroreGpu('matrice non più valida')
    def nuova(s, righe, colonne):
        if min(righe, colonne) < 1 or max(righe, colonne) > 8192: raise ErroreGpu('dimensioni non valide')
        return Matrice(s, s._prendi(_p2(righe) * _p2(colonne) * 4), righe, colonne)
    def libera(s, m):
        s._valida(m); s._rendi(m.off, m.Mp * m.Np * 4); m.off = None
    # ---------------------------------------------------------- lavori v4
    def _kext(s, w, f):
        out = (ctypes.c_uint64 * 8)(); n = ctypes.c_uint32(4); ol = ctypes.c_size_t(w.olen)
        r = s.k.IOConnectCallMethod(s.c, 7, None, 0, w.base, w.lung, out, ctypes.byref(n), _ind(f) if w.olen else None,
                                    ctypes.byref(ol) if w.olen else None) & 0xffffffff
        return r, list(out[:4]), ol.value if w.olen else 0
    def _v4(s, w):
        w.firma(); f = array.array('f', bytes(w.olen)); t = time.time()
        try:
            r, out, ol = s._kext(w, f)
            if r: raise ErroreGpu({0xe00002cd: 'sessione non aperta', 0xe00002d8: 'sessione bloccata: serve reset', 0xe00002c2: 'lavoro non valido',
                                   0xe00002e2: 'firma del lavoro errata', 0xe00002be: 'GPU troppo calda o risorse finite', 0xe00002d5: 'occupato'}.get(r, 'errore') + ' (0x%x)' % r)
            if out[1]: raise ErroreGpu({1: 'tempo scaduto', 2: 'errore della GPU', 3: 'tempi incoerenti', 4: 'copia fallita'}.get(out[1], '?') +
                                       (': sessione bloccata, serve reset; matrici nella GPU perse' if out[1] != 3 else ''))
            if ol != w.olen: raise ErroreGpu('risultato incompleto')
        except ErroreGpu as e:
            if 'serve reset' in str(e): s.gen += 1; s.libero = []
            raise
        s.ns = out[0]; s.tempi['kext'] = s.tempi.get('kext', 0) + time.time() - t
        return f
    def _scrivi(s, off, prepara, n):
        """carica n byte (multiplo di 4 KiB) a off; prepara(indirizzo) li scrive nel lavoro."""
        w = Lavoro4(_VUOTO, n, off, 0, 0, (1, 1, 1), (32, 1, 1), 16); prepara(w.dati); s._v4(w)
    def carica(s, a, righe, colonne):
        a = _f32(a)
        if len(a) != righe * colonne: raise ErroreGpu('dimensioni della matrice errate')
        m = s.nuova(righe, colonne); s.tempi = {}
        s._scrivi(m.off, lambda d: _l.prep_righe(_ind(a), d, righe, colonne, colonne, m.Np), (righe * m.Np * 4 + PAG - 1) & ~(PAG - 1))
        return m
    def leggi(s, m):
        s._valida(m); w = Lavoro4(_VUOTO, 0, 0, m.off, m.righe * m.Np * 4, (1, 1, 1), (32, 1, 1), 16)
        return compatta(s._v4(w), m.righe, m.colonne, m.Np)
    def _sinistra(s, A, righe, interno):
        """matrice trasposta temporanea (passo Mt) per il lato sinistro del prodotto"""
        Mt = _p2(righe); n = interno * Mt * 4; off = s._prendi(n)
        if isinstance(A, Matrice):
            w = Lavoro4(compila_trasposta(A.Np, Mt, A.va, DATA2 + off), 0, 0, 0, 0, (Mt // 128, interno, 1), (128, 1, 1), 16); s._v4(w)
        else:
            A = _f32(A); s._scrivi(off, lambda d: _l.prep_trasposta(_ind(A), d, righe, interno, Mt), (n + PAG - 1) & ~(PAG - 1))
        return off, Mt, n
    def matmul(s, A, B, righe=None, interno=None, colonne=None, tieni=False):
        if not isinstance(A, Matrice) and not isinstance(B, Matrice) and not tieni: return _p4.Gpu.matmul(s, A, B, righe, interno, colonne)
        s._valida(A, B); s.tempi = {}
        if isinstance(A, Matrice): righe, interno = A.righe, A.colonne
        if isinstance(B, Matrice):
            if interno is not None and interno != B.righe: raise ErroreGpu('dimensioni incompatibili')
            interno, colonne = B.righe, B.colonne
        if None in (righe, interno, colonne): raise ErroreGpu('mancano le dimensioni')
        if not isinstance(A, Matrice) and len(A) != righe * interno or not isinstance(B, Matrice) and len(B) != interno * colonne:
            raise ErroreGpu('dimensioni delle matrici errate')
        temp = []
        try:
            if not isinstance(B, Matrice): Bm = s.carica(B, interno, colonne); temp.append(Bm)
            else: Bm = B
            ta, Mt, na = s._sinistra(A, righe, interno)
            R = s.nuova(righe, colonne); assert R.Mp == Mt and R.Np == Bm.Np
            w = Lavoro4(compila_matmul(interno, Mt, R.Np, DATA2 + ta, Bm.va, R.va), 0, 0, 0 if tieni else R.off, 0 if tieni else righe * R.Np * 4,
                        (Mt // 8, R.Np // 128, 1), (32, 1, 1), 64)
            f = s._v4(w); s._rendi(ta, na)
        finally:
            for m in temp:
                if m.off is not None and m.gen == s.gen: s.libera(m)
        if tieni: return R
        s.libera(R); return compatta(f, righe, colonne, R.Np)
