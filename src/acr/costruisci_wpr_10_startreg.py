#!/usr/bin/env python3
"""rev. 10 (sera-19b / STRADA 1 mirata): SWEEP dell'INIZIO della regione firmata del PMU.

Contesto (vedi MISSIONE_E_OBIETTIVO_TEAM_01.md, HANDOFF_LINUX_sera19b_RISPOSTA_PREIMAGE_NO_ENCRYPT.md):
  - FATTO FERMO NUOVO dai Linux (sera-19b, doppia prova: disasm ACR verify() + struct nouveau acr.h v1):
    sul GP107 il CODE del PMU NON e' cifrato. Il "LIMITE ONESTO" (cifratura=chiave HW) NON si applica: il Mac PUO'
    generare i byte giusti. La spec esatta del preimage e':
        PREIMAGE_CODE = WPR[ ucode_off : ucode_off + ucode_size ]  ‖  u32le(version) ‖ zero-pad a 16B
    con supports_versioning=1, depmap_count=0, version=2. Nient'altro (no reserved-DMEM, no header, no metadati).
  - TEST_65 (rev09) ha gia' escluso TUTTI gli assi IN CHIARO (version/padding/lunghezza/header-in-out/reserved-DMEM/
    flag): 26/26 -> mbox0=0x0b @ PC 0x1336, identici. L'UNICO asse che TEST_65 NON ha isolato e' DOVE INIZIA la
    finestra CMAC rispetto al bootloader e1882[0:0x100].
  - Ipotesi residue (sera-19b 4):
      H-A  bootloader ESCLUSO dalla firma: ucode_off = off_img+0x100, ucode_size = 0x2800 (solo resident code).
      H-B  bootloader SOSTITUITO (bld generico != e1882[0:0x100]) -> serve il reverse dell'assemblatore RM (Linux).
    Questo builder copre H-A (gratis) + due contorni, prima di richiamare i Linux.

COSA VARIA (unico asse): i DUE campi della coda LSB
      t[0] = ucode_off  (offset a +0xC0 dall'inizio dell'LSB)  -> INIZIO della finestra CMAC
      t[1] = ucode_size (offset a +0xC4)                       -> LUNGHEZZA della finestra CMAC
  cioe' esattamente la finestra WPR[ucode_off : ucode_off+ucode_size] che l'HW CMAC-a e confronta con e0699.

COSA NON VARIA (fisso, baseline rev07 verificata; richiesta ESPLICITA dei Linux sera-19b 4):
  - l'IMMAGINE e' scritta INTERA (bootloader+code+data) a `off_img`, come la baseline. Si sposta solo la FINESTRA.
  - il bld desc (code_dma_base/data_dma_base) resta alla baseline: code = off_img + 0x100 + WPR_START. L'indirizzo
    di CARICAMENTO del codice e' indipendente da ucode_off/ucode_size. NON si tocca.
  - firma e0699 (fid0 v2), immagine e1882 + desc 9-u32, gli altri falcon (FECS/GPCCS/SEC2), version=2, data_size
    dichiarata reale (0x1000). Tutto come C00 di rev09 (ancora di controllo).

CANDIDATI (e1882, geometria base bl=0x100 code=0x2800 data=0x1000 @0x2900):
  S0  ucode_off=off_img       ucode_size=0x2900   finestra e1882[0x0000:0x2900] (bl+code)   = C00 rev09 (0x0b noto)
  S1  ucode_off=off_img+0x100 ucode_size=0x2800   finestra e1882[0x0100:0x2900] (solo code)  H-A  <-- PRIORITA'
  S2  ucode_off=off_img       ucode_size=0x2800   finestra e1882[0x0000:0x2800] (bl+code-0x100)
  S3  ucode_off=off_img+0x100 ucode_size=0x2700   finestra e1882[0x0100:0x2800] (code senza ultima pagina)

Il builder NON calcola la CMAC (niente chiave): emette i 4 blob; l'HARDWARE (runner TEST_66) dice quale, se esiste,
combacia con e0699. S0 e' l'ANCORA: deve riprodurre lo sha di out_09_preimage_<WPR>/e1882_C00_base_v2/wpr_blob_01.bin.

Uso (OFFLINE, niente hardware):
  python3 -I src/acr/costruisci_wpr_10_startreg.py <fwdir> <sha_file> <outbase> <WPR_START> <pmu_reali_dir> [variant]
    <variant> = e1882 (default) | e1505 | both
  Esempio:
    python3 -I src/acr/costruisci_wpr_10_startreg.py firmware/nvidia firmware/SHA256_PMU_01.txt \
        src/acr/out_10_startreg_0xffe40000 0xffe40000 AMBIENTE_LINUX/strada_b/pmu_reali e1882
"""
import hashlib, os, struct, sys

