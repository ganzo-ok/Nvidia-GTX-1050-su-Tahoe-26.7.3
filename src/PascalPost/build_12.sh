#!/bin/bash
# Compila PascalPost 0.12.0 per il Test 18 (come 0.11.0; -ppostscrub esegue lo scrubber VPR firmato NVIDIA su NVDEC).
# Uso:  bash build_12.sh         -> crea ./out_12/PascalPost.kext
set -u
SRC=$(cd "$(dirname "$0")" && pwd)
OUT="$SRC/out_12"
NAME=PascalPost
mkdir -p "$OUT" || exit 1

SDK=$(xcrun --show-sdk-path) || { echo "xcrun non trovato: installa Xcode o 'xcode-select --install'"; exit 1; }
KHDR="$SDK/System/Library/Frameworks/Kernel.framework/Headers"
[ -d "$KHDR" ] || { echo "Header del kernel mancanti in $KHDR (serve l'SDK completo di Xcode)"; exit 1; }

# stessi flag usati da NullMoth per i suoi kext, collaudati su Sequoia/Tahoe
CFLAGS=( -arch x86_64 -fapple-kext -mkernel -nostdinc -I"$KHDR"
  -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT
  -mmacosx-version-min=15.0 -g0
  -std=c++17 -fno-rtti -fno-exceptions -fno-builtin -fno-common
  -Wall -Wno-unused-parameter -Wno-inconsistent-missing-override -O2 )

# firmware incorporato: scrubber VPR (linux-firmware nvidia/gp102/nvdec/scrubber.bin, link di gp107), verificato
FW="$SRC/../../firmware/nvidia/gp102/nvdec/scrubber.bin"
WANT=$(grep ' ./nvidia/gp102/nvdec/scrubber.bin$' "$SRC/../../firmware/SHA256_01.txt" | awk '{print $2}')
GOT=$(shasum -a 256 "$FW" | cut -d' ' -f1)
[ -n "$WANT" ] && [ "$WANT" = "$GOT" ] || { echo "SHA-256 dello scrubber diverso da firmware/SHA256_01.txt"; exit 4; }
python3 -I - "$FW" "$OUT/fw_scrubber_01.h" "$GOT" <<'PY'
import sys
b = open(sys.argv[1], 'rb').read()
with open(sys.argv[2], 'w') as f:
    f.write('// generato da build_12.sh da firmware/nvidia/gp102/nvdec/scrubber.bin (sha256 %s)\n' % sys.argv[3])
    f.write('// firmware NVIDIA, licenza LICENCE.nvidia (linux-firmware): uso personale, non ridistribuire\n')
    f.write('static const uint32_t kFwScrubberLen = %d;\n' % len(b))
    f.write('static const uint8_t kFwScrubber[%d] = {\n' % len(b))
    for i in range(0, len(b), 16):
        f.write('  ' + ', '.join('0x%02x' % x for x in b[i:i+16]) + ',\n')
    f.write('};\n')
PY
echo "  firmware: scrubber $GOT"

echo "=== compilazione"
xcrun clang++ "${CFLAGS[@]}" -I"$OUT" -c "$SRC/${NAME}_12.cpp" -o "$OUT/$NAME.o" || { echo "COMPILAZIONE FALLITA"; exit 2; }

echo "=== link"
K="$OUT/$NAME.kext"
rm -rf "$K"; mkdir -p "$K/Contents/MacOS"
xcrun clang++ -arch x86_64 -mmacosx-version-min=15.0 -fapple-kext -nostdlib \
    -Xlinker -kext -lkmodc++ -lkmod -lcc_kext "$OUT/$NAME.o" -o "$K/Contents/MacOS/$NAME" || { echo "LINK FALLITO"; exit 3; }
cp "$SRC/Info_12.plist" "$K/Contents/Info.plist"

echo "=== verifiche"
echo "  kmod_info:   $(nm "$K/Contents/MacOS/$NAME" | grep -c _kmod_info)   (deve essere >= 1)"
echo "  metaclassi:  $(nm "$K/Contents/MacOS/$NAME" | grep -c gMetaClass)   (deve essere >= 1)"
plutil -lint "$K/Contents/Info.plist"
echo "  simboli kernel richiesti: $(nm -u "$K/Contents/MacOS/$NAME" | wc -l | tr -d ' ')"
echo
echo "Fatto: $K"
