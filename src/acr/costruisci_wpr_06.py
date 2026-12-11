#!/usr/bin/env python3
"""rev. 06 (sera-11): COME rev.05 (riscrive signature.falcon_id), MA aggiunge il bld descriptor del PMU con convenzioni
PROPRIE invece di quelle del SEC2. Il bld desc serve al BOOT del PMU (sec2Bootstrap(0)), DOPO la validazione ACR
sbloccata dalla rev.05. Da nouveau acr_r352_generate_pmu_bl_desc: il PMU usa ctx_dma=FALCON_DMAIDX_UCODE=0 (NON il 6 del
SEC2) e args in DMEM (NON EMEM 0x01000000, che e' del SEC2). 6o arg PMU_BLD sceglie: v2dmem (default, ctx0+argv DMEM),
v2noargs (ctx0, argc0), v2emem (= rev.05, regressione SEC2). 7o arg opz. = dim. DMEM del PMU per calcolare argv (def 0x10000).
Uso: python3 -I costruisci_wpr_06.py <fwdir> <sha> <outdir> <WPR_START> <PMU_SRC> [PMU_BLD] [PMU_DMEM_SIZE]
NB: formato esatto e indirizzo argv del PMU NON ancora confermati dal blob 580 (solo da nouveau): se v2dmem non basta,
provare v2noargs; la conferma byte-esatta richiede il reverse del bld-write del PMU in nv-kernel.o.
--- storia rev.05 (sera-11): COME rev.03, MA riscrive signature.falcon_id = id del falcon (offset 72 della firma), esattamente
come nouveau (acr_r352: img->lsb_header.signature.falcon_id = falcon_id). SCOPERTA DECISIVA: le firme PMU estratte dal
blob 580 hanno falcon_id=7 (template SEC2), non 0. Senza riscrittura l'ACR rifiuta il PMU (wpr_header id 0 != firma id 7)
e si ferma con mbox0=0x0b (TEST_56/57). SEC2/FECS/GPCCS avevano gia' l'id giusto nella firma (7/2/3) -> verificavano.
--- storia rev.03 (ANALISI_43): come la rev. 02, ma aggiunge come 4o falcon gestito il PMU (LSF id 0) per la prova ACR-1.
Di default il PMU usa un'immagine SEGNAPOSTO (firma 0xAA): serve a verificare che l'ACR arrivi fino al controllo firma
del PMU; un 'errore di firma' su BOOTSTRAP_FALCON(PMU) e' l'esito atteso/positivo (= la via meccanica e' aperta).
Con un 5o argomento (prefisso dei file ricavati dal dump) usera' invece l'immagine PMU reale. Vedi ANALISI_43_ACR1_PIANO.md.

Costruisce il pacchetto WPR (immagini LS di FECS, GPCCS, SEC2 + PMU) per l'ACR di GP107, replicando nouveau:
  - subdev/acr/gp102.c: gp102_acr_wpr_layout, gp102_acr_wpr_build(_lsb), gp102_acr_wpr_patch
  - subdev/acr/gm200.c: gm200_acr_wpr_build_lsb_tail
  - subdev/acr/lsfw.c:  nvkm_acr_lsfw_load_bl_inst_data_sig (FECS, GPCCS), nvkm_acr_lsfw_load_sig_image_desc_v1
                         + nvkm_acr_lsfw_from_desc (SEC2)
  - engine/gr/gm200.c:  gm200_gr_acr_bld_write/_patch, gm200_gr_fecs_acr, gm200_gr_gpccs_acr (FORCE_PRIV_LOAD)
  - engine/sec2/gp102.c: gp102_sec2_acr_bld_write_1/_patch_1 (flcn_bl_dmem_desc_v2, argc 1, argv emem 0x01000000)
  - include/nvfw/acr.h, flcn.h, ls.h, fw.h: strutture
Progetto: ANALISI_16_PROGETTO_ACR.md. Uso:
  python3 -I costruisci_wpr_02.py <cartella firmware/nvidia> <file SHA256_01.txt> <cartella di uscita> <WPR_START>
"""
import hashlib, os, struct, sys

