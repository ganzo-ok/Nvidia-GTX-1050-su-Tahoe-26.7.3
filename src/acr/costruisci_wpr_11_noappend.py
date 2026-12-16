#!/usr/bin/env python3
# ============================================================================================================
# costruisci_wpr_11_noappend.py  —  TEST_68 (richiesto da Linux sera-20b/c/d)
# ------------------------------------------------------------------------------------------------------------
# UNICA cella di matrice mai provata: firma e0699 PROD con supports_versioning FORZATO a 0, cosi' l'ACR NON
# appende il blocco version (16B) prima del CMAC. Regione CODE = e1882[0:0x2900] (S0, ucode_off==off_img).
#
# Matrice (firma x append), dai test precedenti:
#     prd0=k1884 (bundle, versioning=0 nativo) : TEST_64 -> 0x0b (regione nuda, nessun append)
#     prd0=e0699 (selettore, versioning=1)     : TEST_65/66 -> 0x0b  (SEMPRE con append v0/1/2)
#     prd0=e0699 + versioning FORZATO 0         : *** QUESTO TEST_68 (mai fatto) ***
#
# Metodo: NON ricostruisco da zero. Parto dal blob S0 gia' collaudato (rev10, = C00 rev09, geometria RM
# confermata dal blob RM lato Linux sera-20c) e cambio UN SOLO u32: supports_versioning della LSB del PMU,
# da 1 a 0. Tutto il resto (immagine, firma e0699 prod, geometria, altri falcon) resta BIT-IDENTICO.
# Cosi' l'unica variabile tra S0 (0x0b noto) e TEST_68 e' il flag di append: isolamento pulito.
#
# Offset verificati sul blob S0 (PMU LSB @ 0x300, SZ_SIG 0xC0):
#     sig prd0 CODE @0x300 = 99b63bf2...   (e0699 prod)
#     supports_versioning  @0x34c = 1  -> lo porto a 0
#     version              @0x350 = 2  (resta, ma diventa irrilevante: non appeso)
#     falcon_id            @0x348 = 0
#     tail ucode_off @0x3C0 = 0x1000 (off_img), ucode_size @0x3C4 = 0x2900 (bl+code), data_size = 0x1000
#
# Esito atteso (onesto, da Linux): 0x0b. Se mbox0=0 -> svolta clamorosa (avevamo sempre sbagliato il flag).
# ============================================================================================================
import struct, hashlib, os, sys

PRJ = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
ADDR = 0xffe40000
SRC_BLOB = os.path.join(PRJ, f'src/acr/out_10_startreg_{ADDR:#x}/e1882_S0_blcode/wpr_blob_01.bin')
OUTDIR   = os.path.join(PRJ, f'src/acr/out_11_noappend_{ADDR:#x}')

LSB_PMU   = 0x300          # offset LSB del PMU nel blob WPR (owner 7), verificato nei rapporti TEST_66
OFF_SVERS = LSB_PMU + 0x4c # supports_versioning
OFF_FID   = LSB_PMU + 0x48 # falcon_id
OFF_VER   = LSB_PMU + 0x50 # version
OFF_PRD0  = LSB_PMU + 0x00 # prd_keys[0] (CODE)
OFF_UOFF  = LSB_PMU + 0xC0 # tail ucode_off
OFF_USIZE = LSB_PMU + 0xC4 # tail ucode_size

E0699_PRD0_CODE = bytes.fromhex('99b63bf2c85f431596242ead954bef04')

def u32(b, o): return struct.unpack_from('<I', b, o)[0]

