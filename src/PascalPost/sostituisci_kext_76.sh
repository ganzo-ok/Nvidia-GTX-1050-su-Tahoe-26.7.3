#!/bin/bash
# Installa il kext diagnostico 0.76.0 SOLO sulla chiavetta NIVIDIA (TEST 97 = Ramo B opzione (i), Linux sera-156): dallo
# stato 3-LSF valido collaudato (kext 0.75.0 FIX-CMAC, TEST 95: mbox0=0, SEC2 LS-halted, GR lazy=1 -> NS), il nuovo bit
# acr-cfg 0x40000 avvia il SEC2-RTOS senza args (STARTCPU condizionale), ne legge l'INIT (queue_info), poi invia
# BOOTSTRAP_FALCON per FECS(2) e GPCCS(3) con encoding sera-156 (hdr 0x00001008) e verifica LSMODE (SCTL bit0).
# acr-cfg consigliato a runtime: 0x701f8 (= 0x40000 TEST 97 | 0x30000 B-lazy 3-LSF + GR-lazy=1 | 0x1f8) via pascalctl 0.28
# (cap alzato a 0x7ffff). Conserva il kext 0.75.0 in backup fuori dalla EFI e crea la snapshot EFI_test_88. config.plist
# invariata (stesso SHA del test 0.75.0); OC_EFI interna (AIRDROP) solo lettura, non toccata.
set -euo pipefail

PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_76/PascalPost.kext"
NEWKEXT_SHA=f4686a0769510bfdb0749f233f4b1891550a4630842b10177f10c56d1c2facf6
OLDKEXT_SHA=71ba9d01aa820e49e6f30314ae43a3a435a0f16ba8bae7c06283605e7f7cbbbb
CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
EXPECT_BYTES=16106127360

sha(){ shasum -a 256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }
[ -d "$NEWKEXT" ] || stop "bundle 0.76.0 mancante"
[ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "SHA del bundle inatteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.76.0" ] || stop "bundle non versione 0.76.0"
plutil -lint "$NEWKEXT/Contents/Info.plist" >/dev/null || stop "Info.plist non valido"
[ ! -e "$PRJ/EFI_test_88" ] || stop "EFI_test_88 esiste già"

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
BACKUP=/Volumes/NIVIDIA/PascalPost_0.75.0_backup.kext
STAGE=/Volumes/NIVIDIA/PascalPost_0.76.0_staging.kext
FAILED=/Volumes/NIVIDIA/PascalPost_0.76.0_failed.kext
[ -f "$OC/config.plist" ] || stop "config.plist NIVIDIA mancante"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist diversa dalla configurazione di test"
[ -d "$PRJ/EFI_test_87/EFI" ] || stop "snapshot EFI_test_87 mancante"
[ ! -e "$BACKUP" ] && [ ! -e "$STAGE" ] && [ ! -e "$FAILED" ] || stop "percorso backup/staging già esistente"
[ -d "$KDIR" ] || stop "PascalPost.kext mancante sulla chiavetta"
[ "$(sha "$KDIR/Contents/MacOS/PascalPost")" = "$OLDKEXT_SHA" ] || stop "la chiavetta non contiene il kext 0.75.0 atteso"
OLD_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_87/EFI" | grep -v '/\._' || true)
[ -z "$OLD_DIFF" ] || stop "EFI corrente diversa da EFI_test_87; non modifico"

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
  stop "installazione fallita; 0.75.0 ripristinato"
fi
if [ "$(sha "$KDIR/Contents/MacOS/PascalPost")" != "$NEWKEXT_SHA" ]; then
  mv "$KDIR" "$FAILED"
  mv "$BACKUP" "$KDIR" || stop "verifica fallita e ripristino impossibile"
  stop "installazione verificata male; 0.75.0 ripristinato"
fi

mkdir "$PRJ/EFI_test_88"
ditto "$EFI" "$PRJ/EFI_test_88/EFI"
SNAP_DIFF=$(diff -rq "$EFI" "$PRJ/EFI_test_88/EFI" | grep -v '/\._' || true)
[ -z "$SNAP_DIFF" ] || stop "snapshot EFI_test_88 diversa dalla NIVIDIA"
[ "$(sha "$OC/config.plist")" = "$CFG_SHA" ] || stop "config.plist è cambiata"
if [ -n "$OCEFI_BEFORE" ]; then
  [ "$(sha /Volumes/OC_EFI/EFI/OC/config.plist)" = "$OCEFI_BEFORE" ] || stop "OC_EFI interna è cambiata"
fi
sync
echo "PascalPost 0.76.0 installato e verificato sulla NIVIDIA."
echo "Backup: $BACKUP ; snapshot: $PRJ/EFI_test_88"
echo "config.plist e OC_EFI invariati. Riavvia solo dalla EFI NIVIDIA."
