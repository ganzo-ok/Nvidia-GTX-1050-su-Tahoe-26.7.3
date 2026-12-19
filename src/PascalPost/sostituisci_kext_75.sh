#!/bin/bash
# Installa il kext diagnostico 0.75.0 SOLO sulla chiavetta NIVIDIA (FIX-CMAC, Linux sera-151): nel tail LSB di FECS il
# campo data_size (tail+0x08) era 0xa00 ma deve essere 0xb00 = app_size(0x6500)+bootloader_size(0x100)-ucode_size(0x5b00).
# L'HS ACR calcola il CMAC della regione DATA su data_size: con 0xa00 validava 0x100B in meno -> ACR_ERROR_LS_SIG_VERIF_FAIL
# (mbox0=0x0b). GPCCS era gia' corretto (0x900). Retest a 0x301f8 (0x1f8 + 0x10000 B-lazy + 0x20000 GR-lazy=1): atteso mbox0=0.
# Conserva il kext 0.74.0 in un backup fuori dalla EFI e crea la snapshot EFI_test_87. Cap invariati (0x3ffff, pascalctl 0.27).
set -euo pipefail

PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_75/PascalPost.kext"
NEWKEXT_SHA=71ba9d01aa820e49e6f30314ae43a3a435a0f16ba8bae7c06283605e7f7cbbbb
OLDKEXT_SHA=cd5fa55e3a6673625753c8bcc1ab875f7fe70efe650cf0d1b30f1ec360062f23
CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
EXPECT_BYTES=16106127360

sha(){ shasum -a 256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }
[ -d "$NEWKEXT" ] || stop "bundle 0.75.0 mancante"
[ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "SHA del bundle inatteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.75.0" ] || stop "bundle non versione 0.75.0"
plutil -lint "$NEWKEXT/Contents/Info.plist" >/dev/null || stop "Info.plist non valido"
[ ! -e "$PRJ/EFI_test_87" ] || stop "EFI_test_87 esiste già"

[ -d /Volumes/NIVIDIA ] || stop "NIVIDIA non è montata"
[ -d /Volumes/TARGET_VOLUME ] || stop "TARGET_VOLUME non è montata"
DEV=$(diskutil info /Volumes/NIVIDIA | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')
[ -n "$DEV" ] || stop "device NIVIDIA non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External' || stop "NIVIDIA non è esterna"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "NIVIDIA non è rimovibile"
echo "$INFO" | grep -q 'Protocol: *USB' || stop "NIVIDIA non è USB"
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] || stop "dimensione USB non leggibile"
LO=$((EXPECT_BYTES*95/100)); HI=$((EXPECT_BYTES*105/100))
[ "$WBYTES" -ge "$LO" ] && [ "$WBYTES" -le "$HI" ] || stop "dimensione disco fuori range"
TARGET_VOLUME_WHOLE=$(diskutil info /Volumes/TARGET_VOLUME | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
[ "$WHOLE" != "$TARGET_VOLUME_WHOLE" ] || stop "NIVIDIA e TARGET_VOLUME sono lo stesso disco"
for v in "Chiavetta funzionante Touchscreen" LINUXLIVE; do
  [ ! -d "/Volumes/$v" ] || stop "è montato anche '$v'; interrompo"
done

EFI=/Volumes/NIVIDIA/EFI
OC="$EFI/OC"
KDIR="$OC/Kexts/PascalPost.kext"
BACKUP=/Volumes/NIVIDIA/PascalPost_0.74.0_backup.kext
STAGE=/Volumes/NIVIDIA/PascalPost_0.75.0_staging.kext
FAILED=/Volumes/NIVIDIA/PascalPost_0.75.0_failed.kext
[ -f "$OC/config.plist" ] || stop "config.plist NIVIDIA mancante"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diversa dalla configurazione di test"
[ -d "$PRJ/EFI_test_86/EFI" ] || stop "snapshot EFI_test_86 mancante"
[ ! -e "$BACKUP" ] && [ ! -e "$STAGE" ] && [ ! -e "$FAILED" ] || stop "percorso backup/staging già esistente"
[ -d "$KDIR" ] || stop "PascalPost.kext mancante sulla chiavetta"
[ "$(sha "$KDIR/Contents/MacOS/PascalPost")" = "$OLDKEXT_SHA" ] || stop "la chiavetta non contiene il kext 0.74.0 atteso"
OLD_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_86/EFI" | grep -v '/\._' || true)
[ -z "$OLD_DIFF" ] || stop "EFI corrente diversa da EFI_test_86; non modifico"

OCEFI_BEFORE=""
if [ -f /Volumes/OC_EFI/EFI/OC/config.plist ]; then
  OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
  echo "OC_EFI interna solo lettura: $OCEFI_BEFORE"
fi

echo "Bersaglio verificato: $DEV ($WHOLE), esterno USB rimovibile, $WBYTES byte."
ditto "$NEWKEXT" "$STAGE"
[ "$(sha "$STAGE/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "SHA staging non valido"
plutil -lint "$STAGE/Contents/Info.plist" >/dev/null || stop "Info.plist staging non valido"
mv "$KDIR" "$BACKUP"
if ! mv "$STAGE" "$KDIR"; then
  mv "$BACKUP" "$KDIR" || stop "bundle originale e staging conservati; ripristino fallito"
  stop "installazione fallita; 0.74.0 ripristinato"
fi
if [ "$(sha "$KDIR/Contents/MacOS/PascalPost")" != "$NEWKEXT_SHA" ]; then
  mv "$KDIR" "$FAILED"
  mv "$BACKUP" "$KDIR" || stop "verifica fallita e ripristino impossibile"
  stop "installazione verificata male; 0.74.0 ripristinato"
fi

mkdir "$PRJ/EFI_test_87"
ditto "$EFI" "$PRJ/EFI_test_87/EFI"
SNAP_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_87/EFI" | grep -v '/\._' || true)
[ -z "$SNAP_DIFF" ] || stop "snapshot EFI_test_87 diversa dalla NIVIDIA"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist è cambiata"
if [ -n "$OCEFI_BEFORE" ]; then
  [ "$(sha /Volumes/OC_EFI/EFI/OC/config.plist)" = "$OCEFI_BEFORE" ] || stop "OC_EFI interna è cambiata"
fi
sync
echo "PascalPost 0.75.0 installato e verificato sulla NIVIDIA."
echo "Backup: $BACKUP ; snapshot: $PRJ/EFI_test_87"
echo "config.plist e OC_EFI invariati. Riavvia solo dalla EFI NIVIDIA."
