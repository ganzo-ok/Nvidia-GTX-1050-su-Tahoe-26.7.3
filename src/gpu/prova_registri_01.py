"""prova_registri_01 – Test 51 (ANALISI_36 strada D): legge in SOLA LETTURA i registri di frequenze, temperatura e PMU
con il comando reg-leggi (selettore 10) di PascalPost 0.30.0. Non scrive niente sulla GPU e non serve una sessione aperta.

Uso:  sudo python3 -I src/gpu/prova_registri_01.py CARTELLA_DI_USCITA
Scrive CARTELLA/registri_01.txt (prima lettura), registri_02.txt (seconda lettura) e stampa il riassunto.
Le decodifiche dei PLL sono IPOTESI (formato gk104/gm107 di nouveau, riferimento 27 MHz): non sono documentate per Pascal."""
import ctypes, os, sys, time

ZONE = [  # devono coincidere con kRegZones del kext 0.30.0
    ('PMC', 0x000000, 0x001000), ('PTIMER', 0x009000, 0x00a000), ('GPIO/PMGR', 0x00d000, 0x00f000),
    ('PTHERM', 0x020000, 0x021000), ('PMU a', 0x10a000, 0x10a180), ('PMU b', 0x10a200, 0x10b000),
    ('PRIV', 0x120000, 0x121000), ('PTRIM', 0x132000, 0x138000)]

class Kext:
    def __init__(s):
        k = s.k = ctypes.CDLL('/System/Library/Frameworks/IOKit.framework/IOKit')
        k.IOServiceMatching.restype = ctypes.c_void_p; k.IOServiceMatching.argtypes = [ctypes.c_char_p]
        k.IOServiceGetMatchingService.restype = ctypes.c_uint32; k.IOServiceGetMatchingService.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
        k.IOServiceOpen.argtypes = [ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32)]
        k.IOConnectCallMethod.argtypes = [ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_size_t,
                                          ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32), ctypes.c_void_p, ctypes.POINTER(ctypes.c_size_t)]
        k.IOServiceClose.argtypes = [ctypes.c_uint32]
        if os.geteuid() != 0: sys.exit('serve sudo')
        svc = k.IOServiceGetMatchingService(0, k.IOServiceMatching(b'PascalPost'))
        if not svc: sys.exit('kext PascalPost non caricato')
        task = ctypes.c_uint32.in_dll(ctypes.CDLL(None), 'mach_task_self_').value
        c = ctypes.c_uint32()
        r = k.IOServiceOpen(svc, task, 0, ctypes.byref(c))
        if r: sys.exit('kext occupato o non disponibile (0x%x)' % (r & 0xffffffff))
        s.c = c.value
    def chiudi(s): s.k.IOServiceClose(s.c)
    def leggi(s, off, n):
        ins = (ctypes.c_uint64 * 2)(off, n); out = (ctypes.c_uint64 * 1)(); no = ctypes.c_uint32(1)
        buf = (ctypes.c_uint32 * n)(); bl = ctypes.c_size_t(4 * n)
        r = s.k.IOConnectCallMethod(s.c, 10, ins, 2, None, 0, out, ctypes.byref(no), buf, ctypes.byref(bl)) & 0xffffffff
        return r, list(buf)

def errore(v): return (v >> 16) in (0xbadf, 0xbad0, 0xbad1) or v == 0xffffffff

