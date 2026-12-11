#!/bin/bash
# Prepara il Test 11 sulla chiavetta USB NIVIDIA: backup in TEST_11/, installa SOLO PascalPost 0.6.0
# (config.plist invariato), snapshot EFI_test_11, controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test11_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_06/PascalPost.kext"
NEW_SHA=e4e3b39fb953ff5c8ae9801434fe8f7c424e2328f40dcbebb3f636865358e771
OLD_SHA=5ac27ec13cb34883d246811db4001d0ad958fe868962a18d96dfadc5df829733   # 0.5.0 installata (Test 10)
CFG_SHA=3d39d76d5c53bdae036f00fdf725a5fecc5a566f8765bef1e9a6f3db4372fd03   # config dei test GPU con mappa USB 2.0 (EFI_test_08)

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/TEST_11" ] && stop "TEST_11 esiste già"
[ -d "$PRJ/EFI_test_11" ] && stop "EFI_test_11 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.6.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato del Test 9
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello atteso (EFI_test_08)"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.5.0"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)

mkdir "$PRJ/TEST_11"
cp "$OC/config.plist" "$PRJ/TEST_11/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_11/PascalPost_05_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_11"
cp -R "$VOL/EFI" "$PRJ/EFI_test_11/"

echo "backup config:   $(sha "$PRJ/TEST_11/config_before_test_01.plist")"
echo "backup kext 0.5: $(sha "$PRJ/TEST_11/PascalPost_05_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_11/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_11: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
echo "Fatto."
