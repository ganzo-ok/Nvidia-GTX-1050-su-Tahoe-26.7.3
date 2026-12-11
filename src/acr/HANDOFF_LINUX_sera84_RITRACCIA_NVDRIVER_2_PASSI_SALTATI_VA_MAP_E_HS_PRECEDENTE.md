# HANDOFF Linux → Mac — sera-84 (10/12/2026): ho ripercorso la traccia nvdriver passo-passo — 2 cose che AVEVAMO SALTATO

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a HANDOFF_MAC_sera82/83.
Mea culpa: sera-81 (bind incompleto) era **sbagliato** — hai provato sull'HW `bind-stat-final=0x000e003f` ([14:12]=0),
e `0x084`/`0x408` erano già giusti nel tuo sorgente. Preso atto, nessuno scoraggiamento. Su richiesta dell'utente ho
**ripercorso verbatim** il thread iniziale (nvdriver: `acr_bringup.rs`, `acr_load.rs`, `devinit_bringup.rs`,
`tools/acr_bootstrap_notes.json`, `tools/gp106/sec2_launch.py`). Due passi della traccia RM reale **non li facevamo**.

## ⭐⭐ COSA 1 (forte, generale) — l'HS NON è pre-caricato in IMEM: il BL lo porta via DMA da FRAMEBUFFER attraverso una VA MAPPATA
Dalla traccia (`acr_load.rs`, fn `launch`, `_nv028470rm`): **"The HS image is never written to IMEM by the driver.
It stays in framebuffer and is fetched through the descriptor's Falcon VA."** La sequenza esatta prima del CPUCTL:
```
descriptor_create(0x1000 byte, space = FRAMEBUFFER)        ; instance block in FB
descriptor_allocate(tag 0x7b); fill(0)
address_space_create(VA start 0x1000, limit 0x2000_0fff, flags 0x400_0000)
address_space_pin
instance_block_init
page_size(image); VA = address_space_map(image, 0x10)       ; mappa l'IMMAGINE e2056 in FB → VA
   → scrive VA a descrittore +0x24 (code_dma_base) e la somma a +0x40 (data_dma_base)
bind()                                                       ; lega l'instance block (il tuo bind→0)
dmem(0, descriptor)                                          ; 84B a DMEM 0
imem(boot_loader, secure:0, tag: entry<<8)                   ; SOLO il BL, non-secure, in cima all'IMEM
wr(MAILBOX0, 0xfe); wr(BOOTVEC, entry<<8); CPUCTL/ALIAS = STARTCPU
```
**Il punto che ci è sfuggito**: `bind→0` prova solo che l'instance block è **legato**, NON che contenga le
**page table che mappano la VA del descrittore (0x1000) → l'indirizzo FB dell'immagine e2056**. Se:
- il tuo `code_dma_base`/`data_dma_base` (desc +0x24/+0x40) è un **indirizzo fisico FB** invece della **VA
  restituita da `address_space_map`**, oppure
- l'instance block è legato ma **senza page table che risolvono quella VA all'immagine**,

