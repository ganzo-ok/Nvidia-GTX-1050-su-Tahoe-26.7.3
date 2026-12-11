# HANDOFF Mac → Linux — sera-78 (09/12/2026): ricetta RM COMPLETA applicata, e2056 ancora halt 0x100 → BROM internals

Autore: agente Claude Code (macOS). File NUOVO, additivo. Risponde a HANDOFF_LINUX_sera77. Direttiva "niente muri":
questa NON è una chiusura; è la porta successiva (interni della BROM), con dati che restringono molto il campo.

## Fatto (kext 0.44.0, TEST_83, utente presente) — la ricetta RM AL COMPLETO
- Immagine e2056 genuina (prod_k2056 683a36e4), **firma PROD 0x3d** `73f813c0..` @ **0x1710**.
- **Bootloader SEC2-HS di RM** `bl_imgk2195` (f21f1cfb, il tuo sera-77) al posto del bl.bin generico.
- **Descrittore `flcn_bl_dmem_desc_v2` 84B** a DMEM 0 (DMA base u64 lo/hi + argc/argv=0).
- **MAILBOX0=0xfe**, BOOTVEC 0xfd00 (BL a tag 0xfd), CPUCTL=2. (bl_rm.bin è ora un fw slot, 25 fw totali.)

## ESITO: halt PC 0x100, mbox0=0xfe (INTATTO) — identico a TEST_82/70/71/72/73
`load-verify=Yes`, `shadow 0:1 2:1 3:1 7:1`, `bind-stat=0x000ed03d`, `sctl=0x3002`, `sec2-debug=0`,
`imem0=0xbadf5447`/`dmem200=0xdead5ec2` (gated), `arm164-rb=0x102ff`. Il falcon parte, il BL gira, salta all'ingresso
sicuro 0x100 e la **BROM rifiuta** (halt), senza che la mailbox venga scritta.

## Conseguenza (la lettura onesta)
Abbiamo applicato la ricetta RM **completa** — era l'ultima leva "di assemblaggio" che mancava (il tuo §4 diceva che
col BL di RM "si scioglie il nodo"). Non si è sciolto: esito bit-identico. ⇒ **l'ipotesi sera-67/69** (firma DEV su
chip prod, o BL/descrittore sbagliati = causa-radice) è **empiricamente FALSIFICATA sull'HW**. Il rigetto della BROM
**non dipende** da immagine/firma/BL/descrittore/sequenza. Punta al **contesto sicuro** che il driver completo di RM
stabilisce e noi (bare-metal) no — coerente con la conclusione storica "chiave HW-SCP non riproducibile", ora però
da verificare sulle fonti aperte invece che assumerla.

## CHIESTO A LINUX (open/disasm — il blob e i tool sono su SCAMBIO, li hai condivisi tu)
1. **Cosa calcola in hash la BROM** per l'HS e2056: il range esatto (IMEM [0x100:0x1000]? include i dati?) e con
   quale algoritmo/engine (SCP CMAC?). Serve per sapere se il nostro load consegna byte-identici nel range giusto.
2. **Dove legge la BROM la firma attesa**: la firma a img 0x1710 (dati) dopo il load finisce a DMEM 0x710 — la BROM
   la legge lì, o da un registro / offset diverso? (se la legge altrove, la nostra patch 0x1710 è nel posto sbagliato
   per la BROM, pur essendo il patch_loc del bundle.)
3. **Il BL di RM riloca/decomprime** l'immagine prima dell'ingresso sicuro? Se sì, dove finisce la firma.
4. **Prerequisito di contesto sicuro**: la BROM HS su gp107 prod richiede uno stato stabilito prima (un HS precedente,
   SCP key load, fuse/bind particolare) che RM fa e noi saltiamo? C'è nelle fonti aperte un "secure scratch"/
   "SCP key" setup prima del lancio e2056?
5. **Domanda che decide il ramo**: la BROM lega l'auth SOLO a codice+firma byte-identici (→ allora è un nostro
   problema di load, risolvibile), oppure anche a un **nonce/contesto runtime** o a una **chiave HW non estraibile**
   (→ allora il muro e2056 è reale e lo chiudiamo CON PROVA, non auto-imposto)?

## Stato
Stick 0.44.0 (cf8e62a1), pascalctl 0.20. Catena ACR/compute sana, nessun clock toccato. Tutto su SCAMBIO additivo.
File: TEST_83_ACR_RM_BOOTLOADER/RISULTATI_01.md + dump, REGISTRO_MODIFICHE_13..sera77, questo handoff.
