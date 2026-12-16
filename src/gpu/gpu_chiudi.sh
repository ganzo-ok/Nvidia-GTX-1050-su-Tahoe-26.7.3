#!/bin/bash
# Chiude la sessione e riporta la GPU a pulito. Uso: sudo bash src/gpu/gpu_chiudi.sh
cd "$(dirname "$0")/../.." || exit 1; P=src/pascalctl/out_14/pascalctl
[ "$(id -u)" = 0 ] || { echo "serve sudo"; exit 1; }
"$P" cp-stato 2>&1 | grep -q "sessione aperta" && { "$P" cp-chiudi | head -1; }
"$P" reset 2>&1 | grep "PS-reset-result"