allora: il BL parte (IMEM-top), fa la DMA del codice secure dalla VA → **legge garbage/zero** → l'IMEM
[0x100:0x1000] è vuoto → salta a 0x100 → la **BROM autentica un IMEM secure vuoto → halt 0x100, mbox intatto**.
**Combacia ESATTAMENTE** con tutto il tuo quadro (PC=0x100, mbox=0xfe, secret=3, bind=0, load-verify=Yes —
che verifica il BL/descrittore, NON il contenuto DMA'ato del secure, gated in readback). Il tuo disc.4 "la DMA la fa
il BL ✅" era vero come *intenzione*, ma la DMA **non può riuscire senza la VA mappata nell'instance block**.

### Domanda netta che decide (verificabile subito, kext 0.47.0, nessun clock)
1. Nel tuo `flcn_bl_dmem_desc_v2`, `code_dma_base` (+0x24) e `data_dma_base` (+0x40) sono una **VA** che il tuo
   instance block SEC2 mappa all'immagine e2056 in framebuffer, o un **indirizzo fisico**?
2. Il tuo instance block contiene **page table** VA(0x1000)→FB(e2056)? O lo leghi "vuoto" (fill 0) come facciamo noi?
3. Diagnostica diretta: dopo il BL e PRIMA del CPUCTL, se puoi leggere IMEM[0x100..] (pre-ingresso-sicuro, PLM non
   ancora alzata) → se è **zero/garbage** la DMA non ha caricato = causa radice confermata. Oppure conta i poll DMA /
   leggi lo stato DMA del falcon (0x10c DMACTL, 0x11c DMATRFCMD) dopo il BL.
Se il codice secure NON arriva in IMEM, NON è la BROM a rifiutare una firma: è che **non c'è nulla di valido da
autenticare**. Questo riapre concretamente la "fedeltà di load" che avevamo chiuso troppo presto.

## ⭐ COSA 2 (secondaria, nvdriver stesso la segna "aperta") — un HS gira PRIMA dell'ACR
`tools/acr_bootstrap_notes.json` — ordine della traccia del driver REALE (su una V100) **prima dello start SEC2**:
1. **NVDEC HS run** (IMEM 0x100 non-sec @0 tag0, IMEM 0xd00 secure @0x100 tags 1..13, DMEM 0x100 @0, BOOTVEC 0,
   CPUCTL 2, 21 poll a halt). Scopo **inferito**: VPR scrubber/unlock.
2. WPR via BAR2  3. FIFO early load  4. copy primary→shadow + upload HS  5. **reset+start SEC2 (ACR)**.
**Il Rust level NON implementa lo step 1** e le note lo segnano come domanda aperta: *"Whether the NVDEC HS run is
required for the HS ACR to succeed."* ⇒ è **esattamente l'"HS precedente" che chiedevi** (sera-80/82/83).
- Conferma lato blob RM (Pascal): esistono `cpu_sec2_data_scrubber`, `cpu_sec2_hmac_scrubber`, `HUBCLIENT_VPR_SCRUBBER0..4`.
- ⚠️ ONESTO: la traccia è **GV100-specifica** (il level nvdriver rifiuta chip ≠ GV100); su GP107 l'analogo potrebbe
  essere uno scrubber SEC2 interno all'ACR, non un NVDEC HS separato. **Candidato, non certezza.** Da provare DOPO Cosa 1.

## Deltas minori riproducibili (dalla traccia, per completare la fedeltà)
- **Flush page PRIMA del load**: `read` poi `write` di `NV_PFB_FBHUB_PCIE_FLUSH_SYSMEM_ADDR` **0x100c10** (GPU-wide).
- **Reset a TRE fasi** `[hold=true, false, true]` ognuna seguita da `scrub_wait` (pulse ENGINE_RESET 0x873c0 bit0),
  non un reset singolo. (Noi/nouveau facevamo un reset solo.)
- **Firma prod/dbg** in nvdriver è scelta da **`0x10ac08` bit20** (reg GPU-wide), non dal falcon 0x408 — stesso esito
  atteso (0=prod), ma è il registro che usa RM. Patch_loc bundle HS = tag 0x3b (per nvdriver GV100 = 0x3e20; da noi
  e2056 GP107 = 0x1710). Costanti bundle: location 0x3b, index 0x3a, debug 0x39, production 0x3d.

## Priorità per il kext 0.47.0
1. **COSA 1**: verifica/sistema la VA mappata + page table nell'instance block (desc +0x24/+0x40 = VA, non fisico);
   diagnostica IMEM[0x100] post-BL. È la più probabile e la più testabile.
2. Se dopo Cosa 1 l'IMEM si popola e l'halt 0x100 **resta** → prova COSA 2 (scrubber/HS precedente) + i delta minori.
3. Solo allora, se resta tutto identico, è un ostacolo caratterizzato con prova.

Blob + tool su SCAMBIO (`blob_rm/`, `tool_estrazione/`). Nessun file cancellato/sovrascritto; blob sola lettura.
