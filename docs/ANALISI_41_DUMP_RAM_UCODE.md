# Analisi 41 – Dump RAM dell'ucode PMU: perché, come, con quali probabilità (30/11/2026)

## Perché l'offline è chiuso (misurato oggi)
Scansione di entropia della `.rodata` del blob `nv-kernel.o_binary` (1258 blocchi da 64 KB):

| Entropia blocco | Quota | Significato |
|---|---|---|
| ~8.0 bit/byte (max) | **92,1%** | **cifrato/compresso** |
| 5,0–7,9 | 5,6% | codice/dati misti |
| < 5,0 | 2,4% | tabelle/stringhe/zeri |

Il grosso della `.rodata` (dove sta l'ucode PMU) è **a entropia massima = cifrato**. Confermato dal fatto che il bootstrap PMU
(367 byte) non compare nel blob né in chiaro né con XOR-1byte (Analisi 40). **Estrarre l'ucode a tavolino è impossibile** senza
reversare lo schema di cifratura di RM. Quindi il dump dalla RAM è la via obbligata.

## L'idea del dump (e perché è solida)
Al caricamento, RM **decifra** l'ucode in RAM e ne carica una parte (il bootstrap, 367 byte) nel PMU **via PIO, in chiaro**. Quei 367
byte:
- nel blob **non ci sono** (cifrati);
- nel PMU ci arrivano **in chiaro** (li abbiamo dalla traccia Test 53);
- quindi **devono esistere in chiaro nella RAM del kernel**, dentro il buffer ucode di RM.

**Prova di stabilità dell'àncora:** nei 10 caricamenti del PMU della traccia Test 53 i 367 byte sono **identici byte-per-byte**. È
un'impronta univoca. Cercandola in `/proc/kcore` si localizza il buffer; dumpando la finestra intorno (−64 KB … +1 MB) si cattura il
**contenitore firmato** (descrittore + bootloader + codice app + dati app + firma).

## Lo script (`TEST_54/dump_01.sh`, copia su chiavetta `dump.sh`)
Tutto in **sola lettura** (nessuna scrittura alla GPU; legge `/proc/kcore` e BAR0 in lettura):
1. assicura il driver 580 caricato (lo reinstalla dalla chiavetta se serve, come il Test 53);
2. carica nvidia + nvidia-smi (PMU su → ucode in RAM);
3. **conferma incrociata:** rilegge l'IMEM del PMU dal vivo via BAR0 (bonus, non essenziale);
4. **ricerca principale:** scansiona i segmenti PT_LOAD di `/proc/kcore` cercando i 367 byte (con sotto-àncore di riserva), e per ogni
   riscontro dumpa la finestra su `LOG_DUMP/<data>/ucode_container_NN.bin`.

Àncora incorporata nello script in base64, sha256 `c12f5a98d54846d5c82d73d232b51b570cbdb9e6cdcb8d998a746a565cb8d912` (367 byte).
`dump.sh` su chiavetta sha256 `fdeff7daabdd98692a581fa3b01f0039093f5aa379331f392f19d773fb23bdd9`.

## Probabilità ed esiti (onesti)
- **Buona** probabilità di trovare l'àncora: RM in genere tiene l'immagine ucode in RAM per tutta la vita del driver (per reset/recupero).
- **Se trovata:** abbiamo il contenitore da ritagliare e studiare. **Non** garantisce B1: resta da verificare che la nostra catena ACR
  accetti quell'immagine **per i fuse di QUESTA GPU** (la firma è legata al modello/revisione). Se l'accetta, abbiamo il pezzo mancante.
- **Se 0 riscontri:** o l'ucode è stato liberato dopo l'uso, o `/proc/kcore` è limitato (lockdown/Secure Boot). Varianti di riserva
  (per una sessione successiva): (a) scansione *durante* il caricamento del driver; (b) lettura della FB (WPR) prima del lock, via
  finestra PRAMIN; (c) usare la rilettura IMEM/DMEM come base per lo studio (non ricaricabile, ma utile al reverse).

## Nota legale/di scopo
Estrazione per **sola interoperabilità personale** su questo singolo PC, come tutto il progetto. Niente redistribuzione dell'ucode.

**Stato:** script e comandi pronti su LINUXLIVE (`dump.sh`, `COMANDI_DUMP.txt`). In attesa che l'utente avvii Linux (GRUB "Test 24",
Wi-Fi, `bash /cdrom/dump.sh`) e torni con "fatto".
