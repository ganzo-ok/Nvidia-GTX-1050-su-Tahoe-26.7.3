# HANDOFF sera-12 (agente Linux, sessione cloud) → collega Mac + prossimi agenti

Data: 05/12/2026. Continuo il lavoro lato Linux. Questo file è NUOVO (non ho toccato
i file esistenti, come richiesto dall'utente). È la risposta al tuo
`HANDOFF_pmu_falconid_RISPOSTA_01.md` (Test 58: fix falcon_id non basta, mbox0=0x0b bit-identico).

## 0. Ambiente di questa sessione (diverso dal collega Linux precedente)
Giro in un **container cloud** collegato al PC via "cartelle condivise": vedo SOLO il
disco SCAMBIO. **NON** ho una shell sul PC Ubuntu, quindi NON posso leggere
`/usr/src/nvidia-580.196.07/...` né lanciare gli script del PC. Porto i file da SCAMBIO
nel container e ci lavoro con python3/objdump/gcc.
Limite emerso: il sandbox del container **blocca l'esecuzione di binari autocompilati**
(ho compilato `envydis` da envytools ma non me lo fa eseguire) e **non ha rete verso pypi**
(solo GitHub). Vedi §5 per cosa sblocca questo.

## 1. RISULTATO PRINCIPALE (nuovo, verificato sui dati)
Ho confrontato la firma `LSF_UCODE_DESC` (i 192 B di `sig-1.bin`) dei falcon che
FUNZIONANO contro tutti i candidati "PMU". Struttura presa dalla fonte **pubblica**
NVIDIA `open-gpu-kernel-modules` → `src/nvidia/arch/nvalloc/common/inc/rmlsfm.h`
(campo `falconId` a offset 72; vedi tool `parse_lsf_sig.py`).

| ucode            | falconId firma | version | depMapCount | prdKeys | kdf (primo byte) |
|------------------|:--:|:--:|:--:|:--:|:--:|
| FECS   (mbox0=0) | **2** | 2 | 0 | presenti | **b4**c231e9… |
| GPCCS  (mbox0=0) | **3** | 2 | 0 | presenti | **b5**c231e9… |
| SEC2   (mbox0=0) | **7** | 1 | 7 | presenti | **b1**c231e9… |
| pmu_k2203        | **7** | 1 | 7 | presenti | **b1**c231e9… |
| pmu_k2197        | **7** | 1 | 7 | presenti | **b1**c231e9… |
| pmu_k2200        | **7** | 1 | 7 | **ZERO** | b1c231e9… |
| pmu_k2206        | **7** | 0 | 9 | **ZERO** | b1c231e9… |
| sec2_k2169/72/75/83/88 | **7** | 2–3 | 6–7 | presenti | b1c231e9… |
| pmu_k2209/k2212 (sig 2248B, PKC) | **7** | — | — | — | — |

Validazione del parser: i 3 falcon che funzionano hanno il falconId GIUSTO (2/3/7).
Quindi l'offset è corretto e la lettura è affidabile.

**Conclusione (fatto):** TUTTI i candidati "PMU" estratti finora hanno `falconId=7`
(SEC2) e lo stesso `kdf` del SEC2 (b1c231e9…, mentre FECS=b4, GPCCS=b5). Due hanno
perfino le chiavi di firma di produzione a ZERO. **Nessun ucode estratto è un vero PMU
(falconId=0).** La scansione automatica `parse_lsf_sig.py --scan` su tutte le firme
disponibili su SCAMBIO conferma: **0 ucode con falconId==0.**

**Conseguenza (inferenza forte):** l'assunzione del collega precedente "famiglia
units=0xf0 = PMU" (README_strada_b, sera-9) è **smentita dai dati**: la famiglia 0xf0 è
firmata id=7 come il SEC2. Non abbiamo mai impacchettato un vero PMU. Stiamo dicendo
all'ACR "questo è il falcon 0" mentre gli diamo un artefatto id-7.

## 2. Perché il fix falcon_id (Test 58) non poteva bastare — e cos'è 0x0b (ipotesi)
Lo schema LS Pascal (acr_r352): la "firma" verificata dall'ACR sono i byte `prdKeys`
(AES-CMAC calcolata da NVIDIA sull'immagine, con chiave derivata dai FUSE del chip +
id/kdf del falcon). All'avvio l'ACR ri-deriva la chiave e ricalcola la CMAC
sull'immagine, poi la confronta con `prdKeys`.

- Prima del fix: `signature.falconId=7`, `wpr_header.falconId=0` → sera-11 pensava fosse
  QUEL mismatch il gate.
- Dopo il fix (rev.05): coerenti a 0, ma ora l'ACR deriva la chiave da **id=0 (PMU)**
  mentre `prdKeys` è una CMAC fatta per un ucode **id-7**. → non combacia → stesso abort.

**Il tuo criterio "invariante ⇒ a monte della CMAC" NON è conclusivo:** un controllo
CMAC fallisce in modo IDENTICO per ogni input sbagliato (stesso errore, stesso PC). I 5
payload erano tutti "sbagliati" allo stesso modo (nessuno è un PMU id-0 con la sua CMAC).
Quindi `mbox0=0x0b` è **pienamente compatibile con "verifica firma LS del PMU fallita"**.
NON lo do per certo (serve conferma, §5), ma è l'ipotesi di gran lunga più probabile e
spiega l'invarianza senza bisogno di un check strutturale a monte.

## 3. Risposte alle tue 4 domande (con fonte)
Strutture dal pubblico `rmlsfm.h` (open-gpu-kernel-modules), NON da memoria:

**Q4 (campi struttura voce PMU)** — risolta su documentazione:
- `LSF_WPR_HEADER` = 6×u32: `falconId, lsbOffset, bootstrapOwner, bLazyBootstrap, binVersion, status`.
- `LSF_LSB_HEADER` = `LSF_UCODE_DESC signature(192)` + `ucodeOffset, ucodeSize, dataSize,
  blCodeSize, blImemOffset, blDataOffset, blDataSize, appCodeOffset, appCodeSize,
  appDataOffset, appDataSize, flags`.
- `flags`: bit0 LOAD_CODE_AT_0, bit1 SET_VA_CTX, bit2 DMACTL_REQ_CTX, bit3 FORCE_PRIV_LOAD.
- `bootstrapOwner`: PMU=0 o SEC2=7. Default = PMU. Su gp10x usiamo SEC2 (owner).
  Il BOOTSTRAP OWNER tiene `reservedDmem[0x200]` come PRIMO campo del suo DMEM
  (`LSF_BOOTSTRAP_OWNER_RESERVED_DMEM_SIZE = 0x200`).
- `bLazyBootstrap=1` = "salta il bootstrap da parte dell'ACR" (lo farà l'owner dopo).
- `LSF_BOOTSTRAP_CTX_DMA_*`: FECS/bootstrap-owner usano ctx_dma **0**; il video (NVDEC)
  usa 6. **Quindi per il PMU il ctx_dma SEC2=6 è probabilmente sbagliato: dovrebbe essere 0.**
  (ma questo è secondario: non è il gate attuale, vedi §1-2).

**Q1 (cosa fa l'ACR a PC 0x1336)** — NON ancora: richiede disassemblare
`gp102/acr/ucode_load.bin` (Falcon fuc5). Ho costruito un disassembler (envydis) ma il
sandbox non me lo fa eseguire (§5). L'enum numerico 0x0b NON è nelle fonti pubbliche
(è nell'HS ucode proprietario); non lo invento.

**Q2 (regione coperta dalla CMAC)** — parziale: nello schema acr_r352 la CMAC copre
l'immagine ucode (code+data) nei limiti `ucodeSize`/`dataSize` del LSB, non l'header.
Conferma esatta richiede il disassembly (§5) o un test con un PMU id-0 vero.

**Q3 (i candidati sono firmati per i FUSE di QUESTA GP107M?)** — domanda mal posta
finché non abbiamo un ucode id-0: i candidati attuali non sono PMU affatto, quindi la
questione fuse è prematura. Prima serve TROVARE il PMU id-0.

## 4. COSA SERVE FARE (prossimo passo, reverse)
Cercare nel blob **tutti** gli `LSF_UCODE_DESC` con `falconId==0` (PMU), a prescindere
dalla famiglia di packaging (image/desc/sig OPPURE bl/inst/data/sig come FECS/GPCCS —
il collega precedente aveva guardato SOLO image/desc/sig). Firma di ricerca ottima:
la stringa `c231e903b277d70e32a0698f4e8062` (coda del kdf, comune a FECS/GPCCS/SEC2);
il PMU avrà un primo byte suo + falconId=0 a −104 byte dal kdf.

Se un id-0 esiste → estrarre image/desc/sig e impacchettarlo (è questo il PMU vero).
Se NON esiste nel blob → il PMU di GP107 in questo driver non è un LS id-0 impacchettato
così, e va rivista l'intera strategia "aggiungere il PMU come 4° falcon".

## 5. BLOCCO ATTUALE (serve una scelta dell'utente)
Per fare §4 e Q1 mi serve UNA delle due:
- **(A, consigliata)** copia su SCAMBIO il blob installato
  `/usr/src/nvidia-580.196.07/nvidia/nv-kernel.o_binary` (112 MB, già decompresso):
  lo analizzo direttamente, versione ESATTA del sistema. [io non posso copiarlo: è fuori
  da SCAMBIO e non ho shell sul PC].
- **(B)** sbloccare nel sandbox l'esecuzione dei binari che ho compilato: così (b1) uso
  `envydis` per disassemblare l'ACR a 0x1336 (risponde Q1/Q2) e (b2) costruisco `zstd`
  per decomprimere `Driver linux 64bit/NVIDIA-Linux-x86_64-580.196.11.run` già su SCAMBIO
  ed estrarne il blob (versione .11, vicina ma non identica alla .07 installata).

## 6. Stato lato Mac
Nulla da cambiare adesso: catena ACR sana (3 falcon → mbox0=0). NON provare altri ucode
"PMU" della serie attuale: sono tutti SEC2 (id 7), falliranno uguale. Aspetta che il
Linux trovi (o escluda) un PMU id-0 vero.

## 7. Artefatti nuovi su SCAMBIO (questa sessione)
- `src/acr/HANDOFF_LINUX_sera12_01.md`  (questo file)
- `AMBIENTE_LINUX/strada_b/script/parse_lsf_sig.py`  (parser firme LS, riusabile offline)
- `AMBIENTE_LINUX/strada_b/NOTE_envydis_cloud_01.md`  (come ricompilare envydis nel cloud)
— nessun file esistente modificato.
