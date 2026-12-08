# Analisi 37 – Dentro il driver NVIDIA 580 (strada B), 29/11/2026
Ispezione in **sola lettura** del driver proprietario `NVIDIA-Linux-x86_64-580.95.05.run`. Niente è stato installato o eseguito:
ho estratto dal pacchetto **un solo file** (`kernel/nvidia/nv-kernel.o_binary`) in una cartella temporanea e l'ho esaminato con
`llvm-nm`, `llvm-objdump` e `strings`. Nessuna scrittura sulla GPU, nessun file del progetto modificato.

## 1. Cosa contiene il pacchetto (1.220 file)
| Parte | Contenuto |
|---|---|
| `firmware/` | **solo** `gsp_tu10x.bin` (Turing) e `gsp_ga10x.bin` (Ampere). **Nessun firmware Pascal come file a sé** |
| `kernel/nvidia/nv-kernel.o_binary` | 112 MB, ELF x86-64. È il "resource manager" (RM): qui dentro c'è tutto il firmware delle GPU pre-Turing |
| resto | librerie utente (CUDA, OpenGL…), tool, sorgenti dei moduli kernel "open" (wrapper, non il RM) |

**La GTX 1050 è supportata** dal driver 580 (elencata esplicitamente). Il 580 è l'ultimo ramo con Pascal.

## 2. Il firmware del PMU: c'è, ma non è estraibile come file
Dentro `nv-kernel.o_binary` ci sono, in chiaro, le prove che il reclocking Pascal vive qui:
- un intero sottosistema **P-state / perf**: `PERF_GET_PSTATE_INFO`, `RMForcePstate`, `RmPstate20`, `RMEnableOverclockingAllPstates`, `DisableOverclockedPstates`…
- il **PMU**: stringhe `PMU ucode`, `RmPmuBootstrapMode`, `RmPmuUcodeProfile`, e il protocollo a messaggi `PMU RPC` (coda di comandi).

**Il problema:** l'ucode del PMU e il codice che lo pilota sono **dentro un blob offuscato**:
| Dato | Valore |
|---|---|
| `.rodata` (dove stanno gli ucode incorporati) | ~82 MB, tutti simboli anonimi tipo `_nv002063rm` |
| `.text` (il codice del RM che carica e comanda il PMU) | ~15 MB, anch'esso offuscato |
| Simboli con nomi di architettura (gp107, pascal…) | **zero**: impossibile dire "questo pezzo è il PMU della GP107" dal nome |

Quindi non esiste un `pmu/ucode.bin` da prendere e infilare nella catena ACR che abbiamo già. Il firmware è un'immagine interna,
probabilmente cifrata/firmata, identificabile solo ricostruendo come il RM la seleziona e la carica.

## 3. Cosa significa per la strada B
Il reclocking del driver proprietario **non** è "un firmware firmato + una scrittura di registro" (come immaginava il documento
reclocking). È: **ucode PMU residente + un dialogo a comandi (RPC) gestito dal RM**. Per rifarlo nel nostro kext servirebbe:

| Pezzo | Difficoltà |
|---|---|
| Isolare l'ucode del PMU per GP107 dai 82 MB offuscati | alta: nessun nome, formato interno |
| Capirne il formato e come il RM lo autentica/carica | alta |
| Ricostruire il protocollo RPC "vai a P-state N" | alta: non documentato |
| Decodificare le tabelle VBIOS (tensioni, timing memoria) | aperta da prima (perf table v0x50 non pubblica) |

Tutti e quattro insieme. È fattibile in teoria, ma è il lavoro "mesi, esito incerto" di ANALISI_36 — ora con il motivo concreto:
**il firmware non è un file separabile e il suo protocollo è chiuso.**

## 4. Le due forme reali della strada B
- **B1 – reverse engineering del blob**: estrarre e reimplementare ucode PMU + RPC nel kext. Massimo sforzo, rischio hardware nella
  fase di scrittura (tensioni/timing), esito incerto.
- **B2 – far girare il driver vero su Linux** (la chiavetta LINUXLIVE approvata): è l'unico posto dove questo stack fa il reclocking
  *come l'ha pensato NVIDIA*. Non porta la velocità su macOS, ma **misura il tetto reale** della scheda e dice se il PLL (illeggibile
  nel Test 51) diventa accessibile quando il PMU gira. È lecito, sicuro, e dà i numeri veri prima di decidere se affrontare B1.

## 5. Conclusione
Il materiale per il reclocking c'è nel driver, ma in forma chiusa e non separabile: la strada B non è "copiare un file", è reverse
engineering di un sottosistema offuscato più la decodifica delle tabelle VBIOS. Prima di investirci, B2 (misura su Linux) chiarisce a
costo zero se il risultato vale lo sforzo. File estratto in cartella temporanea (si cancella al riavvio); nel progetto non resta copia
del driver oltre ai `.run` già presenti.
