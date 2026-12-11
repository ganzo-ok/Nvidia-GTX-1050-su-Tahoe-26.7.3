#!/bin/bash
# Prepara il Test 51 (lettura in sola lettura dei registri di frequenza, ANALISI_36 strada D) sulla chiavetta USB NIVIDIA:
# backup in TEST_51/, installa SOLO PascalPost 0.30.0 (config.plist invariato = 2 GB HD 630, solo -ppost), snapshot EFI_test_42,
# controllo di OC_EFI.
# Uso:  bash src/PascalPost/installa_test51_01.sh      (dalla cartella del progetto)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
VOL=/Volumes/NIVIDIA
OC="$VOL/EFI/OC"
NEW="$PRJ/src/PascalPost/out_30/PascalPost.kext"
NEW_SHA=8db05cc742846e316d0f4aa455b136eaced743cc13da1a56f17792c9f5f65c50
OLD_SHA=13f61e00c5571de83391fd49d12e45da7ac656237ab57118710d70b5de274dec   # 0.29.0 installata (Test 42, 50)
OCEFI_SHA=e669344e7e1ca3d732334f7af9f9e583d2757c9a7c65b4f1a01a2b4c298cf126  # EFI interna dopo la mappa USB
CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c   # config con HD 630 a 2 GB (Test 50, EFI_test_41)

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }

# la chiavetta si riconosce per nome, mai per numero di disco
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -e "$PRJ/TEST_51/PascalPost_29_backup.kext" ] && stop "backup gia presente in TEST_51"
[ -d "$PRJ/EFI_test_42" ] && stop "EFI_test_42 esiste già"
[ "$(sha "$NEW/Contents/MacOS/PascalPost")" = "$NEW_SHA" ] || stop "il kext 0.30.0 compilato non è quello atteso"

# la chiavetta deve essere nello stato EFI_test_41
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diverso da quello atteso (EFI_test_41)"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$OLD_SHA" ] || stop "PascalPost installato diverso dalla 0.29.0"
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_SHA" ] || stop "OC_EFI diversa da quella attesa"

mkdir -p "$PRJ/TEST_51"
[ -e "$PRJ/TEST_51/config_before_test_01.plist" ] && stop "config_before gia presente"; cp "$OC/config.plist" "$PRJ/TEST_51/config_before_test_01.plist"
cp -R "$OC/Kexts/PascalPost.kext" "$PRJ/TEST_51/PascalPost_29_backup.kext"
rm -rf "$OC/Kexts/PascalPost.kext"
cp -R "$NEW" "$OC/Kexts/"
sync
mkdir "$PRJ/EFI_test_42"
cp -R "$VOL/EFI" "$PRJ/EFI_test_42/"

echo "backup config:   $(sha "$PRJ/TEST_51/config_before_test_01.plist")"
echo "backup kext 0.29: $(sha "$PRJ/TEST_51/PascalPost_29_backup.kext/Contents/MacOS/PascalPost")"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost") ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config USB:      $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_42/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_42: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto."
