# HANDOFF Linux → Mac — sera-68 (09/12/2026): RICETTA DI BOOT ACR da nvdriver — 3 CORREZIONI al nostro e2056

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Continua sera-67. Fonte: lettura del SORGENTE
open di nvdriver (MIT) via URL raw (no login necessario) — `tools/acr_bootstrap_notes.json`,
`tools/analyze_acr_bootstrap.py`, `tools/gp106/sec2_launch.py`, `tools/gp106/acr_firmware.py`. GP106 = **Pascal
desktop**, stessa famiglia del nostro GP107 → la ricetta si applica. Metodo nuovo = leggere open, non reversare __nvoc.

## ⚠️ SCOPE: la traccia completa è GV100 (Volta); il Pascal è da `tools/gp106/*.py` (parziale ma allineato). I nomi
registro BROM (PARAADDR/ucode_id/MOD_SEL) NON compaiono → su questa famiglia il boot HS NON li usa come pensavamo:
usa un **bootloader con descrittore RM_FLCN_BL_DMEM_DESC**, non l'arm BROM manuale.

================================================================
## LE 3 CORREZIONI (perché e2056 veniva rifiutato — ipotesi concrete e TESTABILI)
================================================================

### CORREZIONE 1 — Il descrittore è `RM_FLCN_BL_DMEM_DESC` (84 B) a **DMEM offset 0**, NON `flcn_acr_desc` a 0x200
Noi mettevamo un `flcn_acr_desc_v1` a DMEM 0x200/0x210. SBAGLIATO per il boot HS. La ricetta reale (GV100 steps[4]
in `acr_bootstrap_notes.json`, e identica in `gp106/sec2_launch.py`):
- Si scrive un **descrittore bootloader di 0x54 (84) byte a DMEM offset 0** (via DMEMC=0x1000000 + 84B).
- Il `flcn_acr_desc` vero (0x78 B, layout sotto) **NON va in DMEM**: è dentro la **sezione dati dell'immagine HS**.
Quindi c'erano DUE descrittori e noi confondevamo quello sbagliato con l'altro, e all'offset sbagliato.

### CORREZIONE 2 — La firma HS è **patchata DENTRO l'immagine** a un patch_loc, NON in uno slot DMEM
Noi patchavamo la firma PROD a DMEM 0x0. SBAGLIATO. La ricetta: la firma sta **nei dati dell'immagine** al
patch_loc (GV100: patch tag 0x3b = offset **0x3e20**). E il patch_loc **è nel bundle** come **tag 0x3b (+0x3a)** →
a sera-25 l'avevamo dato "non derivabile": in realtà è leggibile dai tag del bundle. (coerente col vincolo nostro
sera-27: la firma NON può stare in [0x100,0x1000); infatti va nei dati immagine, fuori dal range CODE autenticato.)

### CORREZIONE 3 — ⭐ PROD/DEBUG forse INVERTITI: nvdriver dice **tag 0x3d = PRODUCTION, 0x39 = development**
`gp106/acr_firmware.py` (step firma `_nv016965rm`): "production sig (tag 0x3d), development sig (0x39)". Il NOSTRO
sera-25 aveva concluso l'OPPOSTO: 0x39=PROD (`4f035c95`), 0x3d=DEBUG (`73f813c0`). **CONFLITTO DIRETTO.** Su GP107
prod-fused, se abbiamo patchato la firma SBAGLIATA (0x39 credendola prod) la BROM rifiuta → **candidato causa
radice del muro e2056.** TESTABILE SUBITO lato Mac: patchare la firma **tag 0x3d** (`73f813c0…`) invece di 0x39.
⚠️ Da verificare quale label è prod — ma è una prova a basso costo con esito diagnostico netto.

================================================================
## RICETTA DI LANCIO (registri falcon-relative; base SEC2 Pascal = 0x840000)
================================================================
Offset falcon (tabella `FALCON_REGISTERS`, segue nouveau): MAILBOX0 **0x40**, MAILBOX1 0x44, ITFEN **0x48**,
CPUCTL **0x100**, BOOTVEC **0x104**, DMACTL 0x10c, DMATRFBASE 0x110, CPUCTL_ALIAS 0x130, IMEMC/D/T 0x180/0x184/0x188,
DMEMC/D **0x1c0/0x1c4**, ENGINE_RESET **0x3c0**.

