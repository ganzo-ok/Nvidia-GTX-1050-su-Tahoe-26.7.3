#!/usr/bin/env python3
"""Genera gr_compute_01.h: programma Maxwell/Pascal (4 istruzioni) e QMD V02_01 per ANALISI_29.
Codifica: emit_gm107.cpp (Mesa 24.0.0); verificata contro gm107.asm.h (mov32i, nop, sched) e contro clc1c0qmd.h.
Uso: python3 -I genera_compute_01.py <AUDIT_SRC_03> <uscita.h>"""
import re, struct, sys
src, out = sys.argv[1], sys.argv[2]
asm = open(src + '/gm107.asm.h').read()
def f(v, b, n): assert 0 <= v < 1 << n; return v << b
PT = f(7, 16, 3)
def mov32i(d, imm): return 0x0100000000000000 | f(imm, 20, 32) | f(0xf, 12, 4) | PT | d
def st32e(areg, dreg): return 0xa000000000000000 | f(7, 58, 3) | f(4, 53, 3) | f(1, 52, 1) | PT | f(areg, 8, 8) | dreg
EXIT = 0xe300000000000000 | PT | 0xf
NOP = 0x50b0000000070f00
def sched(*s): return sum(x << 21 * i for i, x in enumerate(s))
S = 0x7ef                                                         # st 0xf, nessuna barriera
assert '0x010ffffffff7f003' in asm and mov32i(3, 0xffffffff) == 0x010ffffffff7f003
assert '0x010bf8000007f000' in asm and mov32i(0, 0xbf800000) == 0x010bf8000007f000
assert '0x50b0000000070f00' in asm
assert '0x001fbc00fde007ed' in asm and sched(0x7ed, S, S) == 0x001fbc00fde007ed
RESULT_VA, VALUE = 0x503000, 0x47504F4B                           # "KOPG"
prog = [sched(S, S, S), mov32i(0, RESULT_VA), mov32i(1, 0), mov32i(2, VALUE),
        sched(S, S, S), st32e(0, 2), EXIT, NOP]
# QMD V02_01 (256 byte) dai nomi dei campi nell'intestazione NVIDIA
defs = {m[0]: (int(m[2]), int(m[1])) for m in re.findall(r'#define NVC1C0_QMDV02_01_(\w+)\s+MW\((\d+):(\d+)\)', open(src + '/clc1c0qmd.h').read())}
q = 0
def setf(n, v):
    global q
    lo, hi = defs[n]; assert v < 1 << (hi - lo + 1); q |= v << lo
for n, v in dict(QMD_MAJOR_VERSION=2, QMD_VERSION=1, SM_GLOBAL_CACHING_ENABLE=1, RELEASE_MEMBAR_TYPE=1, CWD_MEMBAR_TYPE=1,
                 API_VISIBLE_CALL_LIMIT=1, PROGRAM_OFFSET=0, CTA_RASTER_WIDTH=1, CTA_RASTER_HEIGHT=1, CTA_RASTER_DEPTH=1,
                 CTA_THREAD_DIMENSION0=1, CTA_THREAD_DIMENSION1=1, CTA_THREAD_DIMENSION2=1, REGISTER_COUNT=8,
                 SHADER_LOCAL_MEMORY_CRS_SIZE=0x800).items(): setf(n, v)
w = struct.unpack('<64I', q.to_bytes(256, 'little'))
with open(out, 'w') as o:
    o.write('// generato da genera_compute_01.py\nstatic constexpr uint32_t kCpResultVa = 0x%x, kCpValue = 0x%08x;\n' % (RESULT_VA, VALUE))
    o.write('static const uint64_t kCpProg[%d] = {\n' % len(prog) + ''.join('    0x%016xULL,\n' % x for x in prog) + '};\n')
    o.write('static const uint32_t kCpQmd[64] = {\n' + ''.join('    ' + ', '.join('0x%08x' % x for x in w[i:i + 8]) + ',\n' for i in range(0, 64, 8)) + '};\n')
for x in prog: print('%016x' % x)
print([(i, hex(x)) for i, x in enumerate(w) if x])