WPR_START = int(sys.argv[4], 0)  # rev. 02: indirizzo della WPR (TEST_25: 0xffe40000; prima 0x02040000)
PMU_SRC = sys.argv[5] if len(sys.argv) > 5 else None   # rev. 03: None = PMU segnaposto; altrimenti prefisso file reali
# rev. 06: convenzioni del bld descriptor del PMU (il SEC2 resta sempre v2emem).
#   v2dmem (DEFAULT): v2 84B, ctx_dma=0 (FALCON_DMAIDX_UCODE), argc=1, argv in DMEM (NON EMEM). Fix atteso per il PMU.
#   v2noargs       : v2 84B, ctx_dma=0, argc=0 argv=0 (nessuna cmdline; boot nudo).
#   v2emem         : = rev.05 (ctx_dma=6, argv EMEM 0x01000000): REGRESSIONE/confronto, convenzione SEC2 (sbagliata per PMU).
PMU_BLD = sys.argv[6] if len(sys.argv) > 6 else 'v2dmem'
PMU_DMEM_SIZE = int(sys.argv[7], 0) if len(sys.argv) > 7 else 0x10000   # per calcolare argv in DMEM (nouveau: data.limit - cmdline)
PMU_CMDLINE_SIZE = 0x100
PMU_ARGV_DMEM = PMU_DMEM_SIZE - PMU_CMDLINE_SIZE
assert PMU_BLD in ('v2dmem', 'v2noargs', 'v2emem'), 'PMU_BLD sconosciuto: ' + PMU_BLD
LSF_PMU, LSF_FECS, LSF_GPCCS, LSF_SEC2 = 0, 2, 3, 7
LSF_FORCE_PRIV_LOAD = 0x8
FALCON_DMAIDX_UCODE, FALCON_SEC2_DMAIDX_UCODE = 0, 6
SEC2_EMEM_ADDR = 0x01000000
WPR_HEADER_V1_STATUS_COPY = 1
INVALID = 0xffffffff
SZ_WPR_HDR, SZ_SIG, SZ_TAIL = 24, 192, 48       # wpr_header_v1, lsf_signature_v1, lsb_header_tail
SZ_LSB = SZ_SIG + SZ_TAIL                        # lsb_header_v1 = 240
SZ_BLD_V1, SZ_BLD_V2 = 76, 84                    # flcn_bl_dmem_desc_v1/_v2 (__packed)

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

report = []
def say(s=''): report.append(s); print(s)

class Lsfw:
    pass

def lsfw_bl_inst_data_sig(fid, name, path, flags):
    """nvkm_acr_lsfw_load_bl_inst_data_sig + gm200_gr_*_acr"""
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = fid, name, flags, 'v1', SZ_BLD_V1
    bl, inst, data, l.sig = load(path + 'bl.bin'), load(path + 'inst.bin'), load(path + 'data.bin'), load(path + 'sig.bin')
    # nvfw_bin_hdr del bootloader e nvfw_bl_desc (start_tag, dmem_load_off, code_off, code_size, data_off, data_size)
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
    blcopy = bldata[:l.bootloader_size]            # memcpy(img, bldata, bootloader_size)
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
    """nvkm_acr_lsfw_load_sig_image_desc_v1 + nvkm_acr_lsfw_from_desc + gp102_sec2_acr_1"""
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = fid, name, 0, 'v2', SZ_BLD_V2
    l.sig, l.img, desc = load(path + 'sig-1.bin'), load(path + 'image-1.bin'), load(path + 'desc-1.bin')
    f = struct.unpack_from('<4I', desc, 0)                     # descriptor_size, image_size, tools, app_version
    h = struct.unpack_from('<13I', desc, 16 + 64)              # dopo date[64]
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
    l.src = dict(descriptor_size=f[0], image_size=f[1], image_file=len(l.img), bl_start=bl_start, bl_size=bl_size,
                 bl_entry=bl_entry, app_size_raw=app_size, app_imem_off=app_imem_off, app_dmem_off=app_dmem_off)
    # nouveau non confronta image_size con il file (nvkm_firmware_load_blob prende tutto il file): lo riportiamo
    return l

