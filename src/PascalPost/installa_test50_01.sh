#!/bin/bash
# Prepara il Test 50 sulla chiavetta USB NIVIDIA: backup in TEST_50/, sostituisce SOLO config.plist con TEST_50/config_2gb_01.plist
# (una chiave in piu': framebuffer-unifiedmem = 2 GB per la HD 630; kext 0.29.0 invariato), snapshot EFI_test_41, controllo di OC_EFI.
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd); VOL=/Volumes/NIVIDIA; OC="$VOL/EFI/OC"
NEW="$PRJ/TEST_50/config_2gb_01.plist"; NEW_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
OLD_SHA=3d39d76d5c53bdae036f00fdf725a5fecc5a566f8765bef1e9a6f3db4372fd03     # config attuale (EFI_test_08 ... EFI_test_40)
KEXT_SHA=13f61e00c5571de83391fd49d12e45da7ac656237ab57118710d70b5de274dec    # PascalPost 0.29.0
OCEFI_SHA=e669344e7e1ca3d732334f7af9f9e583d2757c9a7c65b4f1a01a2b4c298cf126
sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
stop() { echo "STOP: $*"; exit 1; }
[ -d "$VOL" ] || diskutil mount NIVIDIA >/dev/null 2>&1 || true
[ -d "$VOL" ] || stop "chiavetta NIVIDIA non collegata o non montata"
[ -f "$OC/ACPI/SSDT-DGPU-ON_01.aml" ] || stop "$VOL non sembra la chiavetta di test"
[ -d "$PRJ/EFI_test_41" ] && stop "EFI_test_41 esiste già"
[ -e "$PRJ/TEST_50/config_before_test_01.plist" ] && stop "backup già presente"
[ "$(sha "$NEW")" = "$NEW_SHA" ] || stop "config nuovo diverso da quello atteso"
plutil -lint "$NEW" >/dev/null || stop "config nuovo non valido"
[ "$(sha "$OC/config.plist")" = "$OLD_SHA" ] || stop "config.plist della chiavetta diverso da quello atteso"
[ "$(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")" = "$KEXT_SHA" ] || stop "PascalPost diverso dalla 0.29.0"
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist); [ "$OCEFI_BEFORE" = "$OCEFI_SHA" ] || stop "OC_EFI diversa da quella attesa"
cp "$OC/config.plist" "$PRJ/TEST_50/config_before_test_01.plist"
cp "$NEW" "$OC/config.plist"; sync
mkdir "$PRJ/EFI_test_41"; cp -R "$VOL/EFI" "$PRJ/EFI_test_41/"
echo "backup config:   $(sha "$PRJ/TEST_50/config_before_test_01.plist")"
echo "config nuovo:    $(sha "$OC/config.plist")"; plutil -lint "$OC/config.plist"
echo "kext:            $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist")"
DIFF=$(diff -rq "$VOL/EFI" "$PRJ/EFI_test_41/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_41: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist); [ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto."
