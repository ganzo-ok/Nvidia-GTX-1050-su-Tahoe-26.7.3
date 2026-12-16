#!/usr/bin/env python3
"""rev. 09 (sera-18/STRADA 1): SWEEP DEL PREIMAGE del PMU con FIRMA e0699 FISSA.

Contesto (vedi MISSIONE_E_OBIETTIVO_TEAM_01.md e RISPOSTA_MAC_sera18e_ASSEMBLAGGIO_WPR.md):
  - Su QUESTO PC, sotto Linux, lo stesso blob 580.196.07 bootstrappa il PMU: verify() PASSA. Quindi la coppia
    (immagine e1882/e1505, firma e0699) e' GIUSTA e la CMAC e' soddisfacibile (HW/chiave identici).
  - Sul Mac l'ACR da' mbox0=0x0b @ PC 0x1336 = MISMATCH CMAC-CODE. L'unica variabile e' il PREIMAGE: i byte della
    regione CODE / la geometria / il versioning / i metadati COSI' COME LI ASSEMBLIAMO noi nel WPR/LSB al verify.
  - Forge della firma = IMPOSSIBILE (chiave CMAC = segreto HW-SCP). Non si inventa una firma: si replica il preimage.
  - La CMAC la ricalcola l'HARDWARE sul WPR al verify; noi NON possiamo calcolarla offline (niente chiave). Questo
    builder NON verifica la CMAC: emette una SERIE di blob candidati che differiscono SOLO nella composizione del
    preimage CODE, e sara' l'HARDWARE (runner TEST_65) a dire quale (se esiste) combacia con e0699.

Perche' rev09 e non rev07/08:
  - rev07 usa e0699 ma UNA sola geometria (baseline). rev08 usa le firme del BUNDLE (smentite, TEST_64 tutte 0x0b).
  - TEST_64 ha spazzato regione/versioning MA con le firme del bundle. Lo sweep REGIONE x FIRMA-e0699 (quella giusta)
    NON e' mai stato fatto pulito. Questo e' quel buco: STRADA 1.

Cosa varia (assi, dal doc missione) — combinazioni RAGIONATE, non esplosione completa; e0699 SEMPRE fissa:
  (a) estensione della regione CODE firmata [0:X]  -> LSB tail ucode_size (t[1]):
        base(bl+code) | code+data | immagine intera | alt-desc(TEST_64 0x3a20/0x3820) | base+-0x200
  (b) campo version                                 -> WPR header bin_version: 2(reale e0699) | 0 | 1
  (c) reserved-DMEM 0x200 incluso/escluso           -> ucode_size +-0x200 (dmem+ / dmem-)
  (d) header immagine dentro/fuori la regione       -> 'noheader': si firma code+data SENZA il bootloader 0x100
  (e) campi del desc che oggi azzeriamo             -> data_size(t[2])=0 vs reale; sec_code nel bld desc

Cosa NON varia (fisso, baseline rev07): firma e0699 (fid0 v2), immagini e1505/e1882 + desc 9-u32, gli altri falcon
(FECS/GPCCS/SEC2), il bld PMU = v2dmem, WPR_START da CLI. Il bld desc del PMU punta SEMPRE al code/data REALI
dell'immagine (cosi' il blob resta caricabile); varia solo la REGIONE DICHIARATA come firmata (t[1]/t[2]) e il
versioning/metadati. I candidati 'noheader' possono essere rifiutati dal kext: l'esito (rifiuto o 0x0b) e' comunque
informativo (vedi filosofia TEST_64 su data_size=0).

Uso (OFFLINE, niente hardware):
  python3 -I costruisci_wpr_09_preimage.py <fwdir> <sha_file> <outbase> <WPR_START> <pmu_reali_dir> [variant]
    <variant> = e1505 | e1882 | both(default)
  Esempio (contratto identico a rev07, verificato riproducendo lo sha baseline 18f6918a...):
    python3 -I src/acr/costruisci_wpr_09_preimage.py firmware/nvidia firmware/SHA256_PMU_01.txt \
        src/acr/out_09_preimage_0xffe40000 0xffe40000 AMBIENTE_LINUX/strada_b/pmu_reali both

Output: <outbase>/<variant>_<Cxx_label>/wpr_blob_01.bin (+ wpr_rapporto_01.txt) per ogni candidato, e
        <outbase>/INDICE_CANDIDATI.txt (indice: label, campi, sha completo) per runner/PROCEDURA.

NB BASELINE: il candidato C00 (base, data reale, ver=2) e' identico a rev07 -> stesso sha di
out_pmu_gp107_<variant>_<WPR>/wpr_blob_01.bin. E' l'ancora di controllo (gia' testato = 0x0b in TEST_59).
"""
import hashlib, os, struct, sys

