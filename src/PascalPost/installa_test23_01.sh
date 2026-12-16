#!/bin/bash
# Prepara il Test 23 (ACR configurabile: descrittore, init FB, TRACEPC) sulla chiavetta USB NIVIDIA: backup in TEST_23/, installa SOLO PascalPost 0.17.0
# (config.plist invariato, solo -ppost), snapshot EFI_test_28, controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test23_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_17/PascalPost.kext"
NEW_SHA=c4601d615b8f45b8c44cea8e2339f3da6947b9f921316ec240cd6ebb73a5d38c
OLD_SHA=9ef02f691ea4d93b14469fa390a9c8297113494ee633887a0dbb98bb867ea8aa   # 0.16.0 installata (Test 22)
OCEFI_SHA=e669344e7e1ca3d732334f7af9f9e583d2757c9a7c65b4f1a01a2b4c298cf126  # EFI interna dopo la mappa USB
CFG_SHA=3d39d76d5c53bdae036f00fdf725a5fecc5a566f8765bef1e9a6f3db4372fd03   # config dei test GPU con mappa USB 2.0 (EFI_test_08)

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/TEST_23" ] && stop "TEST_23 esiste già"
[ -d "$PRJ/EFI_test_28" ] && stop "EFI_test_28 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.17.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato EFI_test_27
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello atteso (EFI_test_08)"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.16.0"
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_SHA" ] || stop "OC_EFI diversa da quella attesa"

mkdir "$PRJ/TEST_23"
cp "$OC/config.plist" "$PRJ/TEST_23/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_23/PascalPost_16_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_28"
cp -R "$VOL/EFI" "$PRJ/EFI_test_28/"

echo "backup config:   $(sha "$PRJ/TEST_23/config_before_test_01.plist")"
echo "backup kext 0.16: $(sha "$PRJ/TEST_23/PascalPost_16_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_28/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_28: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto."
