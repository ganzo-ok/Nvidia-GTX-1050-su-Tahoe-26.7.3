"""pascalgpu 06 – come la rev. 05, ma una matrice usata a sinistra tiene da parte la sua trasposta nella GPU: dalla seconda
volta il prodotto è un solo lavoro. Se la memoria (64 MiB) non basta, le trasposte tenute si liberano da sole. Uso: import pascalgpu_06 as pg
Kext 0.28.0 o 0.29.0 (con la 0.29.0 il costo fisso per lavoro dovrebbe scendere: da misurare)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu_05 as _p5
from pascalgpu_05 import ErroreGpu, ingresso, fma, Matrice, Lavoro4, ZONA, PAG, compila_trasposta, compila_matmul, compatta, _l, _f32, _ind, _p2, DATA2
_p4 = _p5._p4

class Gpu(_p5.Gpu):
    def __enter__(s):
        _p5.Gpu.__enter__(s); s.tenute = []; return s
    def _prendi(s, n):
        try: return _p5.Gpu._prendi(s, n)
        except ErroreGpu:
            if not s.tenute: raise
            for m in list(s.tenute): s._lascia(m)       # libera le trasposte tenute e riprova
            return _p5.Gpu._prendi(s, n)
    def _lascia(s, m):
        if getattr(m, 'T', None) and m.gen == s.gen: s._rendi(m.T[0], m.T[2])
        m.T = None
        if m in s.tenute: s.tenute.remove(m)
    def libera(s, m):
        s._valida(m); s._lascia(m); _p5.Gpu.libera(s, m)
    def _sinistra(s, A, righe, interno):
        """(indirizzo, Mt, byte, temporanea)"""
        if isinstance(A, Matrice) and getattr(A, 'T', None): return A.T + (False,)
        off, Mt, n = _p5.Gpu._sinistra(s, A, righe, interno)
        if isinstance(A, Matrice): A.T = (off, Mt, n); s.tenute.append(A); return off, Mt, n, False
        return off, Mt, n, True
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
        temp = []; tt = None
        try:
            if not isinstance(B, Matrice): Bm = s.carica(B, interno, colonne); temp.append(Bm)
            else: Bm = B
            ta, Mt, na, tmp = s._sinistra(A, righe, interno)
            if tmp: tt = (ta, na)
            if isinstance(A, Matrice): s.tenute.remove(A)          # protetta durante questo prodotto
            try: R = s.nuova(righe, colonne)
            finally:
                if isinstance(A, Matrice) and A.T: s.tenute.append(A)
            assert R.Mp == Mt and R.Np == Bm.Np
            w = Lavoro4(compila_matmul(interno, Mt, R.Np, DATA2 + ta, Bm.va, R.va), 0, 0, 0 if tieni else R.off, 0 if tieni else righe * R.Np * 4,
                        (Mt // 8, R.Np // 128, 1), (32, 1, 1), 64)
            f = s._v4(w)
        finally:
            if tt and s.libero is not None and s.gen: s._rendi(*tt)
            for m in temp:
                if m.off is not None and m.gen == s.gen: s.libera(m)
        if tieni: return R
        s.libera(R); return compatta(f, righe, colonne, R.Np)