if len(sys.argv) < 6:
    sys.exit(__doc__)
fwdir, shafile, outbase = sys.argv[1], sys.argv[2], sys.argv[3]
WPR_START = int(sys.argv[4], 0)
PMU_REALI = sys.argv[5]
WHICH = sys.argv[6] if len(sys.argv) > 6 else 'both'
assert WHICH in ('e1505', 'e1882', 'both'), 'variant: e1505 | e1882 | both'
VARIANTS = ['e1505', 'e1882'] if WHICH == 'both' else [WHICH]

PMU_DMEM_SIZE = 0x10000
PMU_CMDLINE_SIZE = 0x100
PMU_ARGV_DMEM = PMU_DMEM_SIZE - PMU_CMDLINE_SIZE

# ---- costanti/artefatti (identici a rev07) ----
PMU_FILES = {   # variante -> (immagine, desc 9-u32, firma). Firma GP107 SEMPRE e0699 (v2) per entrambe.
    'e1505': ('e1505_img_17152.bin', 'e1506_desc9_geom.bin', 'e0699_sig_fid0_v2.bin'),
    'e1882': ('e1882_img_16640.bin', 'e1883_desc9_geom.bin', 'e0699_sig_fid0_v2.bin'),
}
PMU_SHA = {   # sha256 attesi (registro sera-13); verifica integrita' input. NON toccare: input verificati.
    'e1505_img_17152.bin': '8e5a8fcce81f04947b20d86a7a0071e99c7687ca04f734a110e31a98c8c99fae',
    'e1882_img_16640.bin': 'b03fcb3095f6fe336dbd83f3140953e1df4f57f7f1cd25829bef8e7d25e50670',
    'e0699_sig_fid0_v2.bin': '28577ee8c20195bbeddedfd171674bbb1d46f1621b6caf34749e3713a74c2257',
    'e1506_desc9_geom.bin': '910c2d7e54eb756119b14bba4d8df08a7e961540a92988824ad8669264da3865',
    'e1883_desc9_geom.bin': '36c28f92af5434521a95a0e4aa3bd3581862097b6d9d1d66d594b550c2eba7ce',
}
# regione alt-desc dal TEST_64 (V4), ora riprovata con e0699 invece che col bundle
ALT_REG = {'e1505': 0x3a20, 'e1882': 0x3820}

LSF_PMU, LSF_FECS, LSF_GPCCS, LSF_SEC2 = 0, 2, 3, 7
LSF_FORCE_PRIV_LOAD = 0x8
FALCON_DMAIDX_UCODE, FALCON_SEC2_DMAIDX_UCODE = 0, 6
SEC2_EMEM_ADDR = 0x01000000
WPR_HEADER_V1_STATUS_COPY = 1
INVALID = 0xffffffff
SZ_WPR_HDR, SZ_SIG, SZ_TAIL = 24, 192, 48
SZ_LSB = SZ_SIG + SZ_TAIL
SZ_BLD_V1, SZ_BLD_V2 = 76, 84
RESERVED_DMEM = 0x200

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