def main():
    if not os.path.isfile(SRC_BLOB):
        sys.exit(f'ERRORE: blob S0 non trovato ({SRC_BLOB}). Rigenera rev10 prima.')
    b = bytearray(open(SRC_BLOB, 'rb').read())
    # --- ASSERT stato di partenza (sicurezza: siamo davvero su S0/e0699/prod) ---
    assert len(b) == 179456, f'size inattesa {len(b)}'
    assert b[OFF_PRD0:OFF_PRD0+16] == E0699_PRD0_CODE, 'prd0 CODE != e0699 prod (blob sbagliato)'
    assert u32(b, OFF_FID)   == 0,       f'falcon_id {u32(b,OFF_FID):#x} != 0'
    assert u32(b, OFF_SVERS) == 1,       f'supports_versioning di partenza {u32(b,OFF_SVERS):#x} != 1'
    assert u32(b, OFF_VER)   == 2,       f'version {u32(b,OFF_VER):#x} != 2'
    assert u32(b, OFF_UOFF)  == 0x1000,  f'ucode_off {u32(b,OFF_UOFF):#x} != 0x1000'
    assert u32(b, OFF_USIZE) == 0x2900,  f'ucode_size {u32(b,OFF_USIZE):#x} != 0x2900'
    # --- UNICA modifica: supports_versioning 1 -> 0 (niente append del blocco version) ---
    struct.pack_into('<I', b, OFF_SVERS, 0)
    # (version lasciato a 2: con versioning=0 l'ACR non lo legge/appende)
    assert u32(b, OFF_SVERS) == 0
    os.makedirs(OUTDIR, exist_ok=True)
    name = 'e1882_T68_e0699_noappend'
    d = os.path.join(OUTDIR, name); os.makedirs(d, exist_ok=True)
    outb = os.path.join(d, 'wpr_blob_01.bin')
    open(outb, 'wb').write(bytes(b))
    sha = hashlib.sha256(bytes(b)).hexdigest()
    rpt = os.path.join(d, 'wpr_rapporto_01.txt')
    with open(rpt, 'w') as f:
        f.write(f'# TEST_68 — e0699 PROD + supports_versioning=0 (nessun append), regione S0 e1882[0:0x2900]\n')
        f.write(f'wpr_start   {ADDR:#x}\n')
        f.write(f'derivato_da {os.path.relpath(SRC_BLOB, PRJ)} (S0 = C00 rev09)\n')
        f.write(f'modifica    LSB@{OFF_SVERS:#x} supports_versioning 1->0  (UNICO byte-field cambiato)\n')
        f.write(f'prd0_CODE   {E0699_PRD0_CODE.hex()}  (e0699 prod)\n')
        f.write(f'falcon_id   0   version 2 (non appeso)   ucode_off 0x1000   ucode_size 0x2900   data_size 0x1000\n')
        f.write(f'size        {len(b)}\n')
        f.write(f'sha256      {sha}\n')
    idx = os.path.join(OUTDIR, 'INDICE_CANDIDATI.txt')
    with open(idx, 'w') as f:
        f.write('# INDICE CANDIDATI - costruisci_wpr_11_noappend.py (TEST_68: e0699 prod + versioning=0, no append)\n')
        f.write(f'# WPR_START {ADDR:#x}  derivato da S0 rev10 (C00). UNICA modifica: LSB@{OFF_SVERS:#x} 1->0.\n')
        f.write('# formato: <nome>  sha256  |  note\n\n')
        f.write(f'{name}  {sha}  |  e0699 prod, supports_versioning=0 (nessun append), regione e1882[0:0x2900] S0. Atteso 0x0b.\n')
    # verifica che differisca da S0 in ESATTAMENTE 1 byte (il byte basso del u32 @0x34c)
    s0 = open(SRC_BLOB, 'rb').read()
    diff = [i for i in range(len(b)) if b[i] != s0[i]]
    print(f'OK  {name}')
    print(f'    sha256 {sha}  ({len(b)} byte)')
    print(f'    diff vs S0: {len(diff)} byte @ {[hex(x) for x in diff]}  (atteso: solo {OFF_SVERS:#x})')
    assert diff == [OFF_SVERS], f'ATTESO diff solo @{OFF_SVERS:#x}, trovato {[hex(x) for x in diff]}'
    print(f'    -> {os.path.relpath(outb, PRJ)}')

if __name__ == '__main__':
    main()
