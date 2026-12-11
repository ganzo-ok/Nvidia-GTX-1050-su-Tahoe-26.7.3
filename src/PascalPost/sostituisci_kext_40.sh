#!/bin/bash
# Sostituisce SOLO il kext sulla chiavetta di test UFFICIALE NIVIDIA: 0.39.0 -> 0.40.0 (reg-scrivi, selettore 11).
# NON riformatta, NON tocca OpenCore/config: la EFI (EFI_test_43, con -ppost) e' gia' corretta.
# Il kext 0.40.0 = 0.39.0 + comando reg-scrivi (sel. 11): scrittura MIRATA di UN registro con readback, allow-list
#   RIGIDA nel kext a SOLI {0x137044 (COEFF PLL spento, Stadio 1), 0x137024 (COEFF GPCPLL, Stadio 2 reclock PDIV)}.
#   Nessun altro registro scrivibile; reg-leggi e tutto il resto invariati. Esperimento write GPCPLL TEST_74 (Linux
#   sera-46), AUTORIZZATO dall'utente. Vedi NOTE_0.40.0_regscrivi_write_gpcpll.md.
# SICUREZZA: identica a sostituisci_kext_38.sh. Opera SOLO sul volume 'NIVIDIA' esterno+rimovibile+USB da ~16.1 GB,
#   diverso dal volume di destinazione; verifica che il kext attuale sia il 0.39.0 atteso e che la config sia quella di EFI_test_43;
#   OC_EFI interna solo controllata (invariante). Snapshot in EFI_test_52.
# Uso:  bash src/PascalPost/sostituisci_kext_40.sh
#
# >>> PRIMA DI LANCIARE <<<  (il kext ha un UUID casuale che cambia a ogni build):
#   1) build finale:   bash src/PascalPost/build_40.sh
#   2) sha del build:  shasum -a256 src/PascalPost/out_40/PascalPost.kext/Contents/MacOS/PascalPost
#   3) controllare che coincida con NEWKEXT_SHA qui sotto (gia' impostato alla build del 07/12).
set -euo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
NEWKEXT="$PRJ/src/PascalPost/out_40/PascalPost.kext"
NEWKEXT_SHA=a4bc4edfb9b0ffe4049093eae3add7525a2fd75bb47f202b7aa9cc777200ebeb        # build 0.40.0 del 07/12 (reg-scrivi, allow-list 0x137044/0x137024)
OLDKEXT_SHA=f964205f2d498225fdec28096e0e07a2475223b086028a7ac8b2a8b6227bff60        # 0.39.0 (atteso sullo stick ora)
EFT43_CFG_SHA=eecc69d1db618423af62a130bd6bbbfce6e183e6357ee4aab87a3887d08f453c      # config.plist di EFI_test_43
EXPECT_BYTES=16106127360            # 16.1 GB (tolleranza ±5%)

sha(){ shasum -a256 "$1" | cut -d' ' -f1; }
stop(){ echo "STOP: $*"; exit 1; }

# --- nuovo kext ---
case "$NEWKEXT_SHA" in DA_RIEMPIRE_*) stop "NEWKEXT_SHA non impostato: fai il build finale e incolla lo sha (vedi testata)";; esac
[ -d "$NEWKEXT" ] && [ "$(sha "$NEWKEXT/Contents/MacOS/PascalPost")" = "$NEWKEXT_SHA" ] || stop "kext 0.40.0 mancante o diverso dall'atteso"
[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$NEWKEXT/Contents/Info.plist")" = "0.40.0" ] || stop "il kext non e' 0.40.0"
[ -d "$PRJ/EFI_test_52" ] && stop "EFI_test_52 esiste gia'"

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
# --- e' davvero la nostra chiavetta di test (EFI_test_43) col kext 0.39.0 atteso? ---
[ -f "$OC/config.plist" ] || stop "config.plist non trovato sullo stick: non e' la EFI di test"
[ "$(sha "$OC/config.plist")" = "$EFT43_CFG_SHA" ] || stop "config.plist dello stick diverso da EFI_test_43: NON tocco nulla"
[ -d "$KDIR" ] || stop "kext PascalPost non presente sullo stick"
CUR=$(sha "$KDIR/Contents/MacOS/PascalPost")
if [ "$CUR" = "$NEWKEXT_SHA" ]; then echo "Lo stick ha GIA' il kext 0.40.0: niente da fare."; exit 0; fi
[ "$CUR" = "$OLDKEXT_SHA" ] || stop "il kext sullo stick ($CUR) non e' ne' 0.39.0 ne' 0.40.0: mi fermo per sicurezza"

echo "Bersaglio confermato: $DEV (disco $WHOLE), esterno/rimovibile/USB, $WBYTES byte, kext attuale 0.39.0."
echo ">>> sostituisco SOLO il kext (0.39.0 -> 0.40.0); OpenCore/config intatti"
rm -rf "$KDIR"
cp -R "$NEWKEXT" "$OC/Kexts/"
find "/Volumes/NIVIDIA" -name '._*' -delete 2>/dev/null || true
sync

echo ">>> snapshot EFI_test_52"
mkdir "$PRJ/EFI_test_52"
cp -R "/Volumes/NIVIDIA/EFI" "$PRJ/EFI_test_52/"
find "$PRJ/EFI_test_52" -name '._*' -delete 2>/dev/null || true

echo
echo "=== ESITO ==="
echo "kext installato: $(sha "$KDIR/Contents/MacOS/PascalPost")  ($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$KDIR/Contents/Info.plist"))"
echo "config (intatta): $(sha "$OC/config.plist")"
plutil -lint "$OC/config.plist" >/dev/null && echo "config.plist: OK"
DIFF=$(diff -rq "/Volumes/NIVIDIA/EFI" "$PRJ/EFI_test_52/EFI" | grep -v '/\._' || true)
[ -z "$DIFF" ] && echo "snapshot EFI_test_52: identica alla chiavetta" || { echo "$DIFF"; stop "snapshot diversa"; }
OCEFI_AFTER=$(sha /Volumes/OC_EFI/EFI/OC/config.plist)
[ "$OCEFI_BEFORE" = "$OCEFI_AFTER" ] && echo "OC_EFI invariata: $OCEFI_AFTER" || stop "OC_EFI CAMBIATA!"
diskutil unmount OC_EFI >/dev/null 2>&1 || true
echo "Fatto. La chiavetta NIVIDIA ora ha il kext 0.40.0. Riavvia nella EFI di test, poi lancia TEST_74"
echo "(esperimento write GPCPLL a 2 stadi): IO_SONO_LUTENTE_PRESENTE=si bash TEST_74_WRITE_GPCPLL/esegui_01.sh"
