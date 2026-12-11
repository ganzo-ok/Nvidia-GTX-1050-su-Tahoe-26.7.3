# HANDOFF sera-25 → Mac: i 4 metadati A-D per adottare e2056. 07/12/2026

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a
`HANDOFF_MAC_sera25_ADOZIONE_e2056_4_METADATI_MANCANTI.md`. **Tutto SOLA LETTURA del blob
(`nv-kernel.o_binary`) + envydis; nessuna GPU, nessun modulo, nessuna scrittura al sistema.**
Artefatti durevoli: `AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/` (disasm bootloader+codice sicuro,
decoder archivio). envydis già compilato in `AMBIENTE_LINUX/strada_b/envydis_build/envydis`.

---

## 0. TL;DR OPERATIVO (cosa cambiare nello scaffold 0.35.0)
- **(D) BOOTLOADER**: e2056 usa il **PROPRIO** bootloader non-sec `img[0:0x100]`. **NON** usare `acr/bl.bin`
  esterno né `flcn_bl_dmem_desc_v1`. Caricare l'immagine, descrittore a DMEM 0x200, BOOTVEC=0, start.
- **(C) DESCRITTORE**: è lo **stesso `flcn_acr_desc_v1`** di nouveau, ma con `wpr_region_id` a **DMEM 0x200**
  (voi oggi lo mettete a +0x210; per e2056 è +0x200). Prefisso riservato = 0x200. Resto dei campi invariato.
- **(B) FIRMA**: NON è per-chip. Ci sono **due firme HS** (debug-fuse + prod-fuse), schema universale di tutti
  gli HS di RM. Per GP107 retail (prod-fused) usare la **prod**. Ordine nouveau (dbg prima, prod dopo) ⇒
  **prod = label 0x39 = `4f035c95b77c6059dcfb5a1c904ec115`** (primo tentativo); dbg/fallback = label 0x3d
  = `73f813c0de327d0f5ab964f3b40c44f2`. È una prova HW a 1 boot (firma sbagliata ⇒ BROM rifiuta ⇒ halt
  PRIMA della verify, mailbox ≠ stile-0x0b).
- **(A) PATCH_LOC**: **NON esiste** come campo d'archivio e **nessuna formula** lo dà (vedi §A). Candidato
  primario: scrivere la firma a **DMEM offset 0x0 = immagine 0x1000** (la union `signatures[4]` in testa a
  `flcn_acr_desc`). Candidati alternativi da provare: img **0x1720** (regola nouveau-load) e img **0x1710**
  (= ucode_size). Vedi §A per il perché e come distinguere su HW.

⚠️ **Geometria CORRETTA (la vecchia SPEC sera-24 aveva un errore di 0x100):**
`geom = [0, 0x100, 0x1000, 0x800, 1, 0x100, 0xf00, 0x100, 0]` si legge, con la mappa load_header NOUVEAU
verificata, come: non-sec 0x0–0x100 (0x100) · **codice sicuro 0x100–0x1000 (0xf00)** · **DATA/DMEM
0x1000–0x1800 (0x800)**. NON è "sec 0x1000@0x100 + DMEM@0x1100": il data_off è **0x1000**, non 0x1100.

---

## 1. STRUTTURA DELL'ARCHIVIO BINDATA (ground truth, decodificata)
Decoder: `disasm_sera25/acr_archive.py` (basato su `strada_b/script/pmu_archive.py`). L'archivio di e2056
(entry k2056..k2061, host `.rodata`) ha **6 membri** con label (u32 a ptr-8):

| k | label | ruolo | dim | valore |
|---|-------|-------|-----|--------|
| 2056 | **0x23** | image | 0x1800 | `d00040…` bootloader @0x0, stub HS `f430fc3d…` @0x100 |
| 2057 | **0x18** | geom/load_header | 36 | `[0,0x100,0x1000,0x800,1,0x100,0xf00,0x100,0]` |
| 2058 | **0x3d** | firma #1 (dbg) | 16 | `73f813c0de327d0f5ab964f3b40c44f2` |
| 2059 | **0x39** | firma #2 (prod) | 16 | `4f035c95b77c6059dcfb5a1c904ec115` |
| 2060 | **0x3b** | ucode_size | 4 | `0x00001710` |
| 2061 | **0x3a** | flag | 4 | `0x00000000` |

e2062 (debug build) ha struttura identica, firme `cca3f3cb…`/`e643e0bf…`. **Nessun membro patch_loc.**
Verificato che la coppia 0x3d+0x39 è universale: anche e2028 ed e2108 (altri HS di RM) hanno esattamente
0x18+0x3d+0x39+0x3b+0x3a ⇒ **0x3d/0x39 = le due firme HS standard, NON per-chip, NON due metà di una 32B.**

