#!/usr/bin/env python3
"""VAL-FECS (sera-15, lato Mac): costruisce un pacchetto WPR a 3 falcon (FECS, GPCCS, SEC2) SENZA PMU, identico
nella costruzione a costruisci_wpr_07.py (stesse funzioni FECS/GPCCS/SEC2), e una SECONDA copia con 1 byte del
CODE di FECS invertito (XOR 0xFF). Serve al test pivotale richiesto dal collega Linux:

  - blob PULITO 3-falcon  -> atteso mbox0 = 0 (catena ACR sana, come i test storici).
  - blob FECS-CORROTTO    -> se verify() CMAC-a davvero FECS: mbox0 = 0x0b. Se il byte viene ignorato (mbox0=0):
                             FECS NON e' CMAC-verificato -> la catena va ripensata (handoff a Linux).

NB: il PMU NON e' incluso apposta. Il PMU e' il 1o falcon (id 0) e da' 0x0b: se restasse nel blob, maschererebbe
l'esito di FECS (l'ACR aborta al primo mismatch). Qui FECS e' il primo falcon.

ADDITIVO, non modifica nulla: scrive solo in <outdir_pulito> e <outdir_fecsbad>.

Uso:
  python3 -I costruisci_wpr_valfecs_01.py <fwdir> <sha_file> <outdir_pulito> <WPR_START> [<outdir_fecsbad>]
    fwdir tipico     = firmware/nvidia
    sha_file tipico  = firmware/SHA256_01.txt
    WPR_START tipico = 0xffe40000 (blob piccolo < 0x40000: il kext 0.34.0 ricava aHalf=0x40000 dal blob)
Le funzioni FECS/GPCCS/SEC2 sono COPIA VERBATIM di costruisci_wpr_07.py (nessuna divergenza di layout).
"""
import hashlib, os, struct, sys

fwdir, shafile, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
WPR_START = int(sys.argv[4], 0)
outdir_bad = sys.argv[5] if len(sys.argv) > 5 else None

LSF_PMU, LSF_FECS, LSF_GPCCS, LSF_SEC2 = 0, 2, 3, 7
LSF_FORCE_PRIV_LOAD = 0x8
FALCON_DMAIDX_UCODE, FALCON_SEC2_DMAIDX_UCODE = 0, 6
SEC2_EMEM_ADDR = 0x01000000
WPR_HEADER_V1_STATUS_COPY = 1
INVALID = 0xffffffff
SZ_WPR_HDR, SZ_SIG, SZ_TAIL = 24, 192, 48
SZ_LSB = SZ_SIG + SZ_TAIL
SZ_BLD_V1, SZ_BLD_V2 = 76, 84
kAcrHalf = 0x40000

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

report = []
def say(s=''): report.append(s); print(s)

class Lsfw:
    pass

def lsfw_bl_inst_data_sig(fid, name, path, flags):
    """nvkm_acr_lsfw_load_bl_inst_data_sig + gm200_gr_*_acr (FECS, GPCCS) - VERBATIM da costruisci_wpr_07.py"""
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
    """nvkm_acr_lsfw_load_sig_image_desc_v1 (SEC2) - VERBATIM da costruisci_wpr_07.py"""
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

# ordine per ID crescente: FECS 2, GPCCS 3, SEC2 7 (NESSUN PMU)
lsfws = [lsfw_bl_inst_data_sig(LSF_FECS, 'FECS', 'gp107/gr/fecs_', 0),
         lsfw_bl_inst_data_sig(LSF_GPCCS, 'GPCCS', 'gp107/gr/gpccs_', LSF_FORCE_PRIV_LOAD),
         lsfw_sig_image_desc_v1(LSF_SEC2, 'SEC2', 'gp102/sec2/')]
rtos_id = LSF_SEC2

# gp102_acr_wpr_layout (VERBATIM)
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

# ---- verifiche (VERBATIM) ----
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

# ---- corruzione FECS CODE: 1 byte dentro la regione firmata CODE di FECS ----
fecs = next(x for x in lsfws if x.id == LSF_FECS)
# regione CODE firmata (dal reverse Linux) = [off_img, off_img+ucode_size) e INCLUDE il bootloader.
code_region_start = fecs.off_img
code_region_end = fecs.off_img + fecs.ucode_size
# scelgo un byte BEN DENTRO il resident code (dopo il bootloader) per non toccare l'header/bootloader:
resident_code_abs = fecs.off_img + fecs.app_start_offset + fecs.app_resident_code_offset
flip_off = resident_code_abs + 0x40
assert code_region_start <= flip_off < code_region_end, 'byte da corrompere fuori dalla regione CODE firmata di FECS'
orig_byte = blob[flip_off]

# ---- rapporto + scrittura blob pulito ----
os.makedirs(outdir, exist_ok=True)
sha = hashlib.sha256(blob).hexdigest()
say('# Pacchetto WPR VAL-FECS (costruisci_wpr_valfecs_01.py) - 3 falcon SENZA PMU')
say('WPR_START 0x%08x, ombra 0x%08x, allocazione 0x%x (ombra + WPR), wpr_size 0x%x (%d byte)'
    % (WPR_START, WPR_START - alloc // 2, alloc, wpr_size, wpr_size))
for l in lsfws:
    say('')
    say('## %s (ID %d) %s' % (l.name, l.id, l.src))
    say('  wpr_header: lsb_offset 0x%x owner %d lazy %d bin_version %d status COPY' % (l.off_lsb, LSF_SEC2, l.lazy, l.bin_version))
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
say('sha256 (PULITO) %s' % sha)
say('FECS regione CODE firmata: [0x%x, 0x%x) (include bootloader 0x%x)' % (code_region_start, code_region_end, fecs.bootloader_size))
say('byte da corrompere: offset assoluto 0x%x (resident_code+0x40), valore originale 0x%02x -> 0x%02x (XOR 0xFF)'
    % (flip_off, orig_byte, orig_byte ^ 0xFF))
open(os.path.join(outdir, 'wpr_blob_01.bin'), 'wb').write(blob)

# ---- blob FECS-corrotto ----
if outdir_bad:
    blob_bad = bytearray(blob)
    blob_bad[flip_off] ^= 0xFF
    sha_bad = hashlib.sha256(blob_bad).hexdigest()
    os.makedirs(outdir_bad, exist_ok=True)
    # conferma: differisce dal pulito in ESATTAMENTE 1 byte, e quel byte e' dentro la regione CODE di FECS
    diff = [i for i in range(len(blob)) if blob[i] != blob_bad[i]]
    assert diff == [flip_off], 'il blob corrotto deve differire in esattamente 1 byte (%r)' % diff
    say('sha256 (FECS-CORROTTO) %s' % sha_bad)
    say('conferma: differisce dal pulito in 1 solo byte @ 0x%x (dentro FECS CODE)' % flip_off)
    open(os.path.join(outdir_bad, 'wpr_blob_01.bin'), 'wb').write(blob_bad)
    open(os.path.join(outdir_bad, 'wpr_rapporto_01.txt'), 'w').write('\n'.join(report) + '\n')

open(os.path.join(outdir, 'wpr_rapporto_01.txt'), 'w').write('\n'.join(report) + '\n')
sys.exit(1 if errors else 0)
