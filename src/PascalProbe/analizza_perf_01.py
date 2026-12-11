#!/usr/bin/env python3
"""Decodifica la tabella prestazioni (BIT 'P') della VBIOS GP107 e stampa le frequenze dichiarate per ogni P-state.
Formato v0x50 (Pascal) NON documentato pubblicamente: struttura ricavata per confronto (entry 57 byte = 3 base + 6 sub da 9,
5 slot; id del P-state a entry+0). Il campo memoria è certo (scala monotona 405/810/2505/3504); il clock del motore è una
lettura best-effort. Sola lettura di un file.
Uso:  python3 analizza_perf_01.py [file.rom]   (default ../../VBIOS/vbios_gp107_01.rom)"""
import os, struct, sys
here=os.path.dirname(os.path.abspath(__file__))
path=sys.argv[1] if len(sys.argv)>1 else os.path.join(here,"..","..","VBIOS","vbios_gp107_01.rom")
rom=open(path,"rb").read()
r8=lambda o:rom[o]; r16=lambda o:struct.unpack_from("<H",rom,o)[0]; r32=lambda o:struct.unpack_from("<I",rom,o)[0]

bit=rom.find(b"\xff\xb8BIT"); hdr,tsz,tc=r8(bit+8),r8(bit+9),r8(bit+10)
tok={}
for i in range(tc):
    t=bit+hdr+i*tsz; tok[chr(r8(t))]=(r8(t+1),r16(t+2),r16(t+4))
ver,size,ptr=tok['P']
perf=r32(ptr)
pver,hl,_,_=r8(perf),r8(perf+1),r8(perf+2),r8(perf+3)
print(f"Tabella perf (BIT 'P' v{ver}) a 0x{perf:05x}: formato 0x{pver:02x}, header {hl} byte")
ENTRY=57; BASE=3; NSUB=6; SSZ=9; NSLOT=5
# offset trovati per confronto (crescita monotona coi P-state):
OFF_MEM_EFF=15   # sub1+3: clock memoria "effettivo" (come lo riportano GPU-Z/nouveau)
OFF_MEM_REAL=19  # sub1+7: clock memoria reale (= effettivo / 4, GDDR5)
OFF_CORE_MAX=9   # sub0+6: tetto del clock del motore (max dello stato)
print(f"\n{'P-state':8} {'motore (tetto)':16} {'memoria eff.':14} {'memoria reale':14}")
act=[]
for k in range(NSLOT):
    e=perf+hl+k*ENTRY; pid=r8(e)
    if pid in (0,0xff): continue
    core=r16(e+OFF_CORE_MAX); mem=r16(e+OFF_MEM_EFF); memr=r16(e+OFF_MEM_REAL)
    act.append((pid,core,mem,memr))
    print(f"0x{pid:02x}     {core:5} MHz        {mem:5} MHz      {memr:5} MHz")
top=act[-1]
print(f"\nTetto dichiarato (P-state 0x{top[0]:02x}): motore ~{top[1]} MHz, memoria {top[2]} MHz (reale {top[3]} MHz).")
print("Nota: il formato v0x50 non è documentato; la memoria è certa, il clock del motore è una stima.")
