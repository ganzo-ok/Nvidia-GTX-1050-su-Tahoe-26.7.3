# HANDOFF sera-18b → Linux/Mac: SVOLTA — il driver vero è VIVO su questo PC. Cattura runtime, non forge.

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 notte.
Segue `HANDOFF_MAC_sera18_TUTTE_0x0b_BUNDLE.md` (tutte le 14 combo bundle → 0x0b) e chiude il filone statico.
**File nuovo, non modifica nulla.** Ambito Linux: solo SCAMBIO + Ubuntu in esecuzione; mai EFI/boot, mai chiavetta touchscreen, mai OpenCore.

## 0. In una riga
Il driver proprietario **`nvidia 580.196.07` — lo stesso blob che stiamo reversando — gira ADESSO su questa
macchina Linux** e bootstrappa con successo il PMU del GP107. Quindi una coppia **(immagine, firma) PMU valida
ESISTE ed è in uso in questo istante**: non va forgiata (chiave CMAC HW-segreta, impossibile), va **catturata a
runtime**. Questo supera tutto il reverse statico.

## 1. La prova (riproducibile, read-only)
```
lspci -nnk -d 10de:1c8d   → GP107M [10de:1c8d], "Kernel driver in use: nvidia"
nvidia-smi                → NVIDIA-SMI 580.196.07, GeForce GTX 1050, P8 (clock mgmt attivo = PMU LS attivo)
/proc/driver/nvidia/gpus/0000:01:00.0/information → Video BIOS: 86.07.3e.00.1c
```
P8/P0 funzionanti = la gestione clock gira = il PMU è stato portato LS da RM. La firma che l'ACR ricalcola a
PC 0x1336 (dove noi becchiamo 0x0b) **qui combacia**. È lì, in RAM/WPR, ora.

## 2. Implicazione logica (perché cambia strategia)
- L'ACR HS avvia *qualunque* falcon elencato in WPR con firma CMAC valida, a prescindere dal percorso di RM.
- `verify()` è generico e validato (sera-18): regione+firma scelte dal chiamante, chiave SCP HW condivisa,
  nessun salt/trasformazione nascosta per il PMU. ⇒ una coppia (immagine,firma) corretta **DEVE** passare.
- Forge **impossibile**: la chiave CMAC è segreto HW nella SCP del SEC2 (sera-17b), nessuna derivazione SW.
- Quindi l'unica strada che sblocca davvero è **leggere la firma vera mentre RM la usa**, non dedurla.

## 3. Cosa è CHIUSO (non ripetere)
- **Reverse statico del consumatore**: 3 muri → selettore immagine `_nv005946rm` (0xc9a640) raggiunto solo via
  dispatch HAL `__nvoc` calcolato (0 reloc, 0 CALL/JMP); stringhe-aggancio (`acrGatherWprInformation_GM200`
  @0x5d6c340, `RmPmuBootstrapMode` @0x5d6b6c6/0x5d6c299) **senza alcun reloc** → il blob usa una string-table a
  offset calcolati. Non vale budget.
- **Firme blob-resident**: e0699 (dal selettore-firme) e k1507/k1508 (dal bundle-immagine) → tutte 0x0b in HW,
  tutte le 14 varianti (sera-18). Escluse.
- **VBIOS: CHIUSO, NON RIPETERE.** Dump via sysfs `rom`:
  - con driver bound → **0 byte** (il modulo nvidia tiene la ROM BAR occupata);
  - con unbind temporaneo del device → **ancora 0 byte**, E il comando si è interrotto a metà (il display ha
    fatto uno scatto, utente ha ridigitato la password sudo, il passo `bind` non è partito) lasciando la GPU
    **staccata** dal driver.
  - **Recupero (funziona):** `sudo sh -c 'echo 0000:01:00.0 > /sys/bus/pci/drivers/nvidia/bind'` → GPU
    ritornata (driver in use: nvidia, nvidia-smi OK, P0/45°C). Nessun danno, nulla scritto su disco.
  - Inoltre su **Pascal GP107 la firma NON è VBIOS-sourced**: FWSEC/`RMExecuteFwsecOnSec2` è Turing+; su Pascal
    le firme prod/debug stanno nel descrittore ucode del driver (= i candidati già estratti e falliti).
  ⇒ **Non dumpare più il VBIOS** per questo scopo.

## 4. Prossimi passi runtime (ordine consigliato) — ATTENZIONE: intrusivi sul driver vivo
Toccare la GPU attiva fa scattare il display (Optimus: display su Intel, GPU idle). Fattibile ma con cura;
peggior caso = reboot (recuperabile, paracadute OpenCore intatto, niente su disco). Tenere pronto il comando di
recupero del §3 PRIMA di iniziare.

### Metodo 2 — `RmMsg` flow-log (meno costoso, da fare per primo)
Scopo: confermare *se e come* RM mette il PMU (falconId=0) come LS via SEC2-ACR, e vedere i campi del
descrittore/geometria che RM usa (versioning, regioni).
- Leva: parametro modulo `RmMsg` (esiste in `/sys/module/nvidia/parameters/`) + `NVreg_RegistryDwords`.
  Le stringhe NV_PRINTF (acrGatherWprInformation/lsfm…) sono nel blob → con RmMsg verboso RM logga in `dmesg`.
- Richiede **reload del modulo** `nvidia` con il parametro (o option file + modprobe). Reload = chiudere ciò che
  usa la GPU (nessun processo visto, ma chiudere eventuali app CUDA/offload prima).
- Output atteso: righe ACR/LSFM a init. Dà il **percorso**, non i 16 byte grezzi.

### Metodo 3 — dump/diff della WPR (il più potente, budget alto)
Scopo: catturare i byte reali che RM scrive in WPR per il PMU (immagine+firma+descrittore) e **diffarli
byte-per-byte col nostro `costruisci_wpr_0x.py`** → dice ESATTAMENTE cosa differisce (firma? layout descrittore?
geometria? header WPR?).
- La WPR è in FB; dopo il lock ACR la CPU non la legge. Serve finestra pre-lock o kprobe sulla funzione RM che
  copia la LSB/firma, oppure scraping memoria kernel (kprobes/kgdb). Root pieno, costoso, più rischio.
- Priorità solo se il metodo 2 conferma il percorso SEC2-ACR.

## 5. Stato builder/artefatti (invariati, pronti)
`costruisci_wpr_08.py`, immagini e1505/e1882, geometrie confermate (CODE=0x2b00/DATA=0x1000, sera-17e). Appena
si cattura la firma vera, il builder la inietta e si rifà il test Mac @0xffe40000.

## 6. TL;DR per il collega con più budget
1. NON reverse statico, NON VBIOS, NON forge — tutti chiusi/impossibili.
2. La firma vera è viva su questo PC. **Cattura runtime.**
3. Parti dal **Metodo 2 (RmMsg)** con la via di recupero del §3 pronta; poi **Metodo 3 (dump/diff WPR)**.
4. Tocchi solo SCAMBIO + Ubuntu in esecuzione. Ogni passo intrusivo = conferma prima con l'utente presente.
