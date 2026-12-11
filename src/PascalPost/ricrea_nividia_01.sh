#!/bin/bash
# Ricrea da zero la chiavetta di test (Test 55): CANCELLA la USB attuale (etichetta NVIDIA, la "efi di settembre"),
# la riformatta FAT32 col nome NIVIDIA (nome canonico del progetto), vi copia la EFI di test completa (da EFI_test_42,
# backup avviabile) con il kext 0.31.0 al posto della 0.30.0, e salva lo snapshot EFI_test_43.
# SICUREZZA: opera SOLO su una USB esterna+rimovibile da ~15.4 GB con una sola partizione; verifica OC_EFI interna
# invariata; si ferma a ogni anomalia. NON tocca OC_EFI né altri dischi.
# Uso:  bash src/PascalPost/ricrea_nividia_01.sh      (dalla cartella del progetto, autorizzato dall'utente)
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
SRCEFI="$PRJ/EFI_test_42/EFI"
NEWKEXT="$PRJ/src/PascalPost/out_31/PascalPost.kext"
NEWKEXT_SHA=4373cbb5a2eba46cc797f6c16ab66ce859804ea3ca6a66227c65794fc952fb0c
EFT42_CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c
OCEFI_SHA=290c5da39f367615373af94527cb88d8825a48d46e43916c0156de0724c8d893
NEWNAME=NIVIDIA
EXPECT_BYTES=15375237120            # 15.4 GB (tolleranza ±5%)

sha(){ shasum -a256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }

# --- backup/sorgenti ---
[ -d "$SRCEFI/BOOT" ] && [ -f "$SRCEFI/OC/OpenCore.efi" ] && [ -f "$SRCEFI/OC/config.plist" ] || stop "backup EFI_test_42 incompleto"
[ "$(sha "$SRCEFI/OC/config.plist")" = "$EFT42_CFG_SHA" ] || stop "config di EFI_test_42 inatteso"
[ -d "$NEWKEXT" ] && [ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "kext 0.31.0 mancante o diverso dall'atteso"
[ -d "$PRJ/EFI_test_43" ] && stop "EFI_test_43 esiste già"

# --- OC_EFI interna: deve esserci ed essere quella attesa; NON la tocchiamo ---
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_SHA" ] || stop "OC_EFI diversa dal riferimento (290c5da3…): macchina/stato inatteso"

# --- individua la USB da cancellare PER NOME (volume NVIDIA), mai per numero; poi verifica che sia esterna/rimovibile ---
[ -d /Volumes/NVIDIA ] || stop "la chiavetta da rifare (volume 'NVIDIA') non è montata"
DEV=$(diskutil info /Volumes/NVIDIA | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')     # es. /dev/disk2s1
[ -n "$DEV" ] || stop "device della USB non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')   # es. disk2
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External'  || stop "$DEV NON è esterno — annullo"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "$DEV NON è rimovibile — annullo"
echo "$INFO" | grep -q 'Protocol: *USB'              || stop "$DEV NON è USB — annullo"
# dimensione del DISCO intero entro ±5% dell'atteso (evita di colpire dischi grandi)
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] || stop "dimensione disco non leggibile"
LO=$((EXPECT_BYTES*95/100)); HI=$((EXPECT_BYTES*105/100))
[ "$WBYTES" -ge "$LO" ] && [ "$WBYTES" -le "$HI" ] || stop "dimensione $WBYTES fuori range atteso (~$EXPECT_BYTES): NON è la chiavetta giusta"
# niente Touchscreen/LINUXLIVE montate (doppia sicurezza)
for v in "Chiavetta funzionante Touchscreen" LINUXLIVE NIVIDIA; do
  if [ -d "/Volumes/$v" ]; then stop "è montata anche '$v': scollega tutto tranne la USB da rifare"; fi
done

echo "Bersaglio confermato: $DEV (disco $WHOLE), esterno/rimovibile/USB, $WBYTES byte."
echo "OC_EFI interna invariata e attesa ($OCEFI_BEFORE)."
echo ">>> CANCELLO e riformatto $DEV come FAT32 '$NEWNAME'..."
diskutil eraseVolume "MS-DOS FAT32" "$NEWNAME" "$DEV"
sleep 1
[ -d "/Volumes/$NEWNAME" ] || stop "dopo l'erase il volume $NEWNAME non è montato"

echo ">>> copio la EFI di test (EFI_test_42) + kext 0.31.0"
cp -R "$SRCEFI" "/Volumes/$NEWNAME/EFI"
rm -rf "/Volumes/$NEWNAME/EFI/OC/Kexts/PascalPost.kext"
cp -R "$NEWKEXT" "/Volumes/$NEWNAME/EFI/OC/Kexts/"
# ripulisci eventuali AppleDouble
find "/Volumes/$NEWNAME" -name '._*' -delete 2>/dev/null || true
sync

echo ">>> snapshot EFI_test_43"
mkdir "$PRJ/EFI_test_43"
cp -R "/Volumes/$NEWNAME/EFI" "$PRJ/EFI_test_43/"
find "$PRJ/EFI_test_43" -name '._*' -delete 2>/dev/null || true

echo
echo "=== ESITO ==="
OC="/Volumes/$NEWNAME/EFI/OC"
echo "volume:          $NEWNAME ($DEV)"
echo "kext installato: $(sha "$OC/Kexts/PascalPost.kext/Contents/MacOS/PascalPost")  ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$OC/Kexts/PascalPost.kext/Contents/Info.plist"))"
echo "config:          $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist" >/dev/null && echo "config.plist: OK"
echo "boot-args:       $(/usr/libexec/PlistBuddy -c 'Print :NVRAM:Add:7C436110-AB2A-4BBB-A880-FE41995C9F82:boot-args' "$OC/config.plist" 2>/dev/null || echo '(controlla a mano)')"
DIFF=$(diff -rq "/Volumes/$NEWNAME/EFI" "$PRJ/EFI_test_43/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_43: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA!"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto. La chiavetta $NEWNAME è pronta con il kext 0.31.0."