# ---- loader degli altri falcon (identici byte-per-byte a rev07) ----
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
    l.src = dict(bl=len(bl), inst=len(inst), data=len(data))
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
    l.src = dict(image_file=len(l.img), bl_size=bl_size)
    return l

def lsfw_pmu_real(variant):
    """PMU VERO di GP107 (sera-13), geometria BASELINE (identica a rev07). Le override di candidato si applicano
    dopo, in assemble()."""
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
    # baseline (= rev07)
    l.bootloader_size = bl_size
    l.bootloader_imem_offset = 0
    l.app_start_offset = bl_size
    l.app_imem_entry = 0
    l.app_resident_code_offset = 0
    l.app_resident_code_size = code_size
    l.app_resident_data_offset = code_size
    l.app_resident_data_size = data_size
    l.app_size = l.app_resident_data_offset + l.app_resident_data_size
    l.ucode_size = align(l.app_resident_data_offset, 256) + l.bootloader_size   # = data_off (0x2b00)
    l.data_size = l.app_size + l.bootloader_size - l.ucode_size                 # = data_size (0x1000)
    l.sec_code = (0, 0)
    l.src = dict(variant=variant, img=len(l.img), desc9=[hex(x) for x in g], sig_fid=u32(l.sig, 72),
                 sig_ver=u32(l.sig, 80), sig_kdf=l.sig[176:180].hex())
    return l

def apply_candidate(pmu, cand, variant):
    """Applica le override di candidato al PMU (solo PMU). Ritorna un dict con i valori effettivi per il report.
    cand campi: usz(modo ucode_size), dsz('real'|'zero'), ver(bin_version), img('full'|'noheader'), sec(bool)."""
    data_off = pmu.data_off
    data_size_img = pmu.data_size_img
    code_size = pmu.code_size
    bl_size = pmu.bl_size
    img_len = len(pmu.img)

    # --- (d) header dentro/fuori: scegli l'immagine scritta e la geometria resident ---
    if cand.get('img', 'full') == 'noheader':
        # si firma code+data SENZA il bootloader: immagine scritta = img[bl:], code a offset 0
        pmu.img_eff = pmu.img[bl_size:]
        pmu.bootloader_size = 0
        pmu.bootloader_imem_offset = 0
        pmu.app_start_offset = 0
        pmu.app_resident_code_offset = 0
        pmu.app_resident_code_size = code_size
        pmu.app_resident_data_offset = code_size
        pmu.app_resident_data_size = data_size_img
        eff_len = len(pmu.img_eff)
    else:
        pmu.img_eff = pmu.img
        pmu.bootloader_size = bl_size
        pmu.bootloader_imem_offset = 0
        pmu.app_start_offset = bl_size
        pmu.app_resident_code_offset = 0
        pmu.app_resident_code_size = code_size
        pmu.app_resident_data_offset = code_size
        pmu.app_resident_data_size = data_size_img
        eff_len = img_len

    # --- (a)/(c) estensione regione CODE firmata = LSB tail ucode_size (t[1]) ---
    if cand.get('img', 'full') == 'noheader':
        base_ucode = eff_len if cand['usz'] == 'whole' else (code_size + data_size_img)
    else:
        usz_map = {
            'base':  data_off,                  # bl+code
            'cd':    data_off + data_size_img,  # bl+code+data
            'whole': img_len,                   # immagine intera
            'alt':   ALT_REG[variant],          # regione alt-desc TEST_64 (ora con e0699)
            'dmem+': data_off + RESERVED_DMEM,  # reserved-DMEM 0x200 incluso
            'dmem-': data_off - RESERVED_DMEM,  # reserved-DMEM 0x200 escluso
        }
        base_ucode = usz_map[cand['usz']]
    pmu.cmac_ucode_size = base_ucode

    # --- (e) data_size dichiarata (t[2]) ---
    pmu.cmac_data_size = data_size_img if cand.get('dsz', 'real') == 'real' else 0

    # --- (b) versione nell'header WPR (che l'ACR appende al preimage) ---
    pmu.bin_version_override = cand['ver']

    # --- (e) sec_code nel bld desc ---
    if cand.get('sec', False):
        pmu.sec_code = (0, pmu.app_resident_code_size)      # CODE marcato secure (non_sec=0)
        pmu.non_sec = (0, 0)
    else:
        pmu.sec_code = (0, 0)
        pmu.non_sec = (pmu.app_resident_code_offset, pmu.app_resident_code_size)

    # coerenza minima: regione entro l'immagine scritta (+pad fino all'allineamento 4096 e' zero deterministico)
    assert pmu.cmac_ucode_size + pmu.cmac_data_size <= align(eff_len, 4096), \
        'candidato %s: regione firmata oltre l\'immagine allineata' % cand['label']
    return dict(usz=pmu.cmac_ucode_size, dsz=pmu.cmac_data_size, ver=cand['ver'],
                img=cand.get('img', 'full'), sec=cand.get('sec', False), eff_len=eff_len)