if len(sys.argv) < 6:
    sys.exit(__doc__)
fwdir, shafile, outbase = sys.argv[1], sys.argv[2], sys.argv[3]
WPR_START = int(sys.argv[4], 0)
PMU_REALI = sys.argv[5]
WHICH = sys.argv[6] if len(sys.argv) > 6 else 'e1882'
assert WHICH in ('e1505', 'e1882', 'both'), 'variant: e1882 (default) | e1505 | both'
VARIANTS = ['e1505', 'e1882'] if WHICH == 'both' else [WHICH]

PMU_DMEM_SIZE = 0x10000
PMU_CMDLINE_SIZE = 0x100
PMU_ARGV_DMEM = PMU_DMEM_SIZE - PMU_CMDLINE_SIZE

PMU_FILES = {   # variante -> (immagine, desc 9-u32, firma). Firma GP107 SEMPRE e0699 (v2).
    'e1505': ('e1505_img_17152.bin', 'e1506_desc9_geom.bin', 'e0699_sig_fid0_v2.bin'),
    'e1882': ('e1882_img_16640.bin', 'e1883_desc9_geom.bin', 'e0699_sig_fid0_v2.bin'),
}
PMU_SHA = {   # sha256 attesi (registro sera-13); NON toccare: input verificati.
    'e1505_img_17152.bin': '8e5a8fcce81f04947b20d86a7a0071e99c7687ca04f734a110e31a98c8c99fae',
    'e1882_img_16640.bin': 'b03fcb3095f6fe336dbd83f3140953e1df4f57f7f1cd25829bef8e7d25e50670',
    'e0699_sig_fid0_v2.bin': '28577ee8c20195bbeddedfd171674bbb1d46f1621b6caf34749e3713a74c2257',
    'e1506_desc9_geom.bin': '910c2d7e54eb756119b14bba4d8df08a7e961540a92988824ad8669264da3865',
    'e1883_desc9_geom.bin': '36c28f92af5434521a95a0e4aa3bd3581862097b6d9d1d66d594b550c2eba7ce',
}

LSF_PMU, LSF_FECS, LSF_GPCCS, LSF_SEC2 = 0, 2, 3, 7
LSF_FORCE_PRIV_LOAD = 0x8
FALCON_DMAIDX_UCODE, FALCON_SEC2_DMAIDX_UCODE = 0, 6
SEC2_EMEM_ADDR = 0x01000000
WPR_HEADER_V1_STATUS_COPY = 1
INVALID = 0xffffffff
SZ_WPR_HDR, SZ_SIG, SZ_TAIL = 24, 192, 48
SZ_LSB = SZ_SIG + SZ_TAIL
SZ_BLD_V1, SZ_BLD_V2 = 76, 84

def align(x, a): return (x + a - 1) & ~(a - 1)
def u32(b, o): return struct.unpack_from('<I', b, o)[0]

known = {}
for line in open(shafile):
    p = line.split()
    if len(p) == 3 and p[2].endswith('.bin'): known[p[2][2:].replace('nvidia/', '', 1)] = (int(p[0]), p[1])

def load(rel):
    data = open(os.path.join(fwdir, rel), 'rb').read()
    size, sha = known[rel]
    assert len(data) == size and hashlib.sha256(data).hexdigest() == sha, 'firmware non verificato: ' + rel
    return data

def load_pmu(fn):
    data = open(os.path.join(PMU_REALI, fn), 'rb').read()
    exp = PMU_SHA.get(fn)
    assert exp is None or hashlib.sha256(data).hexdigest() == exp, 'artefatto PMU non verificato: ' + fn
    return data

