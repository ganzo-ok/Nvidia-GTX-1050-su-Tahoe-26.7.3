#!/bin/bash
# Push additivo Mac -> SCAMBIO degli artefatti VAL-FECS / Test 63 (nuova regola: a fine di OGNI test).
# NON cancella nulla. Verifiche di sicurezza su SCAMBIO (USB+External+Removable, contiene la cartella di progetto,
# NON e' NIVIDIA ~16GB ne' la Touchscreen). Si ferma a ogni anomalia.
set -uo pipefail
PRJ=$(cd "$(dirname "$0")/../.." && pwd)
PROJNAME="Driver Nvidia GTX 1050 MacOS"
DEST="/Volumes/SCAMBIO/$PROJNAME"
stop(){ echo "STOP: $*"; exit 1; }

[ -d /Volumes/SCAMBIO ] || stop "SCAMBIO non montata"
DEV=$(diskutil info /Volumes/SCAMBIO | awk -F': *' '/Device Node/{print $2}' | tr -d ' ')
[ -n "$DEV" ] || stop "device di SCAMBIO non trovato"
WHOLE=$(diskutil info "$DEV" | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
INFO=$(diskutil info "$DEV")
echo "$INFO" | grep -q 'Device Location: *External'  || stop "$DEV NON e' esterno"
echo "$INFO" | grep -q 'Removable Media: *Removable' || stop "$DEV NON e' rimovibile"
echo "$INFO" | grep -q 'Protocol: *USB'              || stop "$DEV NON e' USB"
WBYTES=$(diskutil info "/dev/$WHOLE" | awk -F'[()]' '/Disk Size/{print $2}' | awk '{print $1}')
[ -n "$WBYTES" ] && [ "$WBYTES" -gt 40000000000 ] || stop "disco di SCAMBIO troppo piccolo (non e' la chiavetta Ubuntu ~128GB)"
if [ -d /Volumes/NIVIDIA ]; then
  NIV_WHOLE=$(diskutil info /Volumes/NIVIDIA | awk -F': *' '/Part of Whole/{print $2}' | head -1 | tr -d ' ')
  [ "$WHOLE" != "$NIV_WHOLE" ] || stop "il bersaglio coincide con NIVIDIA! ANNULLO"
fi
[ -d "/Volumes/Chiavetta funzionante Touchscreen" ] && stop "e' montata la Touchscreen: scollegala" || true
[ -d "$DEST" ] || stop "su SCAMBIO non c'e' la cartella '$PROJNAME'"
echo "SCAMBIO confermata: $DEV (disco $WHOLE, $WBYTES byte). Destinazione: $DEST"

ITEMS=(
  "src/acr/costruisci_wpr_valfecs_01.py" "src/acr/push_scambio_valfecs_01.sh"
  "src/acr/HANDOFF_MAC_sera15_VALFECS_C1C2_RISPOSTA_01.md"
  "src/acr/out_valfecs_clean" "src/acr/out_valfecs_fecsbad"
  "TEST_62_VALFECS" "TEST_63_C1C2"
  "REGISTRO_VALFECS_DA_MACOS_20261205.md"
)
echo ">>> copio (additivo, nessuna cancellazione)..."
COPIED=0; MISSING=0
for p in "${ITEMS[@]}"; do
  if [ ! -e "$PRJ/$p" ]; then echo "  (assente, salto) $p"; MISSING=$((MISSING+1)); continue; fi
  mkdir -p "$DEST/$(dirname "$p")" || stop "mkdir fallita per $(dirname "$p")"
  rsync -a "$PRJ/$p" "$DEST/$(dirname "$p")/" || stop "rsync fallita per $p"
  echo "  ok  $p"; COPIED=$((COPIED+1))
done
find "$DEST" -name '._*' -delete 2>/dev/null || true
sync
echo "=== ESITO: copiati $COPIED, assenti $MISSING ==="
echo "VAL-FECS: TEST_62_VALFECS/RISULTATI_01.md (mbox0 0->0x0b su 1 byte FECS CODE)."
echo "Test 63:  TEST_63_C1C2/RISULTATI_01.md (regione CODE esclusa; palla al reverse Linux)."
