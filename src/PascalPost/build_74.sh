#!/bin/bash
# Compila PascalPost 0.74.0: CONTROLLO B-lazy con GR lazy=1 (sera-149-reply). Nuovo acr-cfg bit modificatore 0x20000
# (richiede 0x10000): mette lazy_bootstrap=1 SUI SOLI header FECS/GPCCS della WPR 3-LSF -> l'HS ACR NON tenta di
# eager-bootstrappare i GR. Scopo: verificare che l'errore ACR 11 (mbox0=0x0b) di 0.73.0/B-lazy lazy=0 SPARISCA e che
# SEC2 torni a LS (sec-mode 1). Run = acr-cfg 0x301f8. 0x10000 da solo resta lazy=0 (invariato). Cap invariati (0x3ffff).
# Uso: bash build_74.sh -> crea ./out_74/PascalPost.kext
set -u
SRC=$(cd "$(dirname "$0")" && pwd)
OUT="$SRC/out_74"
NAME=PascalPost
[ ! -e "$OUT" ] || { echo "Output già esistente: $OUT (non sovrascrivo né cancello)"; exit 1; }
mkdir "$OUT" || exit 1

SDK=$(xcrun --show-sdk-path) || { echo "xcrun non trovato: installa Xcode o 'xcode-select --install'"; exit 1; }
KHDR="$SDK/System/Library/Frameworks/Kernel.framework/Headers"
[ -d "$KHDR" ] || { echo "Header del kernel mancanti in $KHDR (serve l'SDK completo di Xcode)"; exit 1; }

# stessi flag usati da NullMoth per i suoi kext, collaudati su Sequoia/Tahoe
CFLAGS=( -arch x86_64 -fapple-kext -mkernel -nostdinc -I"$KHDR"
  -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT
  -mmacosx-version-min=15.0 -g0
  -std=c++17 -fno-rtti -fno-exceptions -fno-builtin -fno-common
  -Wall -Wno-unused-parameter -Wno-inconsistent-missing-override -O2 )

# firmware esterno: scrubber VPR (ottieni nvidia/gp102/nvdec/scrubber.bin da linux-firmware; non incluso nel repo)
FW="${FW_PATH:-$SRC/../../firmware/nvidia/gp102/nvdec/scrubber.bin}"
FW_SHA_LIST="${FW_SHA_LIST:-$SRC/../../firmware/SHA256_01.txt}"
[ -f "$FW" ] || { echo "ERRORE: scrubber.bin non trovato in $FW — ottienilo da linux-firmware e imposta FW_PATH"; exit 4; }
[ -f "$FW_SHA_LIST" ] || { echo "ERRORE: SHA256_01.txt non trovato in $FW_SHA_LIST — imposta FW_SHA_LIST"; exit 4; }
WANT=$(grep ' ./nvidia/gp102/nvdec/scrubber.bin$' "$FW_SHA_LIST" | awk '{print $2}')
GOT=$(shasum -a 256 "$FW" | cut -d' ' -f1)
[ -n "$WANT" ] && [ "$WANT" = "$GOT" ] || { echo "SHA-256 dello scrubber diverso da $FW_SHA_LIST"; exit 4; }
python3 -I - "$FW" "$OUT/fw_scrubber_01.h" "$GOT" <<'PY'
import sys
b = open(sys.argv[1], 'rb').read()
with open(sys.argv[2], 'w') as f:
    f.write('// generato da build_69.sh da firmware/nvidia/gp102/nvdec/scrubber.bin (sha256 %s)\n' % sys.argv[3])
    f.write('// firmware NVIDIA, licenza LICENCE.nvidia (linux-firmware): uso personale, non ridistribuire\n')
    f.write('static const uint32_t kFwScrubberLen = %d;\n' % len(b))
    f.write('static const uint8_t kFwScrubber[%d] = {\n' % len(b))
    for i in range(0, len(b), 16):
        f.write('  ' + ', '.join('0x%02x' % x for x in b[i:i+16]) + ',\n')
    f.write('};\n')
PY
echo "  firmware: scrubber $GOT"

# tabella dei firmware conosciuti (nome, dimensione, SHA-256) da firmware/SHA256_01.txt, per pascalctl fw
python3 -I - "$FW_SHA_LIST" "$OUT/fw_table_01.h" <<'PY'
import sys
rows = []
for line in open(sys.argv[1]):
    p = line.split()
    if len(p) == 3 and p[2].endswith('.bin'):
        rows.append((p[2][2:], int(p[0]), p[1]))
assert 0 < len(rows) <= 32, len(rows)
with open(sys.argv[2], 'w') as f:
    f.write('// generato da build_69.sh da firmware/SHA256_01.txt\n')
    f.write('struct FwEntry { const char *name; uint32_t size; uint8_t sha[32]; };\n')
    f.write('static const uint32_t kFwCount = %d;\n' % len(rows))
    f.write('static const FwEntry kFwTable[%d] = {\n' % len(rows))
    for n, sz, h in rows:
        f.write('  { "%s", %d, { %s } },\n' % (n, sz, ', '.join('0x' + h[i:i+2] for i in range(0, 64, 2))))
    f.write('};\n')
PY
echo "  tabella firmware: $(grep -c '^  {' "$OUT/fw_table_01.h") voci"

echo "=== compilazione"
xcrun clang++ "${CFLAGS[@]}" -I"$OUT" -I"$SRC" -c "$SRC/${NAME}_74.cpp" -o "$OUT/$NAME.o" || { echo "COMPILAZIONE FALLITA"; exit 2; }

echo "=== link"
K="$OUT/$NAME.kext"
[ ! -e "$K" ] || { echo "Bundle già esistente: $K (non sovrascrivo né cancello)"; exit 1; }
mkdir -p "$K/Contents/MacOS"
xcrun clang++ -arch x86_64 -mmacosx-version-min=15.0 -fapple-kext -nostdlib \
    -Xlinker -kext -lkmodc++ -lkmod -lcc_kext "$OUT/$NAME.o" -o "$K/Contents/MacOS/$NAME" || { echo "LINK FALLITO"; exit 3; }
cp "$SRC/Info_74.plist" "$K/Contents/Info.plist"

echo "=== verifiche"
echo "  kmod_info:   $(nm "$K/Contents/MacOS/$NAME" | grep -c _kmod_info)   (deve essere >= 1)"
echo "  metaclassi:  $(nm "$K/Contents/MacOS/$NAME" | grep -c gMetaClass)   (deve essere >= 1)"
plutil -lint "$K/Contents/Info.plist"
echo "  simboli kernel richiesti: $(nm -u "$K/Contents/MacOS/$NAME" | wc -l | tr -d ' ')"
echo
echo "Fatto: $K"
