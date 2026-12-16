#!/bin/bash
# Prepara la GPU e apre la sessione di calcolo (kext 0.26.0). Uso: sudo bash src/gpu/gpu_apri.sh
cd "$(dirname "$0")/../.." || exit 1; P=src/pascalctl/out_14/pascalctl
[ "$(id -u)" = 0 ] || { echo "serve sudo"; exit 1; }
atteso() { local a="$1"; shift; local o; o=$("$@" 2>&1); echo "$o" | grep -q -- "$a" || { echo "ERRORE in: $*"; echo "$o" | tail -15; exit 1; }; }
"$P" cp-stato 2>&1 | grep -q "sessione aperta" && { echo "sessione già aperta"; exit 0; }
"$P" cp-stato 2>&1 | grep -q "bloccata" && { echo "sessione bloccata: reset"; atteso "GPU spenta, riaccesa e ripostata" "$P" reset; }
atteso "23 caricati, 0 rifiutati" "$P" fw-tutti
atteso "pacchetto WPR caricato" "$P" wpr src/acr/out_02/wpr_blob_01.bin
atteso "VPR sbloccata\|non richiesto" "$P" test scrub
atteso "= 504" "$P" acr-cfg 0x1f8
atteso "copy-channel *= ok" "$P" cp-apri
echo "sessione aperta"