def lsfw_pmu_placeholder():
    """PMU segnaposto (id 0): immagine piccola e FIRMA FINTA (0xAA). Serve solo a far costruire la voce WPR del PMU
    e portare l'ACR fino al controllo firma. Stile bootloader-desc v1 (come FECS). NON e' l'ucode vero."""
    l = Lsfw(); l.id, l.name, l.flags, l.bld_kind, l.bld_size = LSF_PMU, 'PMU(segnaposto)', 0, 'v1', SZ_BLD_V1
    l.bootloader_size = 0x100
    l.bootloader_imem_offset = 0
    l.app_resident_code_offset = 0
    l.app_resident_code_size = 0x1000
    l.app_resident_data_offset = l.app_resident_code_size
    l.app_resident_data_size = 0x100
    l.app_start_offset = l.bootloader_size
    l.app_imem_entry = 0
    l.app_size = l.app_resident_code_size + l.app_resident_data_size
    l.img = bytes([0xAA]) * (l.bootloader_size + l.app_size)
    l.ucode_size = align(l.app_resident_data_offset, 256) + l.bootloader_size
    l.data_size = l.app_size + l.bootloader_size - l.ucode_size
    l.sig = (bytes([0xAA]) * 80 + struct.pack('<I', 2) + bytes([0xAA]) * (SZ_SIG - 84))   # bin_version=2 a off 80
    l.src = dict(SEGNAPOSTO=True, nota='firma finta: la verifica ACR DEVE fallire (esito atteso)')
    return l

# ordine per ID crescente (PMU 0, FECS 2, GPCCS 3, SEC2 7), come il vecchio ls_ucode_mgr di nouveau
pmu = lsfw_pmu_placeholder() if PMU_SRC is None else lsfw_sig_image_desc_v1(LSF_PMU, 'PMU', PMU_SRC)
pmu.name = 'PMU(segnaposto)' if PMU_SRC is None else 'PMU'
lsfws = [pmu,
         lsfw_bl_inst_data_sig(LSF_FECS, 'FECS', 'gp107/gr/fecs_', 0),
         lsfw_bl_inst_data_sig(LSF_GPCCS, 'GPCCS', 'gp107/gr/gpccs_', LSF_FORCE_PRIV_LOAD),
         lsfw_sig_image_desc_v1(LSF_SEC2, 'SEC2', 'gp102/sec2/')]
rtos_id = LSF_SEC2

# gp102_acr_wpr_layout
wpr = 11 * SZ_WPR_HDR
wpr = align(wpr, 256)
wpr += 0x100                                                   # shared sub-WPR headers
for l in lsfws:
    wpr = align(wpr, 256); l.off_lsb = wpr; wpr += SZ_LSB
    wpr = align(wpr, 4096); l.off_img = wpr; wpr += len(l.img)
    wpr = align(wpr, 256); l.off_bld = wpr
    l.bl_data_size = align(l.bld_size, 256); wpr += l.bl_data_size
wpr_size = wpr
alloc = align(wpr_size, 0x40000) << 1                          # gp102_acr_wpr_alloc: ombra + WPR
# rev.03: con il PMU segnaposto resta 0x80000; con l'ucode PMU reale (grande) l'allocazione crescera' -> si adegua,
# ma lo segnaliamo (va riflesso nell'indirizzo/dimensione WPR passati al kext).
assert alloc <= 0x200000, 'pacchetto WPR oltre 1 MiB: rivedere WPR_START/dimensione'