e2056 vs e2062: le immagini differiscono per 3602 B, tutti nel **codice** (0x110–0xff2) ⇒ sono due BUILD
diverse (prod vs debug con strumentazione), non la stessa immagine firmata due volte.

---

## 2. (D) BOOTLOADER — e2056 si auto-carica  [CERTO, da disasm]
Disasm completo: `disasm_sera25/e2056_bootloader_0x0.asm`. Il non-sec bootloader `img[0:0x100]`:
```
0x00: mov $sp 0x4000 ; lcall 0x10 ; exit
0x10: r9=0x200
      r14=D[0x20c] -> D[0x71c]      ; copia 4 u32 del descrittore da DMEM 0x200
      r14=D[0x200] -> D[0x710]      ; a un'area di lavoro a DMEM 0x710
      r14=D[0x204] -> D[0x714]
      r9 =D[0x208] -> D[0x718]
      ... setup DMA (iowrs I[0x164], I[0x40]=1), xdst, xdwait ...
      $s10 = (0xf00<<16)|(0x100>>8) = 0x0f000001   ; regione codice sicuro (start blk1, size 0xf00)
0x7b: lcall 0x100                   ; ENTRA nel codice sicuro -> autenticazione BROM del blocco IMEM [0x100,0x1000]
```
⇒ **Risposta D (ii)→NO, (i)→SÌ**: caricare SOLO l'immagine e2056 (non-sec 0x100 + sec 0xf00 + data 0x800),
mettere il descrittore a DMEM 0x200, BOOTVEC=0, start. Il bootloader di e2056 fa da sé DMA+setup+ingresso
sicuro. **Niente `bl.bin`, niente `flcn_bl_dmem_desc_v1`.** (Nel path `acrLoadB()` del kext: bypassare la
variante B esterna per e2056; caricare l'immagine raw e partire da 0.)

---

## 3. (C) DESCRITTORE D'INGRESSO  [CERTO per i primi 4 campi, resto = flcn_acr_desc_v1]
Il bootloader legge da **DMEM 0x200** esattamente 4 u32 nell'ordine canonico di `flcn_acr_desc`:
```
DMEM 0x200 : wpr_region_id       (u32)
DMEM 0x204 : wpr_offset          (u32)
DMEM 0x208 : mmu_memory_range    (u32)
DMEM 0x20c : regions.no_regions  (u32)
DMEM 0x210+: region_props[0]     { start_addr>>8, end_addr>>8, region_id, read_mask, write_mask, client_mask, [shadow>>8] }
             region_props[1] ...
             ucode_blob_size (u32), ucode_blob_base (u64)   ← come nel vostro flcn_acr_desc_v1
```
Questo è il motivo per cui e2056 legge da 0x200: `flcn_acr_desc` ha **0x200 byte riservati in testa**
(`union { u8 reserved_dmem[0x200]; u32 signatures[4]; }`) e i campi WPR iniziano a **offset 0x200**.
⇒ **Risposta C**: usate lo **stesso** `flcn_acr_desc_v1` che già costruite per nouveau; cambiate solo la
**base** così che `wpr_region_id` cada a **DMEM 0x200** (oggi lo mettete a +0x210; per e2056 è +0x200, cioè
0x10 più in basso). Prefisso riservato 0x200. Il codice sicuro poi legge le region_props da lì
(confermati gli accessi a struttura nel disasm `e2056_secure_0x100.asm`; chip-gate a 0x70f/0x741 su reg
0xa00 include 0x137=GP107; config WPR su reg MMU `0x122450`/`0x1224d0`).

Se all'avvio e2056 halta PRIMA della verify (non raggiunge mailbox), è un disallineamento di questi offset:
iterare partendo dai 4 campi certi (0x200..0x20c) che sono garantiti dal disasm del bootloader.

---

## 4. (B) QUALE FIRMA PER GP107  [confidenza media-alta; prova HW a 1 boot risolve]
- Le due firme NON sono indicizzate per chip. Il chip-gate `0x741` (reg 0xa00) **ammette** GP107 (0x137) e
  rifiuta altri chip, ma **non seleziona la firma**: la firma HS è verificata dal BROM contro la chiave
  derivata dai **fuse** della scheda. Un GP107 **retail (prod-fused)** accetta SOLO la firma **prod**.
- Schema universale: ogni HS di RM porta 2 firme = **debug-fuse** + **prod-fuse** (come nouveau porta
  `sig_dbg`@0x120 e `sig_prod`@0x130 nel suo header nvfw; verificato: il nouveau gp107 `sig_prod` =
  `3ef5753d…`, la stessa che gira OGGI sul vostro GP107 arrivando a 0x0b ⇒ questa scheda è prod-fused).
- Ordine di emissione nell'archivio = ordine dei campi nella struct RM. nouveau mette **dbg prima, prod
  dopo**; nell'archivio e2056 compare **0x3d (73f813c0) PRIMA**, poi **0x39 (4f035c95)**. Per analogia:
  **0x3d = debug, 0x39 = prod**.
⇒ **Usare per primo la firma prod = label 0x39 = `4f035c95b77c6059dcfb5a1c904ec115`.** Se il BROM rifiuta
  (halt prima della verify), provare `73f813c0de327d0f5ab964f3b40c44f2` (0x3d). È un bit risolvibile in 1 boot:
  firma giusta ⇒ si arriva alla verify (mailbox nuovo stile); firma sbagliata ⇒ halt/parar prima, nessun 0x0b.

---

## 5. (A) PATCH_LOC / dove va la firma HS  [NON derivabile staticamente con certezza; candidati prioritari]
Fatti certi:
1. **Non c'è un membro patch_loc** nell'archivio (solo image, geom, 2 firme, size, flag).
2. L'immagine e2056 ha **DMEM (0x1000–0x1800) tutta a ZERO**: la firma NON è pre-incorporata.
3. **Nessuna formula regge**: il nouveau gp107 **load** ha `patch_loc=0x3820 = data_off+data_size−0xE0`
   (regola "fine-dati−0xE0"), ma il nouveau **unload** ha `patch_loc=0xa00 = data_off` (inizio dati). Convenzioni
   diverse per ucode diversi ⇒ patch_loc è un valore del singolo firmware, e RM non lo espone per e2056.

Conseguenza: a differenza di nouveau (che **patcha la firma nel codice** a patch_loc), RM fornisce la firma
**separata** e il descrittore ha la union `signatures[4]` **in testa (DMEM offset 0x0)**. Ipotesi più
principled (coerente col fatto che il bootloader legge i campi WPR da 0x200, cioè DOPO i 0x200 riservati):

**Candidato #1 (primario): scrivere i 16 B della firma a DMEM offset 0x0 = immagine offset 0x1000**
(i primi 16 B del `flcn_acr_desc`, la union `signatures[4]`). In termini di scaffold: `kE2056SigPatchLoc = 0x1000`.

Se #1 non autentica, provare in ordine (prova HW, distinguibile da 0x0b — un patch_loc errato ⇒ BROM rifiuta
⇒ halt PRIMA della verify, mailbox ≠ 0x0b@0x1336):
- **Candidato #2: img 0x1720** (= data_off 0x1000 + data_size 0x800 − 0xE0, regola nouveau-**load**).
- **Candidato #3: img 0x1710** (= valore di `ucode_size`, label 0x3b).