class Lsfw:
    pass

# ---- loader degli altri falcon (identici byte-per-byte a rev07/09) ----
def lsfw_bl_inst_data_sig(fid, name, path, flags):
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = fid, name, flags, 'v1', SZ_BLD_V1
    bl, inst, data, l.sig = load(path + 'bl.bin'), load(path + 'inst.bin'), load(path + 'data.bin'), load(path + 'sig.bin')
    hdr_off, data_off = u32(bl, 12), u32(bl, 16)
    start_tag, dmem_load_off, code_off, code_size = struct.unpack_from('<4I', bl, hdr_off)
    bldata = bl[data_off:]
    l.bootloader_size = align(code_size, 256)
    l.bootloader_imem_offset = start_tag << 8
    l.app_start_offset = l.bootloader_size
    l.app_imem_entry = 0
    l.app_resident_code_offset = 0
    l.app_resident_code_size = align(len(inst), 256)
    l.app_resident_data_offset = l.app_resident_code_size
    l.app_resident_data_size = align(len(data), 256)
    l.app_size = l.app_resident_code_size + l.app_resident_data_size
    img = bytearray(l.bootloader_size + l.app_size)
    blcopy = bldata[:l.bootloader_size]
    img[0:len(blcopy)] = blcopy
    o = l.app_start_offset + l.app_resident_code_offset; img[o:o + len(inst)] = inst
    o = l.app_start_offset + l.app_resident_data_offset; img[o:o + len(data)] = data
    l.img = bytes(img)
    l.ucode_size = align(l.app_resident_data_offset, 256) + l.bootloader_size
    l.data_size = l.app_size + l.bootloader_size - l.ucode_size
    l.sec_code = (0, 0)
    return l

def lsfw_sig_image_desc_v1(fid, name, path):
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = fid, name, 0, 'v2', SZ_BLD_V2
    l.sig, l.img, desc = load(path + 'sig-1.bin'), load(path + 'image-1.bin'), load(path + 'desc-1.bin')
    h = struct.unpack_from('<13I', desc, 16 + 64)
    (bl_start, bl_size, bl_imem_off, bl_entry, app_start, app_size, app_imem_off, app_imem_entry,
     app_dmem_off, app_res_code_off, app_res_code_size, app_res_data_off, app_res_data_size) = h
    l.bootloader_size = align(bl_size, 256)
    l.bootloader_imem_offset = bl_imem_off
    l.app_size = align(app_size, 256)
    l.app_start_offset = app_start
    l.app_imem_entry = app_imem_entry
    l.app_resident_code_offset = app_res_code_off
    l.app_resident_code_size = app_res_code_size
    l.app_resident_data_offset = app_res_data_off
    l.app_resident_data_size = app_res_data_size
    l.ucode_size = align(l.app_resident_data_offset, 256) + l.bootloader_size
    l.data_size = l.app_size + l.bootloader_size - l.ucode_size
    l.sec_code = (0, 0)
    return l

