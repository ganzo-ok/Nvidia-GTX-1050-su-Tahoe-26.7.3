#!/bin/bash
# Ricrea la chiavetta di test UFFICIALE (03/12/2026): CANCELLA la USB vuota attuale (volume NIVIDIA, ExFAT, 16.1 GB),
# la riformatta FAT32 col nome NIVIDIA, vi copia la EFI di test (da EFI_test_43, avviabile) con il kext 0.32.0 al
# posto della 0.31.0, e salva lo snapshot EFI_test_44.
# SICUREZZA: opera SOLO su una USB esterna+rimovibile da ~16.1 GB individuata PER NOME (NIVIDIA); verifica che NON sia
# il disco di TARGET_VOLUME (Ubuntu, disk7) né altri; non tocca OC_EFI (controlla solo che resti invariata prima/dopo).
# Uso:  bash src/PascalPost/ricrea_nividia_02.sh
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
SRCEFI="$PRJ/EFI_test_43/EFI"
EFT43_CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
NEWKEXT="$PRJ/src/PascalPost/out_32/PascalPost.kext"
NEWKEXT_SHA=059d22222e8e013a474de7e5b040856caa8b4ca0c1d7eb8aeac37f1f64cdaae7
NEWNAME=NIVIDIA
EXPECT_BYTES=16106127360            # 16.1 GB (tolleranza ±5%)

sha(){ shasum -a256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }

# --- sorgenti ---
[ -d "$SRCEFI/BOOT" ] && [ -f "$SRCEFI/OC/OpenCore.efi" ] && [ -f "$SRCEFI/OC/config.plist" ] || stop "EFI_test_43 incompleto"
[ "$(sha "$SRCEFI/OC/config.plist")" = "$EFT43_CFG_SHA" ] || stop "config di EFI_test_43 inatteso"
[ -d "$NEWKEXT" ] && [ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "kext 0.32.0 mancante o diverso dall'atteso"
[ -d "$PRJ/EFI_test_44" ] && stop "EFI_test_44 esiste già"

# --- OC_EFI interna: non la tocchiamo; registro il suo hash per confrontarlo a fine (invarianza, senza valore fisso) ---
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
echo "OC_EFI interna (solo riferimento, non la tocco): $OCEFI_BEFORE"

# --- individua la USB da cancellare PER NOME (volume NIVIDIA), mai per numero; verifica esterna/rimovibile/USB ---
[ -d /Volumes/NIVIDIA ] || stop "la chiavetta da rifare (volume 'NIVIDIA') non è montata"
DEV=$(diskutil info /Volumes/NIVIDIA | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')     # es. /dev/disk2s1
[ -n "$DEV" ] || stop "device della USB non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')   # es. disk2
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External'  || stop "$DEV NON è esterno — annullo"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "$DEV NON è rimovibile — annullo"
echo "$INFO" | grep -q 'Protocol: *USB'              || stop "$DEV NON è USB — annullo"
# dimensione del DISCO intero entro ±5% dell'atteso (evita di colpire dischi grandi, es. l'Ubuntu da 123 GB)
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] || stop "dimensione disco non leggibile"
LO=$((EXPECT_BYTES*95/100)); HI=$((EXPECT_BYTES*105/100))
[ "$WBYTES" -ge "$LO" ] && [ "$WBYTES" -le "$HI" ] || stop "dimensione $WBYTES fuori range atteso (~$EXPECT_BYTES): NON è la chiavetta giusta"
# il disco bersaglio NON deve essere quello di TARGET_VOLUME/Ubuntu
if [ -d /Volumes/TARGET_VOLUME ]; then
  TARGET_VOLUME_WHOLE=$(diskutil info /Volumes/TARGET_VOLUME | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
  [ "$WHOLE" != "$TARGET_VOLUME_WHOLE" ] || stop "il bersaglio coincide col disco di TARGET_VOLUME ($WHOLE)! ANNULLO"
fi
# non deve essere montata la Touchscreen o LINUXLIVE (doppia sicurezza)
for v in "Chiavetta funzionante Touchscreen" LINUXLIVE; do
  [ -d "/Volumes/$v" ] && stop "è montata anche '$v': scollegala e riprova" || true
done

echo "Bersaglio confermato: $DEV (disco $WHOLE), esterno/rimovibile/USB, $WBYTES byte."
echo ">>> CANCELLO e riformatto $DEV come FAT32 '$NEWNAME'..."
diskutil eraseVolume "MS-DOS FAT32" "$NEWNAME" "$DEV"
sleep 1
[ -d "/Volumes/$NEWNAME" ] || stop "dopo l'erase il volume $NEWNAME non è montato"

echo ">>> copio la EFI di test (EFI_test_43) + kext 0.32.0"
cp -R "$SRCEFI" "/Volumes/$NEWNAME/EFI"
rm -rf "/Volumes/$NEWNAME/EFI/OC/Kexts/PascalPost.kext"
cp -R "$NEWKEXT" "/Volumes/$NEWNAME/EFI/OC/Kexts/"
find "/Volumes/$NEWNAME" -name '._*' -delete 2>/dev/null || true
sync

echo ">>> snapshot EFI_test_44"
mkdir "$PRJ/EFI_test_44"
cp -R "/Volumes/$NEWNAME/EFI" "$PRJ/EFI_test_44/"
find "$PRJ/EFI_test_44" -name '._*' -delete 2>/dev/null || true

echo
echo "=== ESITO ==="
OC="/Volumes/$NEWNAME/EFI/OC"
echo "volume:          $NEWNAME ($DEV)"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")  ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config:          $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist" >/dev/null && echo "config.plist: OK"
DIFF=$(diff -rq "/Volumes/$NEWNAME/EFI" "$PRJ/EFI_test_44/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_44: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA!"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto. La chiavetta $NEWNAME è pronta con il kext 0.32.0."
