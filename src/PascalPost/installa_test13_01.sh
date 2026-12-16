#!/bin/bash
# Prepara il Test 13 sulla chiavetta USB NIVIDIA: backup in TEST_13/, installa SOLO PascalPost 0.8.0
# (config.plist invariato), snapshot EFI_test_14, controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test13_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_08/PascalPost.kext"
NEW_SHA=abbff866160c656dee0134ee0d9ac4ebeaca41249ec922694c2fb51914657ea1
OLD_SHA=89c548f26a4129f73ca2bff43a9db8749c75da4a1753951ddb059424aba85181   # 0.7.0 installata (Test 12)
CFG_SHA=3d39d76d5c53bdae036f00fdf725a5fecc5a566f8765bef1e9a6f3db4372fd03   # config dei test GPU con mappa USB 2.0 (EFI_test_08)

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/TEST_13" ] && stop "TEST_13 esiste già"
[ -d "$PRJ/EFI_test_14" ] && stop "EFI_test_14 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.8.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato del Test 9
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello atteso (EFI_test_08)"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.7.0"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)

mkdir "$PRJ/TEST_13"
cp "$OC/config.plist" "$PRJ/TEST_13/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_13/PascalPost_07_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_14"
cp -R "$VOL/EFI" "$PRJ/EFI_test_14/"

echo "backup config:   $(sha "$PRJ/TEST_13/config_before_test_01.plist")"
echo "backup kext 0.7: $(sha "$PRJ/TEST_13/PascalPost_07_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_14/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_14: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
echo "Fatto."