def lsfw_pmu_real(variant):
    """PMU VERO di GP107 (sera-13), geometria BASELINE (identica a rev07). Le override di FINESTRA si applicano
    dopo, in assemble() (SOLO t[0]/t[1]; immagine e bld desc restano baseline)."""
    imgfn, descfn, sigfn = PMU_FILES[variant]
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = LSF_PMU, 'PMU(%s)' % variant, 0, 'v2', SZ_BLD_V2
    l.img = load_pmu(imgfn); l.sig = load_pmu(sigfn); desc = load_pmu(descfn)
    assert len(l.sig) == SZ_SIG and len(desc) == 36, 'PMU: dimensioni firma/desc inattese'
    g = struct.unpack_from('<9I', desc, 0)
    bl_off, bl_size      = g[0], g[1]
    code_off, code_size  = g[5], g[6]
    data_off, data_size  = g[2], g[3]
    assert bl_off == 0, 'PMU desc: bootloader non a offset 0'
    assert code_off == bl_size, 'PMU desc: code_off != bl_size'
    assert data_off == code_off + code_size, 'PMU desc: data_off != code_off+code_size'
    assert data_off + data_size <= len(l.img), 'PMU desc: data oltre l\'immagine'
    l.bl_size, l.code_size, l.data_size_img = bl_size, code_size, data_size
    l.data_off = data_off
    # baseline (= rev07): immagine INTERA, bld desc verso resident code dopo il bootloader
    l.bootloader_size = bl_size
    l.bootloader_imem_offset = 0
    l.app_start_offset = bl_size
    l.app_imem_entry = 0
    l.app_resident_code_offset = 0
    l.app_resident_code_size = code_size
    l.app_resident_data_offset = code_size
    l.app_resident_data_size = data_size
    l.app_size = l.app_resident_data_offset + l.app_resident_data_size
    l.sec_code = (0, 0)
    l.src = dict(variant=variant, img=len(l.img), desc9=[hex(x) for x in g], sig_fid=u32(l.sig, 72),
                 sig_ver=u32(l.sig, 80), sig_kdf=l.sig[176:180].hex(),
                 bl_size=bl_size, code_size=code_size, data_off=data_off, data_size=data_size)
    return l

