#!/bin/bash
# Copia PascalProbe.kext nella EFI della chiavetta di TEST e lo aggiunge a Kernel > Add del config.plist.
# Uso:  bash install_test.sh /Volumes/EFI      (la partizione EFI della chiavetta di test, già montata)
# Non usarlo sulla chiavetta funzionante.
set -eu
EFI_VOL=${1:?"indica il volume EFI della chiavetta di test, es. /Volumes/EFI"}
SRC=$(cd "$(dirname "$0")" && pwd)
KEXT="$SRC/out/PascalProbe.kext"
OC="$EFI_VOL/EFI/OC"
CFG="$OC/config.plist"
PB=/usr/libexec/PlistBuddy

[ -d "$KEXT" ] || { echo "Prima compila: bash build.sh"; exit 1; }
[ -f "$CFG" ]  || { echo "config.plist non trovato in $OC"; exit 1; }
ls "$OC/ACPI/SSDT-DGPU-ON_01.aml" >/dev/null 2>&1 || { echo "Questa non sembra la EFI di test (manca SSDT-DGPU-ON_01.aml). Mi fermo."; exit 1; }

cp "$CFG" "$CFG.prima_di_PascalProbe"
rm -rf "$OC/Kexts/PascalProbe.kext"
cp -R "$KEXT" "$OC/Kexts/"

if $PB -c "Print :Kernel:Add" "$CFG" | grep -q "PascalProbe.kext"; then
    echo "Voce già presente in Kernel > Add"
else
    N=$($PB -c "Print :Kernel:Add" "$CFG" | grep -c "BundlePath")
    $PB -c "Add :Kernel:Add:$N dict" "$CFG"
    $PB -c "Add :Kernel:Add:$N:Arch string x86_64" "$CFG"
    $PB -c "Add :Kernel:Add:$N:BundlePath string PascalProbe.kext" "$CFG"
    $PB -c "Add :Kernel:Add:$N:Comment string 'Prova GTX 1050 (solo lettura)'" "$CFG"
    $PB -c "Add :Kernel:Add:$N:Enabled bool true" "$CFG"
    $PB -c "Add :Kernel:Add:$N:ExecutablePath string Contents/MacOS/PascalProbe" "$CFG"
    $PB -c "Add :Kernel:Add:$N:MaxKernel string" "$CFG"
    $PB -c "Add :Kernel:Add:$N:MinKernel string" "$CFG"
    $PB -c "Add :Kernel:Add:$N:PlistPath string Contents/Info.plist" "$CFG"
    echo "Aggiunta voce $N in Kernel > Add"
fi
plutil -lint "$CFG"
echo "Backup del config: $CFG.prima_di_PascalProbe"
