#!/bin/bash
# Copia gli artefatti macOS nuovi (0.32.0/0.33.0, pascalctl 0.16, builder rev.04, blob PMU, Test 56/57, handoff,
# EFI_test_45) nella cartella di progetto su SCAMBIO, per il collega Linux. ADDITIVO: non cancella nulla di suo.
# Il REGISTRO lo copia come file DATATO a parte (non sovrascrive il suo).
# SICUREZZA: scrive SOLO sul volume 'SCAMBIO' esterno+rimovibile+USB che contiene la cartella di progetto,
# NON è NIVIDIA (~16 GB) né la Touchscreen. Si ferma a ogni anomalia. Da lanciare quando hai inserito la chiavetta Ubuntu.
# Uso:  bash src/acr/copia_su_scambio_01.sh
set -uo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
PROJNAME="Driver Nvidia GTX 1050 MacOS"
DEST="/Volumes/SCAMBIO/$PROJNAME"
stop(){ echo "STOP: $*"; exit 1; }

# --- verifica che SCAMBIO sia davvero la chiavetta giusta (per nome + contenuto + USB/External/Removable) ---
[ -d /Volumes/SCAMBIO ] || stop "SCAMBIO non è montata: inserisci la chiavetta Ubuntu e riprova"
DEV=$(diskutil info /Volumes/SCAMBIO | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')
[ -n "$DEV" ] || stop "device di SCAMBIO non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External'  || stop "$DEV NON è esterno — annullo"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "$DEV NON è rimovibile — annullo"
echo "$INFO" | grep -q 'Protocol: *USB'              || stop "$DEV NON è USB — annullo"
# NON deve essere la NIVIDIA (~16.1 GB): il disco di SCAMBIO è la chiavetta Ubuntu da ~128 GB
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] && [ "$WBYTES" -gt 40000000000 ] || stop "disco di SCAMBIO ($WBYTES byte) troppo piccolo: non è la chiavetta Ubuntu da ~128 GB"
if [ -d /Volumes/NIVIDIA ]; then
  NIV_WHOLE=$(diskutil info /Volumes/NIVIDIA | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
  [ "$WHOLE" != "$NIV_WHOLE" ] || stop "il bersaglio coincide col disco di NIVIDIA! ANNULLO"
fi
[ -d "/Volumes/Chiavetta funzionante Touchscreen" ] && stop "è montata la Touchscreen: scollegala" || true
# deve già contenere la cartella di progetto (è la cartella di scambio, non una qualunque USB)
[ -d "$DEST" ] || stop "su SCAMBIO non c'è la cartella '$PROJNAME': non è la chiavetta di scambio giusta"

echo "SCAMBIO confermata: $DEV (disco $WHOLE, $WBYTES byte). Destinazione: $DEST"

# --- elenco artefatti da copiare (percorsi relativi al progetto) ---
ITEMS=(
  "src/PascalPost/PascalPost_32.cpp" "src/PascalPost/Info_32.plist" "src/PascalPost/build_32.sh" "src/PascalPost/out_32"
  "src/PascalPost/PascalPost_33.cpp" "src/PascalPost/Info_33.plist" "src/PascalPost/build_33.sh" "src/PascalPost/out_33"
  "src/PascalPost/sostituisci_kext_33.sh" "src/PascalPost/ricrea_nividia_02.sh"
  "src/pascalctl/pascalctl_16.c" "src/pascalctl/build_pascalctl_16.sh" "src/pascalctl/out_16"
  "src/acr/costruisci_wpr_03.py" "src/acr/costruisci_wpr_04.py" "src/acr/HANDOFF_pmu_packaging_01.md"
  "src/acr/HANDOFF_pmu_falconid_RISPOSTA_01.md"
  "src/acr/HANDOFF_pmu_reale_01.md" "src/acr/copia_su_scambio_01.sh"
  "src/acr/out_pmu_k2203_mac" "src/acr/out_pmu_k2200_mac" "src/acr/out_pmu_k2197_mac" "src/acr/out_pmu_k2206_mac"
  "firmware/nvidia/gp107/pmu_k2197" "firmware/nvidia/gp107/pmu_k2206" "firmware/SHA256_PMU_02.txt"
  "TEST_56" "TEST_57" "TEST_58" "EFI_test_45"
)

echo ">>> copio (additivo, nessuna cancellazione)..."
COPIED=0; MISSING=0
for p in "${ITEMS[@]}"; do
  if [ ! -e "$PRJ/$p" ]; then echo "  (assente, salto) $p"; MISSING=$((MISSING+1)); continue; fi
  mkdir -p "$DEST/$(dirname "$p")" || stop "mkdir fallita per $(dirname "$p")"
  rsync -a "$PRJ/$p" "$DEST/$(dirname "$p")/" || stop "rsync fallita per $p"
  echo "  ok  $p"; COPIED=$((COPIED+1))
done

# --- REGISTRO: file datato a parte, per non sovrascrivere quello del collega ---
STAMP=$(date +%Y%m%d)
cp "$PRJ/REGISTRO_MODIFICHE_01.md" "$DEST/REGISTRO_MODIFICHE_01_DA_MACOS_${STAMP}.md" && echo "  ok  REGISTRO -> REGISTRO_MODIFICHE_01_DA_MACOS_${STAMP}.md (datato, non sovrascrive il suo)"

find "$DEST" -name '._*' -delete 2>/dev/null || true
sync
echo
echo "=== ESITO ==="
echo "copiati $COPIED elementi, $MISSING assenti."
echo "verifica kext 0.33.0 su SCAMBIO: $(shasum -a256 "$DEST/src/PascalPost/out_33/PascalPost.kext/Contents/MacOS/PascalPost" 2>/dev/null | cut -d' ' -f1)"
echo "   (atteso 66e506c13705ddfc7dbb6191d5cffc89ef30d75b04cb5cd39a8fdb5183ec05c3)"
echo "handoff per il collega: $DEST/src/acr/HANDOFF_pmu_packaging_01.md"
echo "Fatto. Al prossimo avvio Linux, il collega parte da HANDOFF_pmu_packaging_01.md."
