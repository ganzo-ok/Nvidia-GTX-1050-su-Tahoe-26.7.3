#!/bin/bash
# Prepara il Test 10 sulla chiavetta USB NIVIDIA: backup in TEST_10/, installa SOLO PascalPost 0.5.0
# (config.plist invariato, quindi senza -ppostwr), snapshot EFI_test_07, controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test10_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_05/PascalPost.kext"
NEW_SHA=5ac27ec13cb34883d246811db4001d0ad958fe868962a18d96dfadc5df829733
OLD_SHA=71b83776a82940ce05df9a967ba92e56725807538e726d0f1fcb89bdde759766   # 0.4.0 installata per il Test 9
CFG_SHA=496f6a04c073fc89eb15220b80590d97c6a7040c4fdc3d4fb46480134085b9ca   # config del Test 9

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/TEST_10" ] && stop "TEST_10 esiste già"
[ -d "$PRJ/EFI_test_07" ] && stop "EFI_test_07 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.5.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato del Test 9
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello del Test 9"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.4.0"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)

mkdir "$PRJ/TEST_10"
cp "$OC/config.plist" "$PRJ/TEST_10/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_10/PascalPost_04_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_07"
cp -R "$VOL/EFI" "$PRJ/EFI_test_07/"

echo "backup config:   $(sha "$PRJ/TEST_10/config_before_test_01.plist")"
echo "backup kext 0.4: $(sha "$PRJ/TEST_10/PascalPost_04_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_07/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_07: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
echo "Fatto."
