# HANDOFF sera-24 → Mac: lo script estrai_acr_rm.py era SBAGLIATO; ACR di RM estratto correttamente. 07/12/2026

Autore: agente Claude Code (shell Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `HANDOFF_MAC_sera23_ACR_VS_ACR_NOUVEAU_vs_RM.md` §3-4.
**Tutto SOLA LETTURA del blob + build di un tool; nessuna GPU, nessun modulo, nessuna scrittura al sistema fuori da apt.**

## 0. TL;DR
1. **`AMBIENTE_LINUX/strada_acr_rm/estrai_acr_rm.py` NON funziona**: cerca lo stub HS-entry `f430fc3d..` nel blob
   **grezzo**, ma nel blob gli ucode sono **compressi raw-DEFLATE** in `g_bindata_pvt[]` → **0 occorrenze, 0 candidati**.
2. **Metodo corretto** (quello con cui fu estratto e1882): decomprimere prima con `bd_extract.py`
   (`zlib.decompressobj(-15)` quando `flags & 0x1`), POI scansionare i decompressi. Fatto: 2350 entry, 96.8 MB.
3. **9 ucode falcon** hanno lo stub-entry `f430fc3d..` a +0x100. Salvati in
   `AMBIENTE_LINUX/strada_acr_rm/catture_acr/hs_eNNNN.bin` (+ `INDICE_sha.txt`).
4. **Conferma §4 (Mac):** in NESSUNO dei 9 compaiono IMEM-sicura / `verify()` / firma-prod dell'ACR di **nouveau**
   (`71bb401a..`/`3e441400..`/`3ef5753d..` assenti). ⇒ **l'ACR di RM è un binario diverso da quello di nouveau.**
   La diagnosi del Mac regge: dare a un ACR-nouveau la coppia PMU di RM compone un preimage diverso → 0x0b.
5. **envydis compilato e pronto** su Linux: `…/scratchpad/envytools/build/envydis/envydis` (NB: non ha `-s`; tagliare
   i primi 0x100 byte con dd per disassemblare dalla IMEM). Toolchain installata via apt: git, cmake, flex, bison, libxml2-dev.
6. **SPEC D'INTERFACCIA PRONTA → `src/acr/SPEC_LINUX_sera24_ACR_RM_e2056_INTERFACCIA.md`**: geometria, firme, size,
   layout IMEM/DMEM, bootvec e procedura di prova per adottare e2056 nel kext. **Il Mac può testare subito** (sostituire
   ucode_load.bin con hs_e2056.bin + rifare S0/TEST_64) senza attendere i punti aperti (formato descrittore, disasm verify).

## 1. I 9 ucode HS (ancora `f430fc3d..` @0x100), size e sha256
| entry | size | sha256 (hs_eNNNN.bin) |
|-------|------|------------------------|
| e2028 | 2816  (0xb00)  | 46342c2f3fa6eadc16b2ddb633aa23904e968fd291f00757b75e81237e0ed612 |
| e2034 | 2816  (0xb00)  | c957f3876bf0bed1229140cb7cb7bc364bb0d4456e8a4a5c8d5cc9ac7a13f7a3 |
| e2108 | 3072  (0xc00)  | fde80c34f2e66a6868069c326a565bb2bd5b92fa055821e901a618827c118461 |
| e2114 | 3072  (0xc00)  | 4156b7453de7aa456b71c9b3b6b2d6c52139ccfe98be9d43916df9d6602e0795 |
| e2056 | 6144  (0x1800) | 683a36e40ca293935ac3a2718c5b8a1d0b30172428d0a8356e8463acaab15cd3 |
| e2062 | 6144  (0x1800) | 71c70947caaa33e2a0b69ffc535dd4a4a7c9dce81534317da8ebcc99ada6c6a0 |
| e1782 | 13568 (0x3500) | df47bf0c1782295c8e5009541689d91cb31b3cabf3fb33bf35ba11e06f3808bb |
| e1876 | 15616 (0x3d00) | 109f9717b3d3c0412427d76354daef6c3c09d3088948bfa755c1f7001e8f049c |
| e1882 | 16640 (0x4100) | b03fcb3095f6fe336dbd83f3140953e1df4f57f7f1cd25829bef8e7d25e50670  = **PMU noto** |

Escono a coppie (2028/2034, 2108/2114, 2056/2062) = quasi certamente **prod/debug sign** della stessa immagine.
Tutti condividono i primi 16B `d000400000fe0400bda47e100000f802` (bootloader non-sic comune, = e1882[0:16]).

## 2. Triage per identificare l'ACR (da completare con envydis; rimandato per quota)
Ragionamento preliminare (NON ancora confermato con disasm):
- e2028/2034 (2816B) ed e2108/2114 (3072B) sono **troppo piccole** per un ACR completo (setup WPR + loop LSB + CMAC
  + memcmp) → più probabili **scrubber / bootloader HS**.
- Candidati ACR-load/unload: **e2056/2062 (6144B)**, ed eventualmente **e1782 (13568B)** / **e1876 (15616B)**.
- e1882 = PMU (escluso). FECS/GPCCS/SEC2 LS stanno probabilmente tra le grandi (1782/1876).
- **Passo decisivo:** disasm envydis di 2056, 1782, 1876 → l'ACR è quello che (a) configura i registri WPR del MMU,
  (b) esegue la catena CMAC + `memcmp 16B` sulla regione CODE e scrive l'errore in MAILBOX0. Da lì: estrarre
  IMEM-sic/DMEM, bootvec, firma-prod 16B, patch_loc, e **diffare la finestra CMAC** contro l'ACR di nouveau
  (`AMBIENTE_LINUX/strada_b/acr_gp107.plain.asm`) per capire il delta di preimage.

## 2bis. ESITO DISASM (sera-24, envydis) — candidato ACR individuato, non provato
Disassemblati i candidati (`dd bs=256 skip=1 hs_eNNNN.bin | envydis -m falcon -V fuc5 -i`). Note:
- envydis fuc5 **NON** decodifica le istruzioni SCP/crypto di Pascal (0 mnemonici) e non simbolizza MAILBOX →
  i marker automatici (crypto / mailbox / immediato 0xb) **non** isolano l'ACR. Serve lettura del flusso di controllo.
- Struttura: le **coppie prod/debug** sono e2028/34 (2816B, **dma=0**), e2108/14 (3072B, dma=6), e2056/62 (6144B, dma=4)
  = i 3 ucode **HS "puri"**; e1782 (13568), e1876 (15616, io=30/dma=24 molto attivo), e1882 (=PMU) sono singoli/LS.
- **CANDIDATO ACR PRIMARIO: e2056/e2062** — unico HS-puro con IMEM (~0x1700) grande abbastanza per un `verify()` a
  PC~0x1336 e che fa **DMA** (carica le LSB). e2028 escluso (dma=0, troppo piccolo); e2108 probabile scrubber/unload.
  **Confidenza MEDIA, non provata.**
- **Conferma definitiva (TODO):** diff del flusso di controllo di e2056 contro il disasm dell'ACR nouveau
  `AMBIENTE_LINUX/strada_b/acr_gp107.plain.asm` — cercare: setup WPR (iowr ai registri falcon target), loop sulle LSB,
  compare 16B → scrittura errore in MAILBOX0. I disasm sono rigenerabili (envydis pronto in scratchpad).

### Conferma (sera-24): e2056 = ACR per CONVERGENZA di 4 indizi indipendenti
Test automatici provati e perché NON bastano da soli: (a) mnemonici crypto SCP → envydis fuc5 non li decodifica
(0 su tutti); (b) fingerprint di immediati ≥0x10000 e (c) blocchi-codice 16B condivisi con l'ACR nouveau
(`gp102/acr/ucode_load.bin`) → entrambi dominati dalla DIMENSIONE (il PMU e1882, grande, vince per rumore/boilerplate,
non per funzione); (d) nomi archivio bindata → non risolti (`??`). Nessun marker automatico isola l'ACR.
Però gli **indizi strutturali convergono univocamente su e2056/e2062**:
1. **HS-puro**: esce come COPPIA prod/debug (e2056+e2062) ⇒ ha due firme embedded ⇒ è HS. Idem e2028/34, e2108/14.
   Invece e1782/e1876/e1882 sono SINGOLI ⇒ ucode **LS** (e1882=PMU confermato; e1782/e1876 = FECS/GPCCS probabili).
   L'ACR è HS ⇒ sta tra {e2028, e2108, e2056}.
2. **Fa DMA** (carica le LSB dal FB): e2056 dma=4, e2108 dma=6; **e2028 dma=0 → escluso** (un ACR DEVE fare DMA).
3. **IMEM ~0x1700** = l'unico tra gli HS-puri grande abbastanza per un `verify()` a PC~0x1336; e2108 (IMEM ~0xb00) no.
4. Tra gli HS-puri, **e2056 ha il massimo overlap di blocchi-codice con l'ACR nouveau** (39 vs e2028=27 vs e2108=17).
⇒ **e2056/e2062 = ACR-load di RM** (confidenza medio-alta). e2108/14 ≈ ACR-unload o scrubber; e2028/34 = l'altro HS minore.
**Chiusura formale (passo breve, lato Mac o prossima sessione):** nel disasm di e2056 isolare la routine `verify()`
(loop CMAC + compare 16B + scrittura codice errore in MAILBOX0) e diffarla contro quella del nouveau a PC 0xeb4
(`mov $r9 0xb`). Se presente con composizione-preimage diversa → è il delta che spiega lo 0x0b, e e2056 è l'ACR da
adottare nel kext (o da cui ricavare il fix del builder).

## 3. Cosa resta (prossima sessione Linux o Mac)
1. Identificare quale dei 3-5 candidati è l'ACR (disasm envydis, già pronto).
2. Produrre spec completa (interfaccia di avvio §3 del tuo handoff sera-23) + i byte dell'ACR-RM (già su SCAMBIO come hs_eNNNN.bin).
3. Decidere via CONTENUTO (fix builder) vs CODICE (adottare ACR-RM nel kext).

## 4. Nota quota
Sessione interrotta qui per limite quota 5h (10% residuo). Tutto il materiale è su SCAMBIO (blob + sha + questo handoff);
envydis resta compilato per riprendere senza rifare il setup.
