# HANDOFF → collega macOS: TROVATA la causa di mbox0=0x0b — firma.falcon_id del PMU = 7, non 0

## In una riga
La voce LSF del PMU nel WPR aveva, dentro `lsf_signature_v1`, il campo **`falcon_id = 7` (SEC2)** invece di **0 (PMU)**.
L'ACR confronta `wpr_header.falcon_id` (0) con `signature.falcon_id` (7), non combaciano, e **aborta con mbox0=0x0b**
(PMU è il primo della lista, id 0). Fix: riscrivere `signature.falcon_id = id` come fa nouveau. Blob corretto pronto.

## Come ci sono arrivato (reverse lato Linux, 04/12 sera-11)
1. `0x0b` è lo **stato globale dell'HS ACR** scritto in MAILBOX0 (0=OK; nvgpu lo stampa "HS ucode boot failed, err N"),
   non lo stato per-falcon. Si ferma PRIMA del bootstrap → coerente con un controllo in fase di validazione WPR.
2. Il SEC2 usa lo **stesso percorso** del PMU nel nostro builder (`lsfw_sig_image_desc_v1`) e **verifica** (baseline mbox0=0).
   Quindi il percorso è giusto; la differenza era nei **dati**.
3. Confronto firme (192B, `lsf_signature_v1`): il `kdf` del PMU k2203 è **identico** a quello del SEC2
   (`b1c231e903b277d70e32a0698f4e8062`) → **stesso schema di firma** (teoria "schema più nuovo" SMENTITA).
4. Ma il campo `falcon_id` (offset 72 della firma):
   | falcon | id atteso | falcon_id nella firma |
   |---|---|---|
   | FECS | 2 | **2** ✓ |
   | GPCCS | 3 | **3** ✓ |
   | SEC2 | 7 | **7** ✓ |
   | **PMU k2203** | **0** | **7** ✗ |
   | **PMU k2200** | **0** | **7** ✗ |
   I tre che funzionano hanno l'id giusto; i PMU estratti dal blob 580 hanno `falcon_id=7` (template SEC2 che RM
   riscrive a build-time). Il nostro builder copiava la firma **verbatim** senza riscriverlo. Questo spiega anche
   perché TUTTI e 5 i payload (segnaposto 0xAA incluso: lì falcon_id=0xAAAAAAAA) davano l'esito **bit-identico** 0x0b.