def leggi_tutto(g):
    val = {}
    for nome, lo, hi in ZONE:
        for off in range(lo, hi, 4096):
            n = min(1024, (hi - off) // 4)
            r, v = g.leggi(off, n)
            if r: sys.exit('reg-leggi 0x%06x: errore 0x%x (kext 0.30.0 installato?)' % (off, r))
            for i, x in enumerate(v): val[off + 4 * i] = x
    return val

def salva(path, val):
    with open(path, 'w') as f:
        for o in sorted(val): f.write('%06x %08x\n' % (o, val[o]))

def pll(nome, val, base):
    cfg, coef = val[base], val[base + 4]
    if errore(cfg) or errore(coef): return '%-22s 0x%06x: non leggibile (%08x %08x)' % (nome, base, cfg, coef)
    M, N, P = coef & 0xff, (coef >> 8) & 0xff, (coef >> 16) & 0x3f
    f = 27.0 * N / (M * P) if M and P else 0
    return '%-22s 0x%06x: cfg %08x coef %08x -> M %d N %d P %d -> ipotesi %.0f MHz (o %.0f se è il doppio)' % (nome, base, cfg, coef, M, N, P, f, f / 2)

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    cart = sys.argv[1]; os.makedirs(cart, exist_ok=True)
    g = Kext()
    try:
        r, v = g.leggi(0x200000, 1)                       # fuori dalle zone: deve essere rifiutato
        rifiuto = r
        r2, _ = g.leggi(0x137002, 1)                      # non allineato: deve essere rifiutato
        t0 = time.time(); a = leggi_tutto(g); t1 = time.time()
        time.sleep(0.5)
        b = leggi_tutto(g)
    finally:
        g.chiudi()
    salva(os.path.join(cart, 'registri_01.txt'), a); salva(os.path.join(cart, 'registri_02.txt'), b)

    print('=== controlli del kext')
    print('fuori zona (0x200000):   0x%x  (atteso 0xe00002e2 = non permesso)' % rifiuto)
    print('non allineato (0x137002): 0x%x  (atteso 0xe00002c2 = argomento errato)' % r2)
    print('letture: %d registri in %.0f ms' % (len(a), (t1 - t0) * 1000))
    print()
    print('=== per zona: leggibili / con codice di errore (0xbadf...) / a zero / cambiati tra le due letture')
    for nome, lo, hi in ZONE:
        offs = range(lo, hi, 4)
        e = sum(errore(a[o]) for o in offs); z = sum(a[o] == 0 for o in offs)
        c = sum(a[o] != b[o] for o in offs)
        print('%-10s 0x%06x-0x%06x  %4d registri: leggibili %4d, errore %4d, zero %4d, cambiati %3d' % (nome, lo, hi - 4, len(offs), len(offs) - e, e, z, c))
    codici = {}
    for o, x in a.items():
        if errore(x): codici[x] = codici.get(x, 0) + 1
    print()
    print('=== codici di errore trovati (valore: quante volte)')
    for x, n in sorted(codici.items(), key=lambda t: -t[1])[:12]: print('  %08x: %d' % (x, n))
    print()
    print('=== registri chiave')
    for o, nome in [(0x000000, 'PMC_BOOT_0'), (0x000200, 'PMC_ENABLE'), (0x020460, 'temperatura (gp100)'),
                    (0x10a040, 'PMU mailbox'), (0x10a100, 'PMU CPUCTL'), (0x10a240, 'PMU SCTL (sicurezza)'),
                    (0x10a3c0, 'PMU ENGCTL'), (0x120058, 'PRIV stato errori'), (0x137100, 'PTRIM sel_vco'),
                    (0x137250, 'PTRIM gpc2clk_out')]:
        x = a[o]; extra = ''
        if o == 0x020460 and not errore(x): extra = '  -> %d gradi (come il kext: (v & 0x1fff8) >> 8)' % ((x & 0x1fff8) >> 8)
        print('  0x%06x %-22s %08x%s%s' % (o, nome, x, '  (ERRORE)' if errore(x) else '', extra))
    print()
    print('=== PLL (formato NON documentato per Pascal: solo ipotesi)')
    for nome, base in [('GPCPLL (sys 0x137000)', 0x137000), ('PLL 0x137020', 0x137020), ('MPLL? 0x132000', 0x132000), ('PLL 0x132020', 0x132020)]:
        print(' ', pll(nome, a, base))
    print()
    print('Fatto. Nessuna scrittura sulla GPU.')

if __name__ == '__main__': main()
