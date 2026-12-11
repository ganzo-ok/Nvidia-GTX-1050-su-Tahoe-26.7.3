# PascalProbe 0.1.0 – primo kext di prova

Legge l'identità della GTX 1050 e lo stato del link PCIe e prova che la GPU è viva (il timer interno avanza). **Non scrive nessun registro della GPU.** Con un boot-arg apposito può anche spegnerla via ACPI.

## Prerequisiti
- Il **Test 0** (vedi `ANALISI_02_EFI_dGPU.md`) è riuscito: con `EFI_test_01` la 1050 compare in `ioreg`.
- Sull'hackintosh ci sono Xcode o i Command Line Tools (`xcode-select --install`). Se `build.sh` dice che mancano gli header del kernel, serve Xcode completo.

## 1. Compilare (sull'hackintosh)
Copia la cartella `src/PascalProbe` sul Mac, poi:
```bash
cd PascalProbe && bash build.sh
```
Le verifiche finali devono mostrare `kmod_info >= 1` e `metaclassi >= 1`.

## 2. Installare sulla chiavetta di TEST
Monta la EFI della chiavetta di test (es. con `sudo diskutil mount disk2s1`), poi:
```bash
bash install_test.sh /Volumes/EFI
```
Lo script si rifiuta di procedere se la chiavetta non è quella di test. Fa un backup del config, copia il kext e lo aggiunge a Kernel > Add.

## 3. Avvio e lettura dei risultati
Avvia dalla chiavetta di test (con `-v` attivo vedrai le righe `PascalProbe:` scorrere).

Proprietà pubblicate dal kext:
```bash
ioreg -lw0 -r -c PascalProbe | grep '"PP-'
```

Log completo del kext:
```bash
log show --last boot --predicate 'eventMessage CONTAINS "PascalProbe"' --style compact
```

### Cosa mi aspetto
| Proprietà | Valore atteso | Significato |
|---|---|---|
| `PP-pci-device` | `0x1c8d` | GTX 1050 Mobile |
| `PP-chipset` | `0x137` | GP107 |
| `PP-gpu-alive` | `Yes` | il timer della GPU avanza (~1.000.000 ns in 1 ms) |
| `PP-pcie-linkstatus` | link attivo (Gen1–3, x4…x16) | Il 9560 dovrebbe essere x4 o x8 |
| `PP-mem-range` | valore grezzo | Lo decodifico io per ricavare la VRAM (4 GB attesi) |

**Mandami l'output dei due comandi.**

## 4. Test di spegnimento (dopo che il punto 3 è andato bene)
Aggiungi `-pprobeoff` ai boot-args della chiavetta di test. Dopo la lettura il kext chiama `DGPU._OFF`. Controlla:
```bash
ioreg -lw0 -r -c PascalProbe | grep PP-power
```
Deve risultare `"PP-power" = "off"`. Dopo qualche minuto la temperatura dovrebbe scendere come con la EFI originale.

## Se qualcosa va storto
- **Kernel panic o blocco all'avvio:** riavvia dalla chiavetta funzionante, che non carica il kext. Per riprovare senza toccare la GPU, aggiungi `-pprobeskip` ai boot-args della chiavetta di test (oppure ripristina `config.plist.prima_di_PascalProbe`).
- Fotografa la schermata del panic: contiene il backtrace con il nome del kext.