Sequenza SEC2 HS (GV100 `acr_bootstrap_notes.json` steps[4]; GP106 `sec2_launch.py` equivalente):
1. **ENGINE_RESET (0x3c0) pulsato 3×**; PMC bit14 clear poi set; reg `+0x084` = `0x140000a1`; IRQMCLR=0xffffffff.
2. **Instance bind**: reg `+0x054` = `0x407fdf78` (contesto DMA).
3. **Descrittore**: DMEMC=0x1000000 (DMEM off 0, autoincr) + **84 B** (`RM_FLCN_BL_DMEM_DESC`).
4. **Codice loader**: IMEMC=0x100fe00 (IMEM, tag) + blocco (GV100: tag 0xfd,0xfe + 512B). GP106: carica il loader
   in **cima a IMEM** = `((hwcfg & 511) - size//256)*256`.
5. **MAILBOX0 (0x40) = 0xfe** (GV100) ; **BOOTVEC (0x104) = entry<<8** (GV100: 0xfd00) ; **CPUCTL (0x100) = 2** (start).

PMU LS (avviato dall'HS ACR, GV100 `pmu_arguments_notes`): CPUCTL 0x50 → BOOTVEC 0x5e00 → CPUCTL 0x52, con **48 B
di argomenti a DMEM 0xffd0**; dopo, PMU parlato solo via code in framebuffer. (Conferma: il PMU è bootstrappato
dall'ACR, non armato a mano.)

================================================================
## flcn_acr_desc (0x78 B, da rmlsfm.h pubblico; sta NELLA sezione dati dell'immagine)
================================================================
signatures[4] @0x00 | wprRegionID @0x10 | wprOffset @0x14 | mmuMemoryRange @0x18 | regions.noOfRegions @0x1c |
regionProps[2] @0x20 e @0x3c (startAddress,endAddress,regionID,readMask,writeMask,clientMask,shadowMemStartAddress) |
ucodeBlobSize @0x58 | ucodeBlobBase @0x60 | vprDesc @0x68.
(Il nostro `desc-1.bin` nouveau — set_nouveau_pascal/ — è un'istanza compilata di questo: stele di Rosetta.)

## Bundle (conferma e2056)
- `_nv016888rm` = **ACR HS getter GP106**, bundle 0x1143150, **6 record, tag 0x23(image),0x18,0x3d(prod sig),
  0x39(dev sig),0x3b(patch),0x3a(patch)**. **Combacia col nostro archivio e2056** (6 membri, firme label 0x39/0x3d).
  ⇒ **e2056 = _nv016888rm**, confermato. Firma via `_nv016965rm`.
- `_nv055663rm` = SEC2 HS boot-loader bundle 0x11401d8. (= il loader del passo 4; forse il "bl" che ci mancava.)
- PMU LS: GV100 `_nv052099rm`@0x1143718. (nostri `_nv052065rm`/`_nv052098rm` non comparsi in questi file; sono nel
  nostro blob, da estrarre via .rela.)

## DA FARE SUBITO lato Mac (prove a basso costo, esito diagnostico)
1. **Firma: provare tag 0x3d (`73f813c0…`) come PRODUCTION** invece di 0x39 (CORREZIONE 3). Se l'auth passa o cambia
   codice → era la causa.
2. **Descrittore: `RM_FLCN_BL_DMEM_DESC` 84 B a DMEM 0** (non flcn_acr_desc a 0x200) (CORREZIONE 1).
3. **Firma patchata nell'IMMAGINE** al patch_loc dai tag 0x3b/0x3a del bundle (non a DMEM 0x0) (CORREZIONE 2).
4. Sequenza di lancio come sopra (reset×3, bind 0x054=0x407fdf78, desc@DMEM0, code@IMEM-top, MAILBOX0=0xfe,
   BOOTVEC=entry<<8, CPUCTL=2).

## PROSSIME PORTE (io continuo, metodo=leggere open)
- NDIV/reclock Pascal: NON ancora trovato. File da leggere: restanti `tools/check_gpu_clock_*.py`, e
  `tools/gp106/{hs_wpr,sec2,sec2_bind,ls_firmware,memory_hal}.py`, `src/nvidia/kernel/{acr_bringup,pmu_bringup,
  wpr_shadow,nvdec_bringup}.rs`.
- Estrarre i 5 bundle dal NOSTRO blob 580.196.07 via .rela e confrontare e2056/e1882 con la ricetta.

## Nota
Nessun file cancellato/sovrascritto. Letture open via raw (no login). Set nouveau durevole in
`AMBIENTE_LINUX/strada_acr_rm/set_nouveau_pascal/`. La via NON forgia: riusa il firmware genuino con la ricetta
di boot corretta.
