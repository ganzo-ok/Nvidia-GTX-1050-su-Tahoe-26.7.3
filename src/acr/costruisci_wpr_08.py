#!/usr/bin/env python3
"""rev. 08 (sera-17b): come rev.07 MA usa la FIRMA DAL BUNDLE IMMAGINE (prdKeys = k1507/k1508 per e1505,
k1884/k1885 per e1882) con metadati dal descrittore embedded (bVersioning=0, version=0): ipotesi sera-17b che la
firma LS reale del PMU sia quella accoppiata all'immagine, non e0699. Vedi HANDOFF_LINUX_sera17c.

ORIGINALE rev.07 (sera-13): impacchetta il PMU VERO di GP107 (falconId=0) con la firma e l'immagine REALI estratte
dal blob 580, scoperte reverse-engineering del selettore PMU di RM (HANDOFF_LINUX_sera13_02/03).

SVOLTA (sera-12/13): i "PMU" usati finora (k2197/2200/2203/2206) erano in realta' SEC2 (falconId=7, kdf b1).
L'ACR deriva la chiave CMAC da falconId=0 ma la firma era di un id-7 -> CMAC mai valida -> mbox0=0x0b per ogni
payload (bit-identico). Il vero PMU (id 0, kdf b6) sta negli archivi bindata: firme e0696..e0703, immagini e16xx.
Per GP107 (halImpl=33): FIRMA = e0699 (v2), IMMAGINE = e1505 (primaria) / e1882 (alternativa).

Formato PMU (diverso dal SEC2): l'immagine e' un blob falcon GREZZO [bootloader|code|data] e il descrittore di
geometria e' una struct COMPATTA di 9 u32 (la coppia bindata eXXXX+1), NON il desc 656B stile SEC2. Le 9 u32 sono
tre coppie (offset,size): bootloader (0x0, blSize), code (blSize, codeSize), data (ucodeSize, dataSize), piu' un
contatore. Mapping verificato byte-per-byte con l'immagine (vedi STAFFETTA_LINUX_sera13 e commenti sotto).
  e1506 (per e1505): [0x0, 0x100, 0x2b00, 0x1000, 0x1, 0x100, 0x2a00, 0x100, 0x0]
    -> bootloader@0 size 0x100 | code@0x100 size 0x2a00 | data@0x2b00 size 0x1000 | ucode_size 0x2b00
Firma e0699: falconId gia' 0, version 2, kdf b6 -> NESSUNA riscrittura di falcon_id (a differenza di rev.05/06).
Bld desc del PMU: v2dmem (ctx_dma=FALCON_DMAIDX_UCODE=0, args in DMEM; NON l'EMEM del SEC2).

Uso:
  python3 -I costruisci_wpr_07.py <fwdir> <sha_file> <outdir> <WPR_START> <pmu_reali_dir> <variant> [PMU_BLD]
    <variant>  = e1505 (primaria, GP107) | e1882 (alternativa)
    [PMU_BLD]  = v2dmem (default) | v2noargs | v2emem
WPR_START tipico 0xffe80000. Gli altri falcon (FECS/GPCCS/SEC2) identici a rev.06.

NB CMAC: si assume che l'ACR firmi la regione [ucodeOffset, ucodeOffset+ucodeSize) (il codice). Se il Mac da' ancora
0x0b con entrambe le immagini, la prossima iterazione deve variare la regione firmata (code vs code+data) e/o la
scelta immagine: questo e' l'unico punto non confermato per via statica.
"""
import hashlib, os, struct, sys

WPR_START = int(sys.argv[4], 0)
PMU_REALI = sys.argv[5]                                  # cartella con le immagini/firme/desc reali del PMU
PMU_VARIANT = sys.argv[6] if len(sys.argv) > 6 else 'e1505'
PMU_BLD = sys.argv[7] if len(sys.argv) > 7 else 'v2dmem'
PMU_DMEM_SIZE = int(sys.argv[8], 0) if len(sys.argv) > 8 else 0x10000
PMU_CMDLINE_SIZE = 0x100
PMU_ARGV_DMEM = PMU_DMEM_SIZE - PMU_CMDLINE_SIZE
assert PMU_BLD in ('v2dmem', 'v2noargs', 'v2emem'), 'PMU_BLD sconosciuto: ' + PMU_BLD
assert PMU_VARIANT in ('e1505', 'e1882'), 'variant sconosciuta: ' + PMU_VARIANT

