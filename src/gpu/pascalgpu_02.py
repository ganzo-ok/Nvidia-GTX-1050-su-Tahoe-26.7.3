"""pascalgpu 02 – come pascalgpu (rev. 01), con il prodotto di matrici a blocchi. Uso: import pascalgpu_02 as pg
Ogni thread calcola 8 righe x 4 colonne; A e' trasposta e letta a 128 bit. Stesso ordine delle somme (k crescente, FMA): stessi bit della rev. 01."""
import array, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pascalgpu as _p1
from pascalgpu import ErroreGpu, ingresso, fma, lavoro_mappa, pjob, _ingressi, _log2, _pot2
from pjob_04 import S, NOP, EXIT, DATA2, assembla, bra_p0, ffma, iadd, iadd32i, isetp_ne0, ld4, st4, mov32i, pad3, s2r, salto, shli

def compila_matmul(interno, M2, N2, A, B, R):
    """A[k][r] (trasposta, passo M2), B[k][c] (passo N2), R[r][c] (passo N2 = potenza di 2).
    CTAID.x = blocco di 8 righe, CTAID.y = blocco di 128 colonne, TID.x = 4 colonne dentro il blocco."""
    acc = lambda i, j: 24 + 4 * i + j                    # R24..R55
    seq = [(s2r(0, 0x21), S(wr=0)), (s2r(1, 0x25), S(wr=1)), (s2r(3, 0x26), S(wr=2)),
           (NOP, S(wt=7)), (shli(2, 3, 9), S()), (shli(0, 0, 4), S()), (iadd(2, 2, 0), S()),       # R2 = byte di colonna
           (shli(4, 1, 5), S()), (iadd32i(4, 4, A), S()), (mov32i(5, 0), S()),
           (iadd32i(6, 2, B), S()), (mov32i(7, 0), S()),
           (shli(8, 1, _log2(N2) + 5), S()), (iadd(8, 8, 2), S()), (iadd32i(8, 8, R), S()), (mov32i(9, 0), S()),
           (mov32i(10, interno), S())]
    seq += [(mov32i(acc(i, j), 0), S()) for i in range(8) for j in range(4)]
    pad3(seq); top = len(seq)
    seq += [(ld4(12, 4, 0), S(4, wr=0, rd=3)), (ld4(16, 4, 16), S(4, wr=1, rd=4)), (ld4(20, 6), S(4, wr=2, rd=5)),
            (iadd32i(4, 4, M2 * 4), S(wt=0x18)), (iadd32i(6, 6, N2 * 4), S(wt=0x20)), (iadd32i(10, 10, -1), S(wt=7))]
    seq += [(ffma(acc(i, j), 12 + i, 20 + j, acc(i, j)), S(1)) for i in range(8) for j in range(4)]   # indipendenti tra loro
    seq.append((isetp_ne0(10), S()))
    i = len(seq); seq.append((bra_p0(salto(seq, i, top)), S()))
    seq += [(st4(8, acc(i, 0), i * N2 * 4), S()) for i in range(8)] + [(EXIT, S())]
    return assembla(seq)

def lavoro_matmul(A, B, righe, interno, colonne):
    if min(righe, interno, colonne) < 1 or len(A) != righe * interno or len(B) != interno * colonne: raise ErroreGpu('dimensioni delle matrici errate')
    M2, N2 = (righe + 7) & ~7, max(128, _pot2(colonne))
    if M2 // 8 > 65535 or N2 // 128 > 65535: raise ErroreGpu('matrice troppo grande')
    pag = lambda v: (v + 0xfff) & ~0xfff
    sa, sb, sr = pag(4 * interno * M2), pag(4 * interno * N2), pag(4 * M2 * N2)
    if sa + sb + sr > 0x4000000: raise ErroreGpu('più di 64 MiB di dati')
    words = compila_matmul(interno, M2, N2, DATA2, DATA2 + sa, DATA2 + sa + sb)
    fa = array.array('f', A); fb = array.array('f', B)
    ia = b''.join(fa[k::interno].tobytes().ljust(4 * M2, b'\0') for k in range(interno)).ljust(sa, b'\0')
    ib = (fb.tobytes() if N2 == colonne else b''.join(fb[k * colonne:(k + 1) * colonne].tobytes().ljust(4 * N2, b'\0') for k in range(interno))).ljust(sb, b'\0')
    # si restituiscono solo le righe vere; un gruppo = 32 thread = 128 colonne x 8 righe
    return pjob(words, sa + sb + sr, ia + ib, sa + sb, 4 * righe * N2, (M2 // 8, N2 // 128, 1), (32, 1, 1), 64), N2

class Gpu(_p1.Gpu):
    def matmul(s, A, B, righe, interno, colonne):
        job, N2 = lavoro_matmul(A, B, righe, interno, colonne)
        f = array.array('f'); f.frombytes(s.lancia(job))
        if N2 == colonne: return f
        out = array.array('f')
        for r in range(righe): out.extend(f[r * N2:r * N2 + colonne])
        return out