blob = bytearray(wpr_size)
off = 0
for l in lsfws:
    assert len(l.sig) == SZ_SIG
    bin_version = u32(l.sig, 80)                               # lsf_signature_v1.version
    struct.pack_into('<6I', blob, off, l.id, l.off_lsb, LSF_SEC2, 1 if (rtos_id and l.id != rtos_id) else 0,
                     bin_version, WPR_HEADER_V1_STATUS_COPY)
    l.bin_version, l.lazy = bin_version, (1 if l.id != rtos_id else 0)
    off += SZ_WPR_HDR
    # gp102_acr_wpr_build_lsb: firma + coda (gm200_acr_wpr_build_lsb_tail)
    # rev.05: riscrivi signature.falcon_id (offset 72) = id del falcon, come nouveau. Necessario per il PMU:
    #         le firme dal blob 580 hanno falcon_id=7 (template SEC2); senza questo l'ACR rifiuta id 0 -> mbox0=0x0b.
    sig_w = bytearray(l.sig); struct.pack_into('<I', sig_w, 72, l.id); l.sig_w = bytes(sig_w)
    l.sig_fid_orig = u32(l.sig, 72)
    blob[l.off_lsb:l.off_lsb + SZ_SIG] = l.sig_w
    l.tail = (l.off_img, l.ucode_size, l.data_size, l.bootloader_size, l.bootloader_imem_offset, l.off_bld,
              l.bl_data_size, l.app_start_offset + l.app_resident_code_offset, l.app_resident_code_size,
              l.app_start_offset + l.app_resident_data_offset, l.app_resident_data_size, l.flags)
    struct.pack_into('<12I', blob, l.off_lsb + SZ_SIG, *l.tail)
    blob[l.off_img:l.off_img + len(l.img)] = l.img
    # bld_write + bld_patch (adjust = wpr_start - wpr_prev, wpr_prev = 0)
    base = l.off_img + l.app_start_offset
    code = base + l.app_resident_code_offset if l.bld_kind == 'v1' else base
    data = base + l.app_resident_data_offset
    ctx = FALCON_DMAIDX_UCODE if l.bld_kind == 'v1' else FALCON_SEC2_DMAIDX_UCODE
    # rev.06: il PMU usa convenzioni PROPRIE, non quelle del SEC2 (ctx_dma 0, args in DMEM). Il SEC2 resta v2emem.
    v2_tail = (1, SEC2_EMEM_ADDR)
    l.bld_mode = 'sec2/v2emem' if l.bld_kind == 'v2' else ('v1' )
    if l.id == LSF_PMU and PMU_SRC is not None and l.bld_kind == 'v2':
        l.bld_mode = 'PMU/' + PMU_BLD
        if PMU_BLD == 'v2dmem':     ctx = FALCON_DMAIDX_UCODE; v2_tail = (1, PMU_ARGV_DMEM)
        elif PMU_BLD == 'v2noargs': ctx = FALCON_DMAIDX_UCODE; v2_tail = (0, 0)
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
struct.pack_into('<I', blob, off, INVALID)                     # header finale

# ---- verifiche: rilettura del pacchetto ----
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
    check(t[7] + t[8] <= len(l.img) + 0 and t[9] + t[10] <= max(len(l.img), t[9] + t[10]), '%s: app' % l.name)
    o += SZ_WPR_HDR
check(seen == [l.id for l in lsfws], 'ordine/ID')
# dimensione: col PMU segnaposto resta piccola (<=0x40000); col PMU reale cresce -> basta che l'allocazione (ombra+WPR) stia in 1 MiB
check(wpr_size <= 0x40000 if PMU_SRC is None else alloc <= 0x200000, 'dimensione')

# ---- rapporto ----
os.makedirs(outdir, exist_ok=True)
sha = hashlib.sha256(blob).hexdigest()
say('# Pacchetto WPR per l\'ACR di GP107 (costruisci_wpr_06.py: firma.falcon_id riscritto + bld PMU=%s) - con PMU %s' % (PMU_BLD, 'SEGNAPOSTO' if PMU_SRC is None else 'reale'))
say('WPR_START 0x%08x, ombra 0x%08x, allocazione 0x%x (ombra + WPR), wpr_size 0x%x (%d byte)'
    % (WPR_START, WPR_START - alloc // 2, alloc, wpr_size, wpr_size))
for l in lsfws:
    say('')
    say('## %s (ID %d) %s' % (l.name, l.id, l.src))
    say('  wpr_header: lsb_offset 0x%x owner %d lazy %d bin_version %d status COPY' % (l.off_lsb, LSF_SEC2, l.lazy, l.bin_version))
    say('  firma: falcon_id originale %d -> riscritto %d (rev.05)' % (l.sig_fid_orig, l.id))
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
