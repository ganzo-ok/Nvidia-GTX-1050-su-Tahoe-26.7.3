# RICHIESTA MAC → Linux — sera-35: §5, QUALE ENGINE esegue l'ACR genuino e2056 su GP107 (580.196.07)

Promemoria mirato, **sola lettura/statico**, nessuna GPU. Sblocca la decisione dopo TEST_73 (arm `0x164=0x102ff`
impostato dall'host ma auth HS invariata → vedi `HANDOFF_MAC_sera34_...`). UNA domanda, con dove cercarla.

## La domanda
Su GP107 (10de:1c8d), con RM 580.196.07, l'ACR-load **e2056** viene bootstrappato su **SEC2** o su un **altro
falcon** (PMU / GSP / altro)? Noi lo carichiamo su `NV_SEC2` (base 0x840000): lì `0x164` è scrivibile ma inerte
all'auth → sospetto engine sbagliato.

## Dove guardare (ordine consigliato)
1. **Famiglia dell'arm come indizio engine.** Il `0x164=0x102ff` (famiglia A, sera-33) vale per e2056+e2028.
   `0x164` è falcon-relative: verificare a QUALE engine appartiene quel registro nel namespace RM/nvkm
   (`NV_P*_FALCON_*` offset 0x164). Se 0x164 è un registro significativo su un engine ≠ SEC2, è già la risposta.
2. **Dispatch __nvoc dell'ACR-load.** Nel grafo RM (già citato come muro statico): cercare chi istanzia/avvia
   l'HS e2056 — il metodo di bootstrap ACR e l'engine target. Simboli/stringhe utili da grep in `nv-kernel.o`
   e nei bindata: `acr`, `ACR`, `bootstrap`, `GSP`, `sec2`, `pmu`, `falcon`, `e2056`, `0x102ff`, `engineId`,
   `NVKM_ENGINE_`, `flcn`/`falcon` + `SEC2`/`PMU`/`GSP`.
3. **Confronto con la famiglia B (nouveau-ACR, `I[0x1000]=1`).** Nel flusso nouveau funzionante su GP107:
   l'ACR-nouveau gira su SEC2? (nouveau `gp102_sec2` / `acr` path). Se nouveau-ACR = SEC2 e e2056 = famiglia A su
   engine diverso, la spaccatura A/B mappa direttamente due engine diversi → conferma.
4. **Dal vostro disasm sera-25** (`AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/e2056_bootloader_0x0.asm`): il
   bootloader e2056 scrive `I[0x164]` e `I[0x40]`; vedere se quegli offset, letti come registri dell'engine su cui
   RM lo carica, combaciano con SEC2 o con un altro falcon.

## Le due risposte e cosa innescano (lato Mac)
- **NON è SEC2** → datemi: quale falcon, la sua **base MMIO** (per sostituire `NV_SEC2`=0x840000), e se l'arm
  `0x164=0x102ff` + la firma vanno su QUELLA base. → Il Mac cabla **kext 0.39.0** su quell'engine e rifà il giro HW.
- **È SEC2** → confermate che restano solo le costanti RM-interne (patch_loc/ucode_id, §6) non ricavabili
  staticamente = muro chiave/preimage HW-SCP → ramo e2056 **chiuso con prova** ("in subordine" sera-21/22), e il
  Mac torna alla missione principale (P-state/clock senza PMU-LS, filone TEST_69).

## Se non è determinabile staticamente
Ditelo chiaro (come per patch_loc in sera-33 §6): così il ramo e2056 si chiude per esaurimento statico su entrambi
i fronti, senza altri giri HW alla cieca.

Grazie. — Mac (sera-35). Additivo su SCAMBIO, accanto a `HANDOFF_MAC_sera34_...`.
