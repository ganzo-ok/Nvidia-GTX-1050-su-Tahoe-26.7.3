#!/bin/bash
# Prepara il Test 29 (canale GR, primo comando compute) sulla chiavetta USB NIVIDIA: backup in TEST_29/, installa SOLO PascalPost 0.21.0
# (config.plist invariato, solo -ppost), snapshot EFI_test_32, controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test29_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_21/PascalPost.kext"
NEW_SHA=ecb4c8e2ba5b2338ff86c195113ff1a78a53d9492777838b0d491904610b0d50
OLD_SHA=544aa9c79d4a39a48cf3cb5ef247d01c5918fa872b9e34df7659d05664101109   # 0.20.0 installata (Test 28)
OCEFI_SHA=e669344e7e1ca3d732334f7af9f9e583d2757c9a7c65b4f1a01a2b4c298cf126  # EFI interna dopo la mappa USB
CFG_SHA=3d39d76d5c53bdae036f00fdf725a5fecc5a566f8765bef1e9a6f3db4372fd03   # config dei test GPU con mappa USB 2.0 (EFI_test_08)

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/TEST_29" ] && stop "TEST_29 esiste già"
[ -d "$PRJ/EFI_test_32" ] && stop "EFI_test_32 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.21.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato EFI_test_31
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello atteso (EFI_test_08)"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.20.0"
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_SHA" ] || stop "OC_EFI diversa da quella attesa"

mkdir "$PRJ/TEST_29"
cp "$OC/config.plist" "$PRJ/TEST_29/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_29/PascalPost_20_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_32"
cp -R "$VOL/EFI" "$PRJ/EFI_test_32/"

echo "backup config:   $(sha "$PRJ/TEST_29/config_before_test_01.plist")"
echo "backup kext 0.20: $(sha "$PRJ/TEST_29/PascalPost_20_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_32/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_32: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto."