# mappa variante -> (immagine, desc 9-u32, firma). La firma GP107 e' sempre e0699 (v2) per entrambe le immagini.
PMU_FILES = {
    'e1505': ('e1505_img_17152.bin', 'e1506_desc9_geom.bin', 'e1505_sig_bundle_k1507_8.bin'),
    'e1882': ('e1882_img_16640.bin', 'e1883_desc9_geom.bin', 'e1882_sig_bundle_k1884_5.bin'),
}
PMU_SHA = {   # sha256 attesi (registro sera-13); verifica di integrita'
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

fwdir, shafile, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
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

report = []
def say(s=''): report.append(s); print(s)

class Lsfw:
    pass

def lsfw_bl_inst_data_sig(fid, name, path, flags):
    """nvkm_acr_lsfw_load_bl_inst_data_sig + gm200_gr_*_acr (FECS, GPCCS)"""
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
    l.src = dict(bl=len(bl), bl_code_off=code_off, bl_code_size=code_size, bl_start_tag=start_tag,
                 bl_data_avail=len(bldata), inst=len(inst), data=len(data))
    return l

def lsfw_sig_image_desc_v1(fid, name, path):
    """nvkm_acr_lsfw_load_sig_image_desc_v1 (SEC2) - desc 656B, 13 u32 di geometria a off 80"""
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = fid, name, 0, 'v2', SZ_BLD_V2
    l.sig, l.img, desc = load(path + 'sig-1.bin'), load(path + 'image-1.bin'), load(path + 'desc-1.bin')
    f = struct.unpack_from('<4I', desc, 0)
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
    l.src = dict(descriptor_size=f[0], image_size=f[1], image_file=len(l.img), bl_start=bl_start, bl_size=bl_size)
    return l

def lsfw_pmu_real(variant):
    """PMU VERO di GP107 (sera-13). Immagine falcon grezza + desc COMPATTO 9 u32 + firma e0699 (fid0 v2).
    Le 9 u32 sono tre coppie (offset,size): bootloader=(g0,g1), code=(g5,g6), data=(g2,g3), + contatore g4.
    Verificato con l'immagine: bootloader [0,0x100), code [0x100,0x2b00), data [0x2b00,0x3b00)."""
    imgfn, descfn, sigfn = PMU_FILES[variant]
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = LSF_PMU, 'PMU(%s)' % variant, 0, 'v2', SZ_BLD_V2
    l.img = load_pmu(imgfn); l.sig = load_pmu(sigfn); desc = load_pmu(descfn)
    assert len(l.sig) == SZ_SIG and len(desc) == 36, 'PMU: dimensioni firma/desc inattese'
    g = struct.unpack_from('<9I', desc, 0)
    bl_off, bl_size      = g[0], g[1]       # bootloader (offset, size)
    code_off, code_size  = g[5], g[6]       # resident code (offset, size)
    data_off, data_size  = g[2], g[3]       # resident data (offset, size)  [= ucode_size, data_size]
    # coerenza col layout dell'immagine (fallisce se il mapping del desc fosse sbagliato)
    assert bl_off == 0, 'PMU desc: bootloader non a offset 0 (%#x)' % bl_off
    assert code_off == bl_size, 'PMU desc: code_off %#x != bl_size %#x' % (code_off, bl_size)
    assert data_off == code_off + code_size, 'PMU desc: data_off %#x != code_off+code_size %#x' % (data_off, code_off + code_size)
    assert data_off + data_size <= len(l.img), 'PMU desc: data oltre l\'immagine'
    l.bootloader_size = bl_size                 # gia' allineato 0x100
    l.bootloader_imem_offset = 0                # dall'header immagine (offset 12 low16 = 0)
    l.app_start_offset = bl_size                # l'app comincia dopo il bootloader
    l.app_imem_entry = 0
    l.app_resident_code_offset = 0              # relativo ad app_start
    l.app_resident_code_size = code_size
    l.app_resident_data_offset = code_size      # i dati seguono il codice
    l.app_resident_data_size = data_size
    l.app_size = l.app_resident_data_offset + l.app_resident_data_size
    l.ucode_size = align(l.app_resident_data_offset, 256) + l.bootloader_size   # = data_off (0x2b00)
    l.data_size = l.app_size + l.bootloader_size - l.ucode_size                 # = data_size (0x1000)
    assert l.ucode_size == data_off and l.data_size == data_size, 'PMU: ucode/data incoerenti col desc'
    l.src = dict(variant=variant, img=len(l.img), desc9=[hex(x) for x in g], sig_fid=u32(l.sig, 72),
                 sig_ver=u32(l.sig, 80), sig_kdf=l.sig[176:180].hex())
    return l

# ordine per ID crescente (PMU 0, FECS 2, GPCCS 3, SEC2 7)
pmu = lsfw_pmu_real(PMU_VARIANT)
lsfws = [pmu,
         lsfw_bl_inst_data_sig(LSF_FECS, 'FECS', 'gp107/gr/fecs_', 0),
         lsfw_bl_inst_data_sig(LSF_GPCCS, 'GPCCS', 'gp107/gr/gpccs_', LSF_FORCE_PRIV_LOAD),
         lsfw_sig_image_desc_v1(LSF_SEC2, 'SEC2', 'gp102/sec2/')]
rtos_id = LSF_SEC2

# gp102_acr_wpr_layout
wpr = 11 * SZ_WPR_HDR
wpr = align(wpr, 256)
wpr += 0x100
for l in lsfws:
    wpr = align(wpr, 256); l.off_lsb = wpr; wpr += SZ_LSB
    wpr = align(wpr, 4096); l.off_img = wpr; wpr += len(l.img)
    wpr = align(wpr, 256); l.off_bld = wpr
    l.bl_data_size = align(l.bld_size, 256); wpr += l.bl_data_size
wpr_size = wpr
alloc = align(wpr_size, 0x40000) << 1
assert alloc <= 0x200000, 'pacchetto WPR oltre 1 MiB: rivedere WPR_START/dimensione'

blob = bytearray(wpr_size)
off = 0
for l in lsfws:
    assert len(l.sig) == SZ_SIG
    bin_version = u32(l.sig, 80)
    struct.pack_into('<6I', blob, off, l.id, l.off_lsb, LSF_SEC2, 1 if (rtos_id and l.id != rtos_id) else 0,
                     bin_version, WPR_HEADER_V1_STATUS_COPY)
    l.bin_version, l.lazy = bin_version, (1 if l.id != rtos_id else 0)
    off += SZ_WPR_HDR
    # firma: riscrivi falcon_id = id (offset 72). Per il PMU e0699 e' GIA' 0 -> no-op; per SEC2/FECS/GPCCS gia' giusto.
    sig_w = bytearray(l.sig); struct.pack_into('<I', sig_w, 72, l.id); l.sig_w = bytes(sig_w)
    l.sig_fid_orig = u32(l.sig, 72)
    blob[l.off_lsb:l.off_lsb + SZ_SIG] = l.sig_w
    l.tail = (l.off_img, l.ucode_size, l.data_size, l.bootloader_size, l.bootloader_imem_offset, l.off_bld,
              l.bl_data_size, l.app_start_offset + l.app_resident_code_offset, l.app_resident_code_size,
              l.app_start_offset + l.app_resident_data_offset, l.app_resident_data_size, l.flags)
    struct.pack_into('<12I', blob, l.off_lsb + SZ_SIG, *l.tail)
    blob[l.off_img:l.off_img + len(l.img)] = l.img
    base = l.off_img + l.app_start_offset
    code = base + l.app_resident_code_offset if l.bld_kind == 'v1' else base
    data = base + l.app_resident_data_offset
    ctx = FALCON_DMAIDX_UCODE if l.bld_kind == 'v1' else FALCON_SEC2_DMAIDX_UCODE
    v2_tail = (1, SEC2_EMEM_ADDR)
    l.bld_mode = 'sec2/v2emem' if l.bld_kind == 'v2' else 'v1'
    if l.id == LSF_PMU and l.bld_kind == 'v2':
        l.bld_mode = 'PMU/' + PMU_BLD
        if PMU_BLD == 'v2dmem':     ctx = FALCON_DMAIDX_UCODE;      v2_tail = (1, PMU_ARGV_DMEM)
        elif PMU_BLD == 'v2noargs': ctx = FALCON_DMAIDX_UCODE;      v2_tail = (0, 0)
        elif PMU_BLD == 'v2emem':   ctx = FALCON_SEC2_DMAIDX_UCODE; v2_tail = (1, SEC2_EMEM_ADDR)
    fields = [0] * 8 + [ctx]
    b = struct.pack('<8I', *fields[:8]) + struct.pack('<I', ctx) + struct.pack('<Q', code + WPR_START) + \
        struct.pack('<5I', l.app_resident_code_offset, l.app_resident_code_size, 0, 0, l.app_imem_entry) + \
        struct.pack('<Q', data + WPR_START) + struct.pack('<I', l.app_resident_data_size)
    if l.bld_kind == 'v2': b += struct.pack('<2I', *v2_tail)
    l.bld_argcv = v2_tail if l.bld_kind == 'v2' else None
    assert len(b) == l.bld_size
    blob[l.off_bld:l.off_bld + len(b)] = b
    l.bld = (ctx, code + WPR_START, data + WPR_START)
struct.pack_into('<I', blob, off, INVALID)

# ---- verifiche ----
errors = []
def check(cond, msg):
    if not cond: errors.append(msg)
seen = []
o = 0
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
    check(t[0] % 4096 == 0 and blob[t[0]:t[0] + len(l.img)] == l.img, '%s: immagine' % l.name)
    check(t[5] % 256 == 0 and t[5] + t[6] <= wpr_size, '%s: bl_data' % l.name)
    check(t[0] + t[1] + t[2] <= wpr_size and t[1] + t[2] == l.bootloader_size + l.app_size, '%s: ucode+data' % l.name)
    check(t[7] + t[8] <= len(l.img) and t[9] + t[10] <= len(l.img), '%s: app' % l.name)
    o += SZ_WPR_HDR
check(seen == [l.id for l in lsfws], 'ordine/ID')
check(alloc <= 0x200000, 'dimensione')

# ---- rapporto ----
os.makedirs(outdir, exist_ok=True)
sha = hashlib.sha256(blob).hexdigest()
say('# Pacchetto WPR ACR GP107 (costruisci_wpr_07.py) - PMU VERO fid=0 [%s] bld=%s' % (PMU_VARIANT, PMU_BLD))
say('WPR_START 0x%08x, ombra 0x%08x, allocazione 0x%x (ombra + WPR), wpr_size 0x%x (%d byte)'
    % (WPR_START, WPR_START - alloc // 2, alloc, wpr_size, wpr_size))
for l in lsfws:
    say('')
    say('## %s (ID %d) %s' % (l.name, l.id, l.src))
    say('  wpr_header: lsb_offset 0x%x owner %d lazy %d bin_version %d status COPY' % (l.off_lsb, LSF_SEC2, l.lazy, l.bin_version))
    say('  firma: falcon_id originale %d -> riscritto %d' % (l.sig_fid_orig, l.id))
    say('  bootloader_size 0x%x imem_off 0x%x | app_start 0x%x size 0x%x imem_entry 0x%x' %
        (l.bootloader_size, l.bootloader_imem_offset, l.app_start_offset, l.app_size, l.app_imem_entry))
    say('  resident code 0x%x/0x%x data 0x%x/0x%x | ucode_size 0x%x data_size 0x%x' %
        (l.app_resident_code_offset, l.app_resident_code_size, l.app_resident_data_offset,
         l.app_resident_data_size, l.ucode_size, l.data_size))
    say('  offset: lsb 0x%x img 0x%x (%d byte) bld 0x%x (bl_data_size 0x%x)' % (l.off_lsb, l.off_img, len(l.img), l.off_bld, l.bl_data_size))
    say('  lsb tail: ' + ' '.join('0x%x' % x for x in l.tail))
    say('  bld %s [%s]: ctx_dma %d code_dma_base 0x%x data_dma_base 0x%x%s' %
        (l.bld_kind, l.bld_mode, l.bld[0], l.bld[1], l.bld[2],
         (' argc %d argv 0x%x' % l.bld_argcv) if l.bld_argcv is not None else ''))
say('')
say('verifiche: %s' % ('tutte superate' if not errors else 'ERRORI: ' + '; '.join(errors)))
say('sha256 %s' % sha)
open(os.path.join(outdir, 'wpr_blob_01.bin'), 'wb').write(blob)
open(os.path.join(outdir, 'wpr_rapporto_01.txt'), 'w').write('\n'.join(report) + '\n')
sys.exit(1 if errors else 0)
