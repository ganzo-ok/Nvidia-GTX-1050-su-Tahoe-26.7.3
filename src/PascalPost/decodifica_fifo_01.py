#!/usr/bin/env python3
"""Decodifica i dati grezzi pubblicati da PascalPost 0.6.0 (Test 11): tabella dei dispositivi PTOP e registri FIFO.
Formato PTOP come nouveau subdev/top/gk104.c (gk104_top_parse), ricostruito: da verificare sul sorgente.
Uso:  python3 decodifica_fifo_01.py"""
import plistlib, struct, subprocess, sys

raw = subprocess.run(["ioreg", "-a", "-r", "-c", "PascalPost"], capture_output=True, check=True).stdout
nodes = plistlib.loads(raw) if raw.strip() else []
p = nodes[0] if nodes else {}
if "PS-ptop" not in p:
    sys.exit("PS-ptop assente: serve PascalPost 0.6.0 avviato con -ppost (versione %r)" % p.get("PS-version"))

# deve coincidere con kFifoRegs in PascalPost_06.cpp
FIFO = [0x000200, 0x000204, 0x002004, 0x002254, 0x002270, 0x002274,
        0x002280, 0x002284, 0x002288, 0x00228c, 0x002290, 0x002294,
        0x002298, 0x00229c, 0x0022a0, 0x0022a4, 0x0022a8, 0x0022ac,
        0x002390, 0x002394, 0x002398, 0x00239c,
        0x002100, 0x002140, 0x002a04, 0x002630, 0x002634] + [0x800000 + 4 * i for i in range(16)]
NAMES = {0x000200: "PMC_ENABLE", 0x000204: "PMC_ENABLE PBDMA", 0x002254: "USERD BAR1", 0x002270: "RUNLIST base",
         0x002274: "RUNLIST submit", 0x002100: "PFIFO_INTR", 0x002140: "PFIFO_INTR_EN", 0x002630: "RUNLIST block",
         0x002634: "PREEMPT"}
ENGINE = {0: "GR", 1: "CE0", 2: "CE1", 3: "CE2", 8: "MSPDEC", 9: "MSPPP", 10: "MSVLD", 11: "MSENC", 12: "VIC",
          13: "SEC2", 14: "NVENC0", 15: "NVENC1", 16: "NVDEC", 19: "CE (LCE)"}

vals = struct.unpack("<%dI" % (len(p["PS-fifo-regs"]) // 4), p["PS-fifo-regs"])
if len(vals) != len(FIFO):
    sys.exit("numero di registri diverso da quello atteso (%d invece di %d)" % (len(vals), len(FIFO)))
print("== Registri FIFO")
for addr, v in zip(FIFO, vals):
    extra = ""
    if addr == 0x000200:
        extra = "  bit accesi: " + " ".join(str(b) for b in range(32) if v >> b & 1)
    if 0x800000 <= addr < 0x800040:
        extra = "  canale %d %s" % ((addr - 0x800000) // 8, "(inst)" if addr % 8 == 0 else "(ctrl)")
    print("  0x%06x %-17s 0x%08x%s" % (addr, NAMES.get(addr, ""), v, extra))

print("\n== PTOP (dispositivi della GPU)")
ptop = struct.unpack("<64I", p["PS-ptop"])
dev = {}
for i, d in enumerate(ptop):
    kind = d & 3
    if kind == 0:
        continue
    if kind == 1:      # DATA
        dev["addr"] = d & 0x00fff000
        dev["inst"] = (d >> 26) & 0xf
        if d & 4:
            dev["fault"] = (d >> 3) & 0x7f
    elif kind == 2:    # ENUM
        if d & 0x20: dev["engine"] = (d >> 26) & 0xf
        if d & 0x10: dev["runlist"] = (d >> 21) & 0xf
        if d & 0x08: dev["intr"] = (d >> 15) & 0x1f
        if d & 0x04: dev["reset"] = (d >> 9) & 0x1f
    elif kind == 3:    # ENGINE_TYPE
        t = (d >> 2) & 0x1fffffff
        dev["type"] = "%s (%d)" % (ENGINE.get(t, "?"), t)
    if not d & 0x80000000:   # ultima voce del dispositivo
        print("  " + ", ".join("%s=%s" % (k, hex(v) if isinstance(v, int) and k == "addr" else v) for k, v in dev.items()))
        dev = {}
print("\nvoci non nulle:", p.get("PS-ptop-nonzero"))