def assemble(variant, cand):
    report = []
    def say(s=''): report.append(s)
    pmu = lsfw_pmu_real(variant)
    pmu.img_eff = pmu.img                       # immagine INTERA, SEMPRE (asse unico = solo finestra)
    others = [lsfw_bl_inst_data_sig(LSF_FECS, 'FECS', 'gp107/gr/fecs_', 0),
              lsfw_bl_inst_data_sig(LSF_GPCCS, 'GPCCS', 'gp107/gr/gpccs_', LSF_FORCE_PRIV_LOAD),
              lsfw_sig_image_desc_v1(LSF_SEC2, 'SEC2', 'gp102/sec2/')]
    for o in others:
        o.img_eff = o.img
        o.non_sec = (o.app_resident_code_offset, o.app_resident_code_size)
    lsfws = [pmu] + others
    rtos_id = LSF_SEC2
    # bin_version nell'header WPR = versione REALE della firma di CIASCUN falcon (= baseline rev07/09).
    # Per il PMU la firma e0699 ha version=2 (reale), che e' anche quella richiesta dai Linux sera-19b.

    # gp102_acr_wpr_layout (identico alla baseline: immagine intera -> stessa geometria/wpr_size di C00)
    wpr = 11 * SZ_WPR_HDR
    wpr = align(wpr, 256); wpr += 0x100
    for l in lsfws:
        wpr = align(wpr, 256); l.off_lsb = wpr; wpr += SZ_LSB
        wpr = align(wpr, 4096); l.off_img = wpr; wpr += len(l.img_eff)
        wpr = align(wpr, 256); l.off_bld = wpr
        l.bl_data_size = align(l.bld_size, 256); wpr += l.bl_data_size
    wpr_size = wpr
    alloc = align(wpr_size, 0x40000) << 1
    assert alloc <= 0x200000, 'pacchetto WPR oltre 1 MiB'

    # --- override FINESTRA del PMU (SOLO t[0]/t[1]); immagine/bld desc gia' baseline ---
    pmu.cmac_ucode_off  = pmu.off_img + cand['off_delta']   # t[0] = ucode_off (+0xC0)
    pmu.cmac_ucode_size = cand['usize']                     # t[1] = ucode_size (+0xC4)
    pmu.cmac_data_size  = pmu.data_size_img                 # t[2] = data_size reale (come C00; DATA non raggiunto)
    for o in others:                                        # altri falcon: finestra baseline, off = off_img
        o.cmac_ucode_off = o.off_img
        o.cmac_ucode_size = o.ucode_size
        o.cmac_data_size = o.data_size

    blob = bytearray(wpr_size)
    off = 0
    for l in lsfws:
        assert len(l.sig) == SZ_SIG
        bin_version = u32(l.sig, 80)
        if l.id == LSF_PMU:
            assert bin_version == 2, 'PMU: firma e0699 attesa con version=2, trovato %d' % bin_version
        struct.pack_into('<6I', blob, off, l.id, l.off_lsb, LSF_SEC2, 1 if (rtos_id and l.id != rtos_id) else 0,
                         bin_version, WPR_HEADER_V1_STATUS_COPY)
        l.bin_version, l.lazy = bin_version, (1 if l.id != rtos_id else 0)
        off += SZ_WPR_HDR
        sig_w = bytearray(l.sig); struct.pack_into('<I', sig_w, 72, l.id); l.sig_w = bytes(sig_w)
        blob[l.off_lsb:l.off_lsb + SZ_SIG] = l.sig_w
        # LSB tail: t[0]=ucode_off (finestra CMAC START), t[1]=ucode_size (LEN), t[2]=data_size; t[7..10]=geometria app
        l.tail = (l.cmac_ucode_off, l.cmac_ucode_size, l.cmac_data_size, l.bootloader_size, l.bootloader_imem_offset,
                  l.off_bld, l.bl_data_size, l.app_start_offset + l.app_resident_code_offset,
                  l.app_resident_code_size, l.app_start_offset + l.app_resident_data_offset,
                  l.app_resident_data_size, l.flags)
        struct.pack_into('<12I', blob, l.off_lsb + SZ_SIG, *l.tail)
        blob[l.off_img:l.off_img + len(l.img_eff)] = l.img_eff      # immagine scritta a off_img (NON a ucode_off)
        base = l.off_img + l.app_start_offset
        code = base + l.app_resident_code_offset if l.bld_kind == 'v1' else base
        data = base + l.app_resident_data_offset
        ctx = FALCON_DMAIDX_UCODE if l.bld_kind == 'v1' else FALCON_SEC2_DMAIDX_UCODE
        v2_tail = (1, SEC2_EMEM_ADDR)
        l.bld_mode = 'sec2/v2emem' if l.bld_kind == 'v2' else 'v1'
        if l.id == LSF_PMU and l.bld_kind == 'v2':
            l.bld_mode = 'PMU/v2dmem'
            ctx = FALCON_DMAIDX_UCODE; v2_tail = (1, PMU_ARGV_DMEM)
        non_sec = getattr(l, 'non_sec', (l.app_resident_code_offset, l.app_resident_code_size))
        sec_code = getattr(l, 'sec_code', (0, 0))
        b = struct.pack('<8I', *([0] * 8)) + struct.pack('<I', ctx) + struct.pack('<Q', code + WPR_START) + \
            struct.pack('<5I', non_sec[0], non_sec[1], sec_code[0], sec_code[1], l.app_imem_entry) + \
            struct.pack('<Q', data + WPR_START) + struct.pack('<I', l.app_resident_data_size)
        if l.bld_kind == 'v2': b += struct.pack('<2I', *v2_tail)
        assert len(b) == l.bld_size
        blob[l.off_bld:l.off_bld + len(b)] = b
        l.bld = (ctx, code + WPR_START, data + WPR_START)
    struct.pack_into('<I', blob, off, INVALID)

    # ---- verifiche (region-aware per il PMU: immagine a off_img, finestra CMAC t[0]..t[0]+t[1]) ----
    errors = []
    def check(cond, msg):
        if not cond: errors.append(msg)
    o = 0
    seen = []
    while True:
        fid, lsb, owner, lazy, ver, status = struct.unpack_from('<6I', blob, o)
        if fid == INVALID: break
        seen.append(fid)
        l = next(x for x in lsfws if x.id == fid)
        check(lsb == l.off_lsb and lsb % 256 == 0, '%s: lsb_offset' % l.name)
        check(owner == LSF_SEC2 and status == WPR_HEADER_V1_STATUS_COPY, '%s: owner/status' % l.name)
        if l.id == LSF_PMU: check(ver == 2, 'PMU: bin_version!=2')
        check(blob[lsb:lsb + SZ_SIG] == l.sig_w and struct.unpack_from('<I', blob, lsb + 72)[0] == l.id, '%s: firma/falcon_id' % l.name)
        t = struct.unpack_from('<12I', blob, lsb + SZ_SIG)
        check(t == l.tail, '%s: coda LSB' % l.name)
        check(t[5] % 256 == 0 and t[5] + t[6] <= wpr_size, '%s: bl_data' % l.name)
        check(t[7] + t[8] <= len(l.img_eff) and t[9] + t[10] <= len(l.img_eff), '%s: app entro immagine' % l.name)
        if l.id == LSF_PMU:
            # immagine INTERA scritta a off_img (4096-aligned); finestra CMAC t[0]..t[0]+t[1] dentro l'immagine scritta
            check(l.off_img % 4096 == 0 and blob[l.off_img:l.off_img + len(l.img_eff)] == l.img_eff, 'PMU: immagine a off_img')
            check(t[0] >= l.off_img and (t[0] + t[1]) <= (l.off_img + len(l.img_eff)), 'PMU: finestra CMAC entro immagine')
            check((t[0] + t[1] + t[2]) <= wpr_size, 'PMU: regione(code+data) entro WPR')
            # il bld desc del PMU DEVE puntare al resident code dopo il bootloader (invariante, NON cambia con la finestra)
            check(l.bld[1] == l.off_img + l.bl_size + WPR_START, 'PMU: bld code_base spostato (ERRORE: non toccare il bld)')
        else:
            check(t[0] % 4096 == 0 and blob[t[0]:t[0] + len(l.img_eff)] == l.img_eff, '%s: immagine' % l.name)
            check(t[0] + t[1] + t[2] <= wpr_size, '%s: regione CMAC entro WPR' % l.name)
            check(t[1] + t[2] == l.bootloader_size + l.app_size, '%s: ucode+data' % l.name)
        o += SZ_WPR_HDR
    check(seen == [x.id for x in lsfws], 'ordine/ID')

    sha = hashlib.sha256(blob).hexdigest()
    say('# WPR ACR GP107 (costruisci_wpr_10_startreg.py) - PMU fid=0 [%s] - candidato %s' % (variant, cand['label']))
    say('# %s' % cand['desc'])
    say('WPR_START 0x%08x, ombra 0x%08x, alloc 0x%x, wpr_size 0x%x (%d byte)'
        % (WPR_START, WPR_START - alloc // 2, alloc, wpr_size, wpr_size))
    say('PMU finestra CMAC: ucode_off=0x%x (= off_img 0x%x + 0x%x) ucode_size=0x%x data_size(t2)=0x%x bin_version=2'
        % (pmu.cmac_ucode_off, pmu.off_img, cand['off_delta'], pmu.cmac_ucode_size, pmu.cmac_data_size))
    say('PMU finestra assoluta nel blob: [0x%x : 0x%x]  (relativa all immagine: [0x%x : 0x%x] di %d byte)'
        % (pmu.cmac_ucode_off, pmu.cmac_ucode_off + pmu.cmac_ucode_size,
           pmu.cmac_ucode_off - pmu.off_img, pmu.cmac_ucode_off + pmu.cmac_ucode_size - pmu.off_img, len(pmu.img)))
    say('PMU geometria (INVARIATA baseline): bl_size=0x%x code_size=0x%x data_off=0x%x data_size=0x%x'
        % (pmu.bl_size, pmu.code_size, pmu.data_off, pmu.data_size_img))
    say('PMU bld desc (INVARIATO): code_base 0x%x data_base 0x%x  (= resident code dopo il bootloader)'
        % (pmu.bld[1], pmu.bld[2]))
    for l in lsfws:
        say('')
        say('## %s (ID %d)' % (l.name, l.id))
        say('  wpr_header: lsb 0x%x owner %d lazy %d bin_version %d status COPY' % (l.off_lsb, LSF_SEC2, l.lazy, l.bin_version))
        say('  offset: lsb 0x%x img 0x%x (%d byte) bld 0x%x' % (l.off_lsb, l.off_img, len(l.img_eff), l.off_bld))
        say('  lsb tail: ' + ' '.join('0x%x' % x for x in l.tail))
        say('  bld %s [%s]: ctx %d code_base 0x%x data_base 0x%x' % (l.bld_kind, l.bld_mode, l.bld[0], l.bld[1], l.bld[2]))
    say('')
    say('verifiche: %s' % ('tutte superate' if not errors else 'ERRORI: ' + '; '.join(errors)))
    say('sha256 %s' % sha)
    eff = dict(off=pmu.cmac_ucode_off, delta=cand['off_delta'], usz=pmu.cmac_ucode_size, dsz=pmu.cmac_data_size,
               rel0=pmu.cmac_ucode_off - pmu.off_img, rel1=pmu.cmac_ucode_off + pmu.cmac_ucode_size - pmu.off_img)
    return blob, sha, '\n'.join(report) + '\n', errors, eff

# ---- 4 candidati: asse unico = INIZIO+LUNGHEZZA della finestra firmata; priorita' S1 (H-A) ----
# off_delta: 0 = include il bootloader [0:0x100) ; 0x100 = esclude il bootloader (finestra parte dal resident code)
CANDS = [
    dict(label='S0_blcode',     off_delta=0x000, usize=0x2900,
         desc='ucode_off=off_img ucode_size=0x2900 -> e1882[0x0000:0x2900] (bl+code). = C00 rev09 (ANCORA, 0x0b noto).'),
    dict(label='S1_codeonly',   off_delta=0x100, usize=0x2800,
         desc='ucode_off=off_img+0x100 ucode_size=0x2800 -> e1882[0x0100:0x2900] (SOLO resident code). H-A = PRIORITA ASSOLUTA.'),
    dict(label='S2_blcodeminus', off_delta=0x000, usize=0x2800,
         desc='ucode_off=off_img ucode_size=0x2800 -> e1882[0x0000:0x2800] (bl + code-ultima-pagina).'),
    dict(label='S3_codeminus',  off_delta=0x100, usize=0x2700,
         desc='ucode_off=off_img+0x100 ucode_size=0x2700 -> e1882[0x0100:0x2800] (code senza ultima pagina).'),
]

os.makedirs(outbase, exist_ok=True)
idx = ['# INDICE CANDIDATI - costruisci_wpr_10_startreg.py (sera-19b: sweep INIZIO regione firmata, e0699 FISSA, version=2)',
       '# WPR_START 0x%08x  varianti: %s  pmu_reali: %s' % (WPR_START, ','.join(VARIANTS), PMU_REALI),
       '# ANCORA: S0 = C00 rev09 (atteso 0x0b). PRIORITA: S1 (H-A, bootloader escluso). Runner TEST_66 STOP a mbox0=0.',
       '# formato: <variant>_<label>  sha256  |  ucode_off ucode_size data_size (rel: [relstart:relend] nell immagine)  |  desc', '']
print('=== costruisci_wpr_10_startreg.py  WPR_START 0x%08x ===' % WPR_START)
any_err = False
for variant in VARIANTS:
    for cand in CANDS:
        blob, sha, rep, errors, eff = assemble(variant, cand)
        d = os.path.join(outbase, '%s_%s' % (variant, cand['label']))
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'wpr_blob_01.bin'), 'wb').write(blob)
        open(os.path.join(d, 'wpr_rapporto_01.txt'), 'w').write(rep)
        tag = 'OK' if not errors else 'ERRORI(%s)' % ';'.join(errors)
        print('  %-18s %s  %s  ucode_off=0x%x usz=0x%x rel=[0x%x:0x%x]' %
              (variant + '/' + cand['label'], sha, tag, eff['off'], eff['usz'], eff['rel0'], eff['rel1']))
        idx.append('%s_%s  %s  |  0x%x 0x%x 0x%x (rel [0x%x:0x%x])  |  %s'
                   % (variant, cand['label'], sha, eff['off'], eff['usz'], eff['dsz'], eff['rel0'], eff['rel1'], cand['desc']))
        if errors: any_err = True
    idx.append('')
open(os.path.join(outbase, 'INDICE_CANDIDATI.txt'), 'w').write('\n'.join(idx) + '\n')
print('--- indice: %s/INDICE_CANDIDATI.txt  (%d candidati x %d varianti = %d blob) ---'
      % (outbase, len(CANDS), len(VARIANTS), len(CANDS) * len(VARIANTS)))
sys.exit(1 if any_err else 0)
