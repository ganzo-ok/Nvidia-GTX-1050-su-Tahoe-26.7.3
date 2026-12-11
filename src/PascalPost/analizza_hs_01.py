#!/usr/bin/env python3
"""Decodifica un firmware HS NVIDIA (formato nouveau: nvfw_bin_hdr + nvfw_hs_header + nvfw_hs_load_header)
e calcola i valori che usa nvkm_falcon_fw_ctor_hs. Uso: python3 analizza_hs_01.py file.bin"""
import struct, sys, hashlib

def u32s(b, off, n):
    return struct.unpack_from('<%dI' % n, b, off)

b = open(sys.argv[1], 'rb').read()
print('file', sys.argv[1], len(b), 'byte, sha256', hashlib.sha256(b).hexdigest())
magic, ver, size, hdr_off, data_off, data_size = u32s(b, 0, 6)
print('bin_hdr: magic 0x%08x ver %d size %d header_offset 0x%x data_offset 0x%x data_size 0x%x'
      % (magic, ver, size, hdr_off, data_off, data_size))
(sig_dbg_off, sig_dbg_size, sig_prod_off, sig_prod_size, patch_loc, patch_sig, lhdr_off, lhdr_size) = u32s(b, hdr_off, 8)
print('hs_header: sig_dbg 0x%x/%d sig_prod 0x%x/%d patch_loc 0x%x patch_sig 0x%x hdr 0x%x/%d'
      % (sig_dbg_off, sig_dbg_size, sig_prod_off, sig_prod_size, patch_loc, patch_sig, lhdr_off, lhdr_size))
if magic == 0x000010de:
    loc = u32s(b, patch_loc, 1)[0]; sig = u32s(b, patch_sig, 1)[0]
elif magic == 0x3b1d14f0:
    loc, sig = patch_loc, patch_sig
else:
    sys.exit('magic sconosciuto')
print('loc (dove scrivere la firma, offset nell\'immagine) 0x%x, sig (indice nella tabella) 0x%x' % (loc, sig))
nsc_off, nsc_size, data_dma_base, data_sz, num_apps = u32s(b, lhdr_off, 5)
apps = u32s(b, lhdr_off + 20, 2 * num_apps)
print('load_header: non_sec_code 0x%x/0x%x data_dma_base 0x%x data_size 0x%x num_apps %d apps %s'
      % (nsc_off, nsc_size, data_dma_base, data_sz, num_apps, [hex(a) for a in apps]))
imem_base_img = apps[0]; imem_base = (apps[0] + 0xff) & ~0xff; imem_size = apps[num_apps]
print('-> IMEM non sicura: img 0x0 -> imem 0x%x, 0x%x byte (tag 0x%x)' % (nsc_off, nsc_size, nsc_off >> 8))
print('-> IMEM sicura:     img 0x%x -> imem 0x%x, 0x%x byte (tag 0x%x, BIT28)' % (imem_base_img, imem_base, imem_size, imem_base >> 8))
print('-> DMEM:            img 0x%x -> dmem 0x0, 0x%x byte' % (data_dma_base, data_sz))
print('-> firma di produzione: sorgente 0x%x (file), %d byte -> immagine 0x%x (DMEM 0x%x)'
      % (sig_prod_off + sig, sig_prod_size, loc, loc - data_dma_base))
print('-> boot_addr (BOOTVEC) 0x%x' % nsc_off)
img = b[data_off:data_off + data_size]
print('immagine: %d byte; allineamenti: nsc %s, sec %s, dmem %s' % (len(img), nsc_size % 256 == 0, imem_size % 256 == 0, data_sz % 4 == 0))
print('firma prod (primi 16 byte):', b[sig_prod_off + sig: sig_prod_off + sig + 16].hex())
print('firma dbg  (primi 16 byte):', b[sig_dbg_off + sig: sig_dbg_off + sig + 16].hex())
