#!/usr/bin/env python3
"""Analizza la VBIOS NVIDIA salvata da estrai_vbios_01.py: tabella BIT, versione, tabelle di init, applicazioni
PMU (tra cui il microcodice DEVINIT che serve per il POST). Strutture e offset da nouveau (nvkm/subdev/bios: bit.c,
base.c, init.c, pmu.c), MIT.
Uso:  python3 analizza_vbios_01.py [file.rom]      (default: ../../VBIOS/vbios_gp107_01.rom)"""
import os, struct, sys

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "VBIOS", "vbios_gp107_01.rom")
rom = open(path, "rb").read()
rd8 = lambda o: rom[o]
rd16 = lambda o: struct.unpack_from("<H", rom, o)[0]
rd32 = lambda o: struct.unpack_from("<I", rom, o)[0]

# --- BIT ---
bit = rom.find(b"\xff\xb8BIT")
if bit < 0:
    sys.exit("tabella BIT non trovata")
hdr_size, tok_size, tok_count = rd8(bit + 8), rd8(bit + 9), rd8(bit + 10)
print(f"BIT a 0x{bit:05x}: versione 0x{rd16(bit + 6):04x}, {tok_count} token da {tok_size} byte")
tokens = {}
for i in range(tok_count):
    t = bit + hdr_size + i * tok_size
    tid, ver, size, ptr = rd8(t), rd8(t + 1), rd16(t + 2), rd16(t + 4)
    name = chr(tid) if 32 <= tid < 127 else f"0x{tid:02x}"
    tokens[name] = (ver, size, ptr)
    print(f"  token '{name}' v{ver}  {size:4} byte a 0x{ptr:05x}")

# --- versione (token 'i') ---
if "i" in tokens:
    _, _, p = tokens["i"]
    v = rd32(p)
    print(f"\nVersione VBIOS: {v >> 24 & 0xff:02x}.{v >> 16 & 0xff:02x}.{v >> 8 & 0xff:02x}.{v & 0xff:02x}.{rd8(p + 4):02x}")

# --- tabelle di init (token 'I'): script devinit interpretati da nouveau (init.c) ---
if "I" in tokens:
    _, size, p = tokens["I"]
    names = ["script table", "macro index", "macro", "condition", "io condition", "io flag condition", "init function"]
    print("\nTabelle di init (token 'I'):")
    for k, n in enumerate(names):
        if 2 * k + 2 <= size:
            print(f"  {n:18} 0x{rd16(p + 2 * k):05x}")
    st = rd16(p)
    if st:
        scripts = []
        for k in range(32):
            s = rd16(st + 2 * k)
            if not s or s >= len(rom):
                break
            scripts.append(f"0x{s:05x}")
        print(f"  {len(scripts)} script: {' '.join(scripts)}")

# --- applicazioni PMU / falcon (token 'p' v2): nouveau pmu.c ---
PMU_TYPES = {0x01: "PRE_OS", 0x04: "DEVINIT", 0x05: "?", 0x45: "?", 0x4c: "?"}
if "p" in tokens:
    ver, size, p = tokens["p"]
    print(f"\nToken 'p' v{ver}:")
    if ver == 2 and size >= 4:
        tab = rd32(p)
        if tab and tab + 4 <= len(rom):
            tver, thdr, tlen, tcnt = rd8(tab), rd8(tab + 1), rd8(tab + 2), rd8(tab + 3)
            print(f"  tabella PMU a 0x{tab:05x}: v0x{tver:02x}, {tcnt} voci da {tlen} byte")
            for k in range(tcnt):
                e = tab + thdr + k * tlen
                typ, data = rd8(e), rd32(e + 2)
                line = f"    tipo 0x{typ:02x} {PMU_TYPES.get(typ, ''):8} dati a 0x{data:05x}"
                if typ == 0x04 and data + 0x18 <= len(rom):
                    # nvbios_pmuRm: indirizzi di boot e dimensioni di codice e dati dell'app DEVINIT
                    boot, code_off, code_sz, data_off, data_sz = (rd32(data + 0x00), rd32(data + 0x08),
                                                                   rd32(data + 0x0c), rd32(data + 0x10), rd32(data + 0x14))
                    line += (f"  boot 0x{boot:x}  codice 0x{code_off:05x}+{code_sz}  dati 0x{data_off:05x}+{data_sz}")
                print(line)
        else:
            print(f"  puntatore tabella PMU fuori dall'immagine: 0x{tab:x}")

# --- dati di memoria (token 'M'): tabelle ram restrict / timing ---
if "M" in tokens:
    ver, size, p = tokens["M"]
    print(f"\nToken 'M' v{ver}, {size} byte a 0x{p:05x} (tabelle di memoria: ramcfg, timing)")
