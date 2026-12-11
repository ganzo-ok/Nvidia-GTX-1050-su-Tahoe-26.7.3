#!/bin/bash
# Sostituisce SOLO il kext sulla chiavetta di test UFFICIALE NIVIDIA: 0.41.0 -> 0.42.0 (nuovo comando i2c-rd16, sel. 12).
# NON riformatta, NON tocca OpenCore/config: la EFI (EFI_test_43, con -ppost) e' gia' corretta.
# Il kext 0.42.0 = 0.41.0 + i2c-rd16 (selettore 12): bit-bang I2C in-kernel sul registro-bus PMGR gf119
#   (0x00d014+drive*0x20, gated a GPU idle), per sondare l'INA3221 (Linux sera-63, TEST_81). reg-leggi/reg-scrivi
#   invariati; la allow-list di reg-scrivi resta {0x137044, 0x137024, 0x137250}. Nessun write al clock-tree.
# SICUREZZA: identica a sostituisci_kext_41.sh. Opera SOLO sul volume 'NIVIDIA' esterno+rimovibile+USB da ~16.1 GB,
#   diverso dal volume di destinazione; verifica che il kext attuale sia il 0.41.0 atteso e che la config sia quella di EFI_test_43;
#   OC_EFI interna solo controllata (invariante, ora e' di Progetto AIRDROP: confronto before/after). Snapshot in EFI_test_54.
# Uso:  bash src/PascalPost/sostituisci_kext_42.sh
#
# >>> PRIMA DI LANCIARE <<<  (il kext ha un UUID casuale che cambia a ogni build):
#   1) build finale:   bash src/PascalPost/build_42.sh
#   2) sha del build:  shasum -a256 src/PascalPost/out_42/PascalPost.kext/Contents/MacOS/PascalPost
#   3) controllare che coincida con NEWKEXT_SHA qui sotto.
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_42/PascalPost.kext"
NEWKEXT_SHA=6cf0c835c4e7bfc2e13d4e6e911d0e92588889988d35d59a4ed8e164a33cb5ae        # build 0.42.0 (nuovo comando i2c-rd16 selettore 12, sonda INA3221)
OLDKEXT_SHA=962a3f843d708431ad5440acbbca232b9b91f8a895c4b0f4146df502de7cc50d        # 0.41.0 (atteso sullo stick ora)
EFT43_CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c      # config.plist di EFI_test_43
EXPECT_BYTES=16106127360            # 16.1 GB (tolleranza ±5%)

sha(){ shasum -a256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }

# --- nuovo kext ---
case "$NEWKEXT_SHA" in DA_RIEMPIRE_*) stop "NEWKEXT_SHA non impostato: fai il build finale e incolla lo sha (vedi testata)";; esac
[ -d "$NEWKEXT" ] && [ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "kext 0.42.0 mancante o diverso dall'atteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.42.0" ] || stop "il kext non e' 0.42.0"
[ -d "$PRJ/EFI_test_54" ] && stop "EFI_test_54 esiste gia'"

# --- OC_EFI interna: non la tocchiamo; registro il suo hash per confrontarlo a fine (invarianza) ---
[ -d /Volumes/OC_EFI ] || diskutil mount OC_EFI >/dev/null 2>&1 || true
[ -f /Volumes/OC_EFI/EFI/OC/config.plist ] || stop "OC_EFI non montata"
OCEFI_BEFORE=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
echo "OC_EFI interna (solo riferimento, non la tocco): $OCEFI_BEFORE"

# --- individua la chiavetta PER NOME (NIVIDIA); verifica esterna/rimovibile/USB ---
[ -d /Volumes/NIVIDIA ] || stop "la chiavetta 'NIVIDIA' non e' montata"
DEV=$(diskutil info /Volumes/NIVIDIA | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')
[ -n "$DEV" ] || stop "device della USB non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External'  || stop "$DEV NON e' esterno — annullo"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "$DEV NON e' rimovibile — annullo"
echo "$INFO" | grep -q 'Protocol: *USB'              || stop "$DEV NON e' USB — annullo"
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] || stop "dimensione disco non leggibile"
LO=$((EXPECT_BYTES*95/100)); HI=$((EXPECT_BYTES*105/100))
[ "$WBYTES" -ge "$LO" ] && [ "$WBYTES" -le "$HI" ] || stop "dimensione $WBYTES fuori range (~$EXPECT_BYTES): NON e' la chiavetta giusta"
if [ -d /Volumes/TARGET_VOLUME ]; then
  TARGET_VOLUME_WHOLE=$(diskutil info /Volumes/TARGET_VOLUME | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
  [ "$WHOLE" != "$TARGET_VOLUME_WHOLE" ] || stop "il bersaglio coincide col disco di TARGET_VOLUME ($WHOLE)! ANNULLO"
fi
for v in "Chiavetta funzionante Touchscreen" LINUXLIVE; do
  [ -d "/Volumes/$v" ] && stop "e' montata anche '$v': scollegala e riprova" || true
done

OC="/Volumes/NIVIDIA/EFI/OC"
KDIR="$OC/Kexts/PascalPost.kext"
# --- e' davvero la nostra chiavetta di test (EFI_test_43) col kext 0.41.0 atteso? ---
[ -f "$OC/config.plist" ] || stop "config.plist non trovato sullo stick: non e' la EFI di test"
[ "$(sha "$OC/config.plist")" = "$EFT43_CFG_SHA" ] || stop "config.plist dello stick diverso da EFI_test_43: NON tocco nulla"
[ -d "$KDIR" ] || stop "kext PascalPost non presente sullo stick"
CUR=$(sha "$KDIR/Contents/MacOS/PascalPost")
if [ "$CUR" = "$NEWKEXT_SHA" ]; then echo "Lo stick ha GIA' il kext 0.42.0: niente da fare."; exit 0; fi
[ "$CUR" = "$OLDKEXT_SHA" ] || stop "il kext sullo stick ($CUR) non e' ne' 0.41.0 ne' 0.42.0: mi fermo per sicurezza"

echo "Bersaglio confermato: $DEV (disco $WHOLE), esterno/rimovibile/USB, $WBYTES byte, kext attuale 0.41.0."
echo ">>> sostituisco SOLO il kext (0.41.0 -> 0.42.0); OpenCore/config intatti"
rm -rf "$KDIR"
cp -R "$NEWKEXT" "$OC/Kexts/"
find "/Volumes/NIVIDIA" -name '._*' -delete 2>/dev/null || true
sync

echo ">>> snapshot EFI_test_54"
mkdir "$PRJ/EFI_test_54"
cp -R "/Volumes/NIVIDIA/EFI" "$PRJ/EFI_test_54/"
find "$PRJ/EFI_test_54" -name '._*' -delete 2>/dev/null || true

echo
echo "=== ESITO ==="
echo "kext installato: $(sha "$KDIR/Contents/MacOS/PascalPost")  ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$KDIR/Contents/Info.plist"))"
echo "config (intatta): $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist" >/dev/null && echo "config.plist: OK"
DIFF=$(diff -rq "/Volumes/NIVIDIA/EFI" "$PRJ/EFI_test_54/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_54: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA!"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto. La chiavetta NIVIDIA ora ha il kext 0.42.0. Riavvia nella EFI di test, poi lancia TEST_81"
echo "(scan INA3221, GPU idle): IO_SONO_LUTENTE_PRESENTE=si bash TEST_81_INA3221_SCAN/esegui_01.sh"
