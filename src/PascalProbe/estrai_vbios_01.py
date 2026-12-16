#!/usr/bin/env python3
"""Salva la VBIOS pubblicata da PascalProbe 0.3.0 (proprietà PP-vbios) e ne stampa la struttura.
Uso:  python3 estrai_vbios_01.py [file_di_uscita]      (default: ../../VBIOS/vbios_gp107_01.rom)"""
import hashlib, os, plistlib, struct, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "VBIOS", "vbios_gp107_01.rom")

raw = subprocess.run(["ioreg", "-a", "-r", "-c", "PascalProbe"], capture_output=True, check=True).stdout
nodes = plistlib.loads(raw) if raw.strip() else []
props = nodes[0] if nodes else {}
rom = props.get("PP-vbios")
if not rom:
    sys.exit(f"PP-vbios assente (PP-vbios-result = {props.get('PP-vbios-result')!r}, versione {props.get('PP-version')!r})")

os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
with open(out, "wb") as f:
    f.write(rom)
print(f"salvata: {os.path.abspath(out)}  ({len(rom)} byte, sha256 {hashlib.sha256(rom).hexdigest()[:16]}...)")

# immagini PCI in catena (55AA + PCIR), come le elenca nouveau in nvbios_image
off = 0
while off + 0x1C <= len(rom) and rom[off:off + 2] == b"\x55\xaa":
    pcir = off + struct.unpack_from("<H", rom, off + 0x18)[0]
    if rom[pcir:pcir + 4] != b"PCIR":
        print(f"  immagine a 0x{off:05x}: PCIR assente"); break
    ven, dev = struct.unpack_from("<HH", rom, pcir + 4)
    size = struct.unpack_from("<H", rom, pcir + 0x10)[0] * 512
    ctype, last = rom[pcir + 0x14], rom[pcir + 0x15] & 0x80
    kind = {0x00: "x86 (legacy)", 0x03: "EFI", 0x70: "NVIDIA (dati)", 0xE0: "NVIDIA (ext)"}.get(ctype, f"tipo 0x{ctype:02x}")
    print(f"  immagine a 0x{off:05x}: {ven:04x}:{dev:04x}  {size // 1024} KB  {kind}{'  [ultima]' if last else ''}")
    if not size or last:
        break
    off += size

bit = rom.find(b"\xff\xb8BIT")
print(f"  tabella BIT: {'0x%05x' % bit if bit >= 0 else 'non trovata'}")
