#!/bin/bash
# Installa il kext diagnostico 0.62.0 SOLO sulla chiavetta NIVIDIA.
# Il kext 0.61.0 viene conservato come backup fuori dalla EFI; la EFI installata viene snapshot-tata in EFI_test_74.
# Nessuna riformattazione, modifica a config.plist, scrittura su clock o accesso in scrittura a OC_EFI.
set -euo pipefail

PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_62/PascalPost.kext"
NEWKEXT_SHA=493cc1fa1e78393f7e84ce05c2f5ebc485c8c21eb285dd551dc3c336936b2110
OLDKEXT_SHA=fdfe10684b82ef1916f163039231b363ea81d41f5631768b2e6c9e3ef94b11e2
EFT43_CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
EXPECT_BYTES=16106127360

sha(){ shasum -a 256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }

[ "$NEWKEXT_SHA" != "INSERIRE_SHA256_DOPO_BUILD" ] || stop "inserire e verificare NEWKEXT_SHA dopo il build"
[ -d "$NEWKEXT" ] || stop "kext 0.62.0 non trovato: $NEWKEXT"
[ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "SHA del nuovo kext inatteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.62.0" ] || stop "bundle non versione 0.62.0"
plutil -lint "$NEWKEXT/Contents/Info.plist" >/dev/null || stop "Info.plist del nuovo bundle non valido"
[ ! -e "$PRJ/EFI_test_74" ] || stop "EFI_test_74 esiste già; non sovrascrivo"

[ -d /Volumes/NIVIDIA ] || stop "la chiavetta NIVIDIA non è montata"
[ -d /Volumes/TARGET_VOLUME ] || stop "TARGET_VOLUME non è montata: impossibile verificare che sia un disco diverso"
DEV=$(diskutil info /Volumes/NIVIDIA | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')
[ -n "$DEV" ] || stop "device USB non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External' || stop "$DEV non è esterno"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "$DEV non è rimovibile"
echo "$INFO" | grep -q 'Protocol: *USB' || stop "$DEV non è USB"
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] || stop "dimensione disco non leggibile"
LO=$((EXPECT_BYTES*95/100)); HI=$((EXPECT_BYTES*105/100))
[ "$WBYTES" -ge "$LO" ] && [ "$WBYTES" -le "$HI" ] || stop "dimensione fuori intervallo della NIVIDIA"
TARGET_VOLUME_WHOLE=$(diskutil info /Volumes/TARGET_VOLUME | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
[ "$WHOLE" != "$TARGET_VOLUME_WHOLE" ] || stop "NIVIDIA coincide con il disco TARGET_VOLUME"
for v in "Chiavetta funzionante Touchscreen" LINUXLIVE; do
  [ ! -d "/Volumes/$v" ] || stop "è montato anche '$v'; scollegarlo prima di procedere"
done

OC=/Volumes/NIVIDIA/EFI/OC
EFI=/Volumes/NIVIDIA/EFI
KDIR="$OC/Kexts/PascalPost.kext"
BACKUP=/Volumes/NIVIDIA/PascalPost_0.61.0_backup.kext
STAGE=/Volumes/NIVIDIA/PascalPost_0.62.0_staging.kext
FAILED=/Volumes/NIVIDIA/PascalPost_0.62.0_failed.kext
[ -f "$OC/config.plist" ] || stop "config.plist NIVIDIA mancante"
[ "$(sha "$OC/config.plist")" = "$EFT43_CFG_SHA" ] || stop "config.plist non coincide con EFI_test_43"
[ -d "$PRJ/EFI_test_73/EFI" ] || stop "snapshot EFI_test_73 mancante"
[ ! -e "$BACKUP" ] && [ ! -e "$STAGE" ] && [ ! -e "$FAILED" ] || stop "percorso backup/staging già esistente"
[ -d "$KDIR" ] || stop "PascalPost.kext non presente sulla chiavetta"
[ "$(sha "$KDIR/Contents/MacOS/PascalPost")" = "$OLDKEXT_SHA" ] || stop "il kext sulla chiavetta non è il 0.61.0 atteso"
OLD_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_73/EFI" | grep -v '/\._' || true)
[ -z "$OLD_DIFF" ] || stop "EFI NIVIDIA non coincide con EFI_test_73; non tocco nulla"

OCEFI_BEFORE=""
if [ -f /Volumes/OC_EFI/EFI/OC/config.plist ]; then
  OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
  echo "OC_EFI interna montata: controllo sola lettura (sha $OCEFI_BEFORE)"
else
  echo "OC_EFI interna non montata: non la monto e non la tocco"
fi

echo "Bersaglio verificato: $DEV, disco $WHOLE, esterno/USB/rimovibile, $WBYTES byte."
echo "Preparo staging; il kext 0.61.0 esistente sarà spostato in backup, non cancellato."
ditto "$NEWKEXT" "$STAGE"
[ "$(sha "$STAGE/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "verifica dello staging fallita"
plutil -lint "$STAGE/Contents/Info.plist" >/dev/null || stop "Info.plist nello staging non valido"
mv "$KDIR" "$BACKUP"
if ! mv "$STAGE" "$KDIR"; then
  mv "$BACKUP" "$KDIR" || stop "installazione e ripristino falliti; backup conservato in $BACKUP"
  stop "installazione fallita; kext 0.61.0 ripristinato"
fi
if [ "$(sha "$KDIR/Contents/MacOS/PascalPost")" != "$NEWKEXT_SHA" ]; then
  mv "$KDIR" "$FAILED"
  mv "$BACKUP" "$KDIR" || stop "verifica fallita e ripristino impossibile; bundle conservati su NIVIDIA"
  stop "verifica installazione fallita; kext 0.61.0 ripristinato"
fi

mkdir "$PRJ/EFI_test_74"
ditto "$EFI" "$PRJ/EFI_test_74/EFI"
SNAP_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_74/EFI" | grep -v '/\._' || true)
[ -z "$SNAP_DIFF" ] || stop "snapshot EFI_test_74 non coincide con la chiavetta"
[ "$(sha "$OC/config.plist")" = "$EFT43_CFG_SHA" ] || stop "config.plist è cambiato"
if [ -n "$OCEFI_BEFORE" ]; then
  [ "$(sha /Volumes/OC_EFI/EFI/OC/config.plist)" = "$OCEFI_BEFORE" ] || stop "OC_EFI interna è cambiata"
fi
sync

echo "Installazione verificata: PascalPost 0.62.0 sulla NIVIDIA."
echo "Backup non cancellato: $BACKUP"
echo "Snapshot verificato: $PRJ/EFI_test_74"
echo "config.plist e OC_EFI invariati. Riavvia solo dalla EFI NIVIDIA di test."
