#!/bin/bash
# Installa il kext diagnostico 0.81.0 SOLO sulla chiavetta NIVIDIA (TEST 100 = continuazione COMPUTE dal Ramo B (i),
# Linux sera-164): identico a 0.79.0 (descrittore loader_config_v1 56B RISOLUTIVO, FECS+GPCCS in LS via SEC2-RTOS) ma
# col nuovo bit acr-cfg 0x200 (run 0x703f8) esegue, dallo stato LS gia' valido e SENZA re-bootstrap ne' reset GR:
# §4 letture clock/floorsweep + FASE A init PGRAPH + FASE B falcon_start + metodi FECS (discover_image_size 0x10).
# image.bin/sig.bin e descrittore 56B INVARIATI (nessuna re-firma). Conserva il kext 0.80.0 in backup fuori dalla EFI e
# crea la snapshot EFI_test_93. config.plist invariata (stesso SHA dei test precedenti, l'acr-cfg si imposta a runtime
# con pascalctl); OC_EFI interna solo lettura. Il reboot resta all'utente presente.
set -euo pipefail

PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_81/PascalPost.kext"
NEWKEXT_SHA=1cb7311414dc7ab3c4abc7a537ff76b862c172ddc3b6a360184c252d203a5dc4
OLDKEXT_SHA=07ac119b64f82aea0c5c55b2b402315962a0abaf7649c7a1e63ccddb47304e3a
CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
EXPECT_BYTES=16106127360

sha(){ shasum -a 256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }
[ -d "$NEWKEXT" ] || stop "bundle 0.81.0 mancante"
[ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "SHA del bundle 0.81.0 inatteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.81.0" ] || stop "bundle non versione 0.81.0"
plutil -lint "$NEWKEXT/Contents/Info.plist" >/dev/null || stop "Info.plist non valido"
[ ! -e "$PRJ/EFI_test_93" ] || stop "EFI_test_93 esiste già"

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
BACKUP=/Volumes/NIVIDIA/PascalPost_0.80.0_backup.kext
STAGE=/Volumes/NIVIDIA/PascalPost_0.81.0_staging.kext
FAILED=/Volumes/NIVIDIA/PascalPost_0.81.0_failed.kext
[ -f "$OC/config.plist" ] || stop "config.plist NIVIDIA mancante"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diversa dalla configurazione di test"
[ -d "$PRJ/EFI_test_92/EFI" ] || stop "snapshot EFI_test_92 mancante"
[ ! -e "$BACKUP" ] && [ ! -e "$STAGE" ] && [ ! -e "$FAILED" ] || stop "percorso backup/staging già esistente"
[ -d "$KDIR" ] || stop "PascalPost.kext mancante sulla chiavetta"
[ "$(sha "$KDIR/Contents/MacOS/PascalPost")" = "$OLDKEXT_SHA" ] || stop "la chiavetta non contiene il kext 0.80.0 atteso"
OLD_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_92/EFI" | grep -v '/\._' || true)
[ -z "$OLD_DIFF" ] || stop "EFI corrente diversa da EFI_test_92; non modifico"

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
  stop "installazione fallita; 0.79.0 ripristinato"
fi
if [ "$(sha "$KDIR/Contents/MacOS/PascalPost")" != "$NEWKEXT_SHA" ]; then
  mv "$KDIR" "$FAILED"
  mv "$BACKUP" "$KDIR" || stop "verifica fallita e ripristino impossibile"
  stop "installazione verificata male; 0.79.0 ripristinato"
fi

mkdir "$PRJ/EFI_test_93"
ditto "$EFI" "$PRJ/EFI_test_93/EFI"
SNAP_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_93/EFI" | grep -v '/\._' || true)
[ -z "$SNAP_DIFF" ] || stop "snapshot EFI_test_93 diversa dalla NIVIDIA"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist è cambiata"
if [ -n "$OCEFI_BEFORE" ]; then
  [ "$(sha /Volumes/OC_EFI/EFI/OC/config.plist)" = "$OCEFI_BEFORE" ] || stop "OC_EFI interna è cambiata"
fi
sync
echo "PascalPost 0.81.0 installato e verificato sulla NIVIDIA."
echo "Backup: $BACKUP ; snapshot: $PRJ/EFI_test_93"
echo "config.plist e OC_EFI invariati. Riavvia solo dalla EFI NIVIDIA."
