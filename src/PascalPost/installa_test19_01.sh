#!/bin/bash
# Prepara il Test 19 (collaudo di pascalctl, fase 1) sulla chiavetta USB NIVIDIA: backup in TEST_19/, installa SOLO PascalPost 0.13.0
# (config.plist invariato, solo -ppost), snapshot EFI_test_24, controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test19_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_13/PascalPost.kext"
NEW_SHA=4f5968c3d716ef9105e35594ac25873aebaede90d24178c447803055c86f727f
OLD_SHA=11484960b92ea2e83b123b218aef6a93ac631410c5eaaf99ed1343f7de61fac1   # 0.12.0 installata (Test 18)
OCEFI_SHA=e669344e7e1ca3d732334f7af9f9e583d2757c9a7c65b4f1a01a2b4c298cf126  # EFI interna dopo la mappa USB
CFG_SHA=3d39d76d5c53bdae036f00fdf725a5fecc5a566f8765bef1e9a6f3db4372fd03   # config dei test GPU con mappa USB 2.0 (EFI_test_08)

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/TEST_19" ] && stop "TEST_19 esiste già"
[ -d "$PRJ/EFI_test_24" ] && stop "EFI_test_24 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.13.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato EFI_test_23
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello atteso (EFI_test_08)"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.12.0"
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_SHA" ] || stop "OC_EFI diversa da quella attesa"

mkdir "$PRJ/TEST_19"
cp "$OC/config.plist" "$PRJ/TEST_19/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_19/PascalPost_12_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_24"
cp -R "$VOL/EFI" "$PRJ/EFI_test_24/"

echo "backup config:   $(sha "$PRJ/TEST_19/config_before_test_01.plist")"
echo "backup kext 0.12: $(sha "$PRJ/TEST_19/PascalPost_12_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_24/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_24: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto."