def assemble(variant, cand):
    report = []
    def say(s=''): report.append(s)
    pmu = lsfw_pmu_real(variant)
    eff = apply_candidate(pmu, cand, variant)
    others = [lsfw_bl_inst_data_sig(LSF_FECS, 'FECS', 'gp107/gr/fecs_', 0),
              lsfw_bl_inst_data_sig(LSF_GPCCS, 'GPCCS', 'gp107/gr/gpccs_', LSF_FORCE_PRIV_LOAD),
              lsfw_sig_image_desc_v1(LSF_SEC2, 'SEC2', 'gp102/sec2/')]
    for o in others:
        o.img_eff = o.img
        o.cmac_ucode_size = o.ucode_size
        o.cmac_data_size = o.data_size
        o.bin_version_override = None
        o.non_sec = (o.app_resident_code_offset, o.app_resident_code_size)
    lsfws = [pmu] + others
    rtos_id = LSF_SEC2

    # gp102_acr_wpr_layout (usa img_eff per il PMU, cosi' 'noheader' riduce di bl_size)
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

    blob = bytearray(wpr_size)
    off = 0
    for l in lsfws:
        assert len(l.sig) == SZ_SIG
        bin_version = l.bin_version_override if l.bin_version_override is not None else u32(l.sig, 80)
        struct.pack_into('<6I', blob, off, l.id, l.off_lsb, LSF_SEC2, 1 if (rtos_id and l.id != rtos_id) else 0,
                         bin_version, WPR_HEADER_V1_STATUS_COPY)
        l.bin_version, l.lazy = bin_version, (1 if l.id != rtos_id else 0)
        off += SZ_WPR_HDR
        sig_w = bytearray(l.sig); struct.pack_into('<I', sig_w, 72, l.id); l.sig_w = bytes(sig_w)
        l.sig_fid_orig = u32(l.sig, 72)
        blob[l.off_lsb:l.off_lsb + SZ_SIG] = l.sig_w
        # LSB tail: t[1]=ucode_size (regione CMAC), t[2]=data_size (dichiarata); t[7..10] = geometria app reale
        l.tail = (l.off_img, l.cmac_ucode_size, l.cmac_data_size, l.bootloader_size, l.bootloader_imem_offset,
                  l.off_bld, l.bl_data_size, l.app_start_offset + l.app_resident_code_offset,
                  l.app_resident_code_size, l.app_start_offset + l.app_resident_data_offset,
                  l.app_resident_data_size, l.flags)
        struct.pack_into('<12I', blob, l.off_lsb + SZ_SIG, *l.tail)
        blob[l.off_img:l.off_img + len(l.img_eff)] = l.img_eff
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
        l.bld_argcv = v2_tail if l.bld_kind == 'v2' else None
        assert len(b) == l.bld_size
        blob[l.off_bld:l.off_bld + len(b)] = b
        l.bld = (ctx, code + WPR_START, data + WPR_START)
    struct.pack_into('<I', blob, off, INVALID)

    # ---- verifiche (region-aware per il PMU) ----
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
        check(blob[lsb:lsb + SZ_SIG] == l.sig_w and struct.unpack_from('<I', blob, lsb + 72)[0] == l.id, '%s: firma/falcon_id' % l.name)
        t = struct.unpack_from('<12I', blob, lsb + SZ_SIG)
        check(t == l.tail, '%s: coda LSB' % l.name)
        check(t[0] % 4096 == 0 and blob[t[0]:t[0] + len(l.img_eff)] == l.img_eff, '%s: immagine' % l.name)
        check(t[5] % 256 == 0 and t[5] + t[6] <= wpr_size, '%s: bl_data' % l.name)
        check(t[0] + t[1] + t[2] <= wpr_size, '%s: regione CMAC entro WPR' % l.name)
        check(t[7] + t[8] <= len(l.img_eff) and t[9] + t[10] <= len(l.img_eff), '%s: app entro immagine' % l.name)
        if l.id != LSF_PMU:   # per gli altri falcon tieni il vincolo stretto di rev07
            check(t[1] + t[2] == l.bootloader_size + l.app_size, '%s: ucode+data' % l.name)
        o += SZ_WPR_HDR
    check(seen == [l.id for l in lsfws], 'ordine/ID')

    sha = hashlib.sha256(blob).hexdigest()
    say('# WPR ACR GP107 (costruisci_wpr_09_preimage.py) - PMU fid=0 [%s] - candidato %s' % (variant, cand['label']))
    say('# %s' % cand['desc'])
    say('WPR_START 0x%08x, ombra 0x%08x, alloc 0x%x, wpr_size 0x%x (%d byte)'
        % (WPR_START, WPR_START - alloc // 2, alloc, wpr_size, wpr_size))
    say('PMU override: ucode_size(t1)=0x%x data_size(t2)=0x%x bin_version=%d img=%s sec_code=%s'
        % (eff['usz'], eff['dsz'], eff['ver'], eff['img'], eff['sec']))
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
    return blob, sha, '\n'.join(report) + '\n', errors, eff

# ---- matrice candidati (RAGIONATA, un asse alla volta dal baseline; e0699 sempre fissa) ----
# label, desc, override. usz: base|cd|whole|alt|dmem+|dmem-  dsz: real|zero  ver: 0|1|2  img: full|noheader  sec: bool
CANDS = [
    dict(label='C00_base_v2',        usz='base',  dsz='real', ver=2, img='full',     sec=False,
         desc='(a)base bl+code  (b)ver=2(reale e0699)  (e)data reale. == rev07 BASELINE (ancora di controllo; gia 0x0b in TEST_59).'),
    dict(label='C01_base_v0',        usz='base',  dsz='real', ver=0, img='full',     sec=False,
         desc='(b) version=0 nell header WPR (se l ACR non appende alcuna version al preimage).'),
    dict(label='C02_base_v1',        usz='base',  dsz='real', ver=1, img='full',     sec=False,
         desc='(b) version=1 nell header WPR.'),
    dict(label='C03_dmemplus_v2',    usz='dmem+', dsz='real', ver=2, img='full',     sec=False,
         desc='(c) reserved-DMEM 0x200 INCLUSO nella regione firmata (ucode_size = data_off + 0x200).'),
    dict(label='C04_dmemminus_v2',   usz='dmem-', dsz='real', ver=2, img='full',     sec=False,
         desc='(c) reserved-DMEM 0x200 ESCLUSO (ucode_size = data_off - 0x200).'),
    dict(label='C05_codedata_v2',    usz='cd',    dsz='zero', ver=2, img='full',     sec=False,
         desc='(a) regione = bl+code+DATA firmati insieme (ucode_size=data_off+data_size, data_size dichiarata=0).'),
    dict(label='C06_whole_v2',       usz='whole', dsz='zero', ver=2, img='full',     sec=False,
         desc='(a) regione = IMMAGINE INTERA firmata (ucode_size=len(img), data_size=0).'),
    dict(label='C07_altreg_v2',      usz='alt',   dsz='zero', ver=2, img='full',     sec=False,
         desc='(a) regione alt-desc del TEST_64 (0x3a20/0x3820) ma ORA con la firma giusta e0699.'),
    dict(label='C08_codedata_v0',    usz='cd',    dsz='zero', ver=0, img='full',     sec=False,
         desc='(a)+(b) bl+code+data + version=0.'),
    dict(label='C09_whole_v0',       usz='whole', dsz='zero', ver=0, img='full',     sec=False,
         desc='(a)+(b) immagine intera + version=0.'),
    dict(label='C10_seccode_v2',     usz='base',  dsz='real', ver=2, img='full',     sec=True,
         desc='(e) CODE marcato SECURE nel bld desc (non_sec=0, sec_code=whole code); regione/version baseline.'),
    dict(label='C11_noheader_v2',    usz='cd',    dsz='zero', ver=2, img='noheader', sec=False,
         desc='(d) header immagine FUORI dalla regione: firma code+data SENZA bootloader 0x100. Puo essere rifiutato dal kext (esito comunque informativo).'),
    dict(label='C12_noheader_v0',    usz='cd',    dsz='zero', ver=0, img='noheader', sec=False,
         desc='(d)+(b) code+data senza bootloader + version=0.'),
]

os.makedirs(outbase, exist_ok=True)
idx = ['# INDICE CANDIDATI - costruisci_wpr_09_preimage.py (STRADA 1: sweep preimage, firma e0699 FISSA)',
       '# WPR_START 0x%08x  varianti: %s  pmu_reali: %s' % (WPR_START, ','.join(VARIANTS), PMU_REALI),
       '# baseline C00 = rev07 (atteso 0x0b, ancora di controllo). Il runner TEST_65 prova in ordine e si ferma al 1o != 0x0b.',
       '# formato: <variant>_<label>  sha256  |  ucode_size data_size ver img sec  |  descrizione', '']
print('=== costruisci_wpr_09_preimage.py  WPR_START 0x%08x ===' % WPR_START)
any_err = False
for variant in VARIANTS:
    for cand in CANDS:
        blob, sha, rep, errors, eff = assemble(variant, cand)
        d = os.path.join(outbase, '%s_%s' % (variant, cand['label']))
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'wpr_blob_01.bin'), 'wb').write(blob)
        open(os.path.join(d, 'wpr_rapporto_01.txt'), 'w').write(rep)
        tag = 'OK' if not errors else 'ERRORI(%s)' % ';'.join(errors)
        print('  %-20s %s  %s  usz=0x%x dsz=0x%x ver=%d img=%s sec=%s' %
              (variant + '/' + cand['label'], sha, tag, eff['usz'], eff['dsz'], eff['ver'], eff['img'], eff['sec']))
        idx.append('%s_%s  %s  |  0x%x 0x%x %d %s %s  |  %s'
                   % (variant, cand['label'], sha, eff['usz'], eff['dsz'], eff['ver'], eff['img'], eff['sec'], cand['desc']))
        if errors: any_err = True
    idx.append('')
open(os.path.join(outbase, 'INDICE_CANDIDATI.txt'), 'w').write('\n'.join(idx) + '\n')
print('--- indice: %s/INDICE_CANDIDATI.txt  (%d candidati x %d varianti = %d blob) ---'
      % (outbase, len(CANDS), len(VARIANTS), len(CANDS) * len(VARIANTS)))
sys.exit(1 if any_err else 0)