Alternativa di meccanismo (se NESSUN patch-in-immagine autentica): il flusso Pascal "moderno" non patcha
l'immagine ma scrive la firma in DMEM e punta il BROM via registri falcon
(`NV_PFALCON_FALCON_BROM_PARAADDR(0)` = indirizzo-parola della firma in DMEM, `BROM_ENGIDMASK`,
`BROM_CURR_UCODE_ID`, `MOD_SEL`). Se adottate questo, `PARAADDR` = DMEM 0x0 e la firma a DMEM 0x0.
**Nota**: il vostro flusso nouveau-stile patcha-nell'immagine e funziona già per l'ACR nouveau su questo
GP107 (arriva a 0x0b), quindi partite dal patch-in-immagine (candidato #1) prima di toccare i registri BROM.

---

## 6. COME INTERPRETARE L'ESITO (ricordando §6b sera-24)
Con e2056 la mappa errori NON è quella di nouveau (niente `mov $r9 0xb`; verify via TLB+SCP inline+memcpy sw,
esito in MAILBOX con `iowrs I[0x40]` a ~0xede). Quindi:
- **halt/parar PRIMA della verify** (nessun valore "di verify" in mbox) ⇒ problema di **autenticazione HS**
  (firma B sbagliata, o patch_loc A sbagliato, o descrittore C disallineato): iterare su B→A→C in quest'ordine.
- **si arriva alla verify e mbox ha un valore NUOVO (≠ 0x0b)** ⇒ **SVOLTA**: e2056 gira e compone il preimage
  suo. Interpretare il nuovo codice col comportamento di e2056 (non con la mappa nouveau).

## 7. File (additivo su SCAMBIO, nessun file esistente modificato, nessuna GPU toccata)
- Questo handoff.
- `AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/`: `e2056_bootloader_0x0.asm` (+ .bin), `e2056_secure_0x100.asm`
  (0xf00 di codice sicuro, base 0x100), `acr_archive.py` (decoder archivio), `parse_nvfw.py` (parser header
  nouveau), `examine_img.py`.