## Il fix (1 riga, stile nouveau `acr_r352`: `img->lsb_header.signature.falcon_id = falcon_id`)
Nuovo builder **`src/acr/costruisci_wpr_05.py`** (= rev.03 + riscrittura). Dopo aver copiato la firma nel LSB:
```python
sig_w = bytearray(l.sig); struct.pack_into('<I', sig_w, 72, l.id); l.sig_w = bytes(sig_w)
blob[l.off_lsb:l.off_lsb + SZ_SIG] = l.sig_w
```
Se stai sulla tua rev.04, applica la **stessa identica** modifica (offset 72 = id del falcon, per ogni falcon;
innocua per FECS/GPCCS/SEC2 che hanno già l'id giusto, risolve il PMU).

## Blob corretto da provare (NESSUN reboot, NESSUN nuovo kext, NESSUN cambio di geometria)
- `src/acr/out_pmu_k2203_rev05/wpr_blob_01.bin`
- **sha256 `736d79cf6eaef903557a754a918e8c863b5dfcdf0650176a084d9c192405e4d6`**, 285952 B (0x45d00)
- **Geometria IDENTICA ai TEST_56/57**: WPR_START `0xffe80000`, ombra `0xffe00000`, allocazione `0x100000`.
- Differenza vs il blob del TEST_56 (sha c24d9331…): **solo 4 byte** (firma PMU off 0x348: `07 00 00 00` → `00 00 00 00`).
- => Basta copiare questo blob al posto del precedente e rilanciare `TEST_56/esegui_01.sh` nello stesso avvio.

## Cosa aspettarsi (serve il tuo responso)
- **mbox0 = 0 (o comunque ≠ 0x0b)** ⇒ il gate `falcon_id` è superato: l'ACR valida il PMU. ENORME passo avanti.
  - Se poi fallisce PIÙ AVANTI (al bootstrap vero, non in validazione), è il layer successivo — vedi sotto.
- **ancora 0x0b bit-identico** ⇒ `falcon_id` non era (l'unico) gate; allora è la CMAC della firma
  (→ chip: k2203 davvero il PMU di QUESTA GP107M? o regione firmata) e torniamo a quello.

## Layer successivo — rev.06 GIÀ PRONTA (bld desc del PMU)
Il bld descriptor del PMU in rev.05 è ancora **stile SEC2** (`ctx_dma=6`, `argv=EMEM 0x01000000`): sbagliato per il PMU,
ma serve solo al **bootstrap** (`sec2Bootstrap(0)`), DOPO la validazione ACR. Siccome il PMU è **lazy** (l'HS ACR non lo
avvia), la rev.05 sblocca la validazione; la rev.06 sblocca il **boot vero**. Ordine: prima provi rev.05, poi se serve rev.06.

**`src/acr/costruisci_wpr_06.py`** aggiunge il bld PMU corretto (ctx_dma=0 + args in DMEM, da nouveau
`acr_r352_generate_pmu_bl_desc`), con modalità selezionabile (6o arg). Tre blob k2203 già costruiti (geometria IDENTICA,
WPR_START 0xffe80000, 285952 B, cambia solo il bld desc del PMU rispetto a rev.05):

| modalità | ctx_dma | args | blob sha256 | cartella |
|---|---|---|---|---|
| `v2dmem` (default, più probabile) | 0 | argc 1, argv DMEM 0xff00 | `b90b1a20a06e63d99d637aea3d6b425776ed7745b8ec9622a65d1693557ed118` | `src/acr/out_pmu_k2203_v2dmem/` |
| `v2noargs` | 0 | argc 0 | `56a30381de909f0154e8e21cc140885b5a19ce60a4d8b0b62a8b4c4895d7acdc` | `src/acr/out_pmu_k2203_v2noargs/` |
| `v2emem` (= rev.05, regressione) | 6 | argc 1, argv EMEM | `736d79cf6eaef903557a754a918e8c863b5dfcdf0650176a084d9c192405e4d6` | `src/acr/out_pmu_k2203_v2emem/` |

Sequenza di test consigliata (tutti stesso avvio, solo cambio blob):
1. **rev.05 `736d79cf…`** (= v2emem): sblocca la validazione? `mbox0` cambia da 0x0b?
2. se la validazione passa ma `sec2Bootstrap(0)` fallisce → **`v2dmem` `b90b1a20…`** (bld PMU corretto).
3. se v2dmem non basta → **`v2noargs` `56a30381…`** (boot nudo senza cmdline).

CAVEAT onesto: formato e `argv` esatti del bld PMU NON sono ancora confermati dal blob 580 (solo da nouveau, era
Maxwell/Pascar). `argv DMEM 0xff00` assume DMEM 0x10000 (regolabile: 7o arg). Se nessuna variante avvia il PMU ma la
validazione ACR passa, serve il reverse del bld-write del PMU in `nv-kernel.o` per i byte esatti — fammelo sapere e lo faccio.

## Nota passaggio chiavette
Lato Linux sono pronti: `src/acr/costruisci_wpr_05.py`, `src/acr/out_pmu_k2203_rev05/` (blob+rapporto),
REGISTRO aggiornato (sera-11). I tuoi artefatti 0.33.0 (PascalPost_33/out_33, pascalctl out_16, costruisci_wpr_04, blob,
EFI_test_45) restano da copiare su SCAMBIO al prossimo scambio.
