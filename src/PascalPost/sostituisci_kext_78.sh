#!/bin/bash
# Installa il kext diagnostico 0.78.0 SOLO sulla chiavetta NIVIDIA (TEST 98 = Ramo B (i) + FIX transcfg(6), Linux sera-158):
# come il kext 0.76.0 (TEST 97, stato 3-LSF valido FIX-CMAC) ma il nuovo bit acr-cfg 0x80000, PRIMA di STARTCPU, dumpa il
# descrittore loader_config_v1 @DMEM0 e le aperture FBIF del SEC2 e applica il FIX wr 0x618=0x4 (LOCAL_FB fisico) + mask
# 0x624 bit7, per sbloccare la DMA del codice LS dalla WPR (lo spin a 0xfe7d-0xfeb4 diagnosticato da sera-158); dopo STARTCPU
# rilegge il PC a +1ms e i DMA fault 0x04c/0x0a8. acr-cfg consigliato a runtime: 0xf01f8 (= 0x80000 TEST 98 | 0x701f8 TEST 97)
# via pascalctl 0.29 (cap 0xfffff). La 0.78.0 corregge il cap dell'ioctl case 5 del kext (0.77.0 mascherava via il bit
# 0x80000 -> acr-cfg 0xf01f8 rifiutato). Conserva il kext 0.77.0 in backup fuori dalla EFI e crea la snapshot EFI_test_90.
# config.plist invariata (stesso SHA del test 0.77.0); OC_EFI interna (AIRDROP) solo lettura, non toccata.
set -euo pipefail

PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_78/PascalPost.kext"
NEWKEXT_SHA=e2441d5fdd6390f3bd3252a56a088d15011aebaba595ff7bec816d4677f2703c
OLDKEXT_SHA=d7f3b93bc1c4b5d37afcd5e2de79333a1b9dccac03067000f5e8bd19dfa9d886
CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
EXPECT_BYTES=16106127360

sha(){ shasum -a 256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }
[ -d "$NEWKEXT" ] || stop "bundle 0.78.0 mancante"
[ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "SHA del bundle inatteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.78.0" ] || stop "bundle non versione 0.78.0"
plutil -lint "$NEWKEXT/Contents/Info.plist" >/dev/null || stop "Info.plist non valido"
[ ! -e "$PRJ/EFI_test_90" ] || stop "EFI_test_90 esiste già"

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
BACKUP=/Volumes/NIVIDIA/PascalPost_0.77.0_backup.kext
STAGE=/Volumes/NIVIDIA/PascalPost_0.78.0_staging.kext
FAILED=/Volumes/NIVIDIA/PascalPost_0.78.0_failed.kext
[ -f "$OC/config.plist" ] || stop "config.plist NIVIDIA mancante"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diversa dalla configurazione di test"
[ -d "$PRJ/EFI_test_89/EFI" ] || stop "snapshot EFI_test_89 mancante"
[ ! -e "$BACKUP" ] && [ ! -e "$STAGE" ] && [ ! -e "$FAILED" ] || stop "percorso backup/staging già esistente"
[ -d "$KDIR" ] || stop "PascalPost.kext mancante sulla chiavetta"
[ "$(sha "$KDIR/Contents/MacOS/PascalPost")" = "$OLDKEXT_SHA" ] || stop "la chiavetta non contiene il kext 0.77.0 atteso"
OLD_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_89/EFI" | grep -v '/\._' || true)
[ -z "$OLD_DIFF" ] || stop "EFI corrente diversa da EFI_test_89; non modifico"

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
  stop "installazione fallita; 0.77.0 ripristinato"
fi
if [ "$(sha "$KDIR/Contents/MacOS/PascalPost")" != "$NEWKEXT_SHA" ]; then
  mv "$KDIR" "$FAILED"
  mv "$BACKUP" "$KDIR" || stop "verifica fallita e ripristino impossibile"
  stop "installazione verificata male; 0.77.0 ripristinato"
fi

mkdir "$PRJ/EFI_test_90"
ditto "$EFI" "$PRJ/EFI_test_90/EFI"
SNAP_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_90/EFI" | grep -v '/\._' || true)
[ -z "$SNAP_DIFF" ] || stop "snapshot EFI_test_90 diversa dalla NIVIDIA"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist è cambiata"
if [ -n "$OCEFI_BEFORE" ]; then
  [ "$(sha /Volumes/OC_EFI/EFI/OC/config.plist)" = "$OCEFI_BEFORE" ] || stop "OC_EFI interna è cambiata"
fi
sync
echo "PascalPost 0.78.0 installato e verificato sulla NIVIDIA."
echo "Backup: $BACKUP ; snapshot: $PRJ/EFI_test_90"
echo "config.plist e OC_EFI invariati. Riavvia solo dalla EFI NIVIDIA."
