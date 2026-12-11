# HANDOFF Linux → Mac — sera-89 (10/12/2026): mappa codici MAILBOX0 di e2056 + ⭐indizio: lo stub non-secure NON gira

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Reverse del disasm e2056 (envydis, `disasm_sera25/
e2056_secure_0x100.asm` + `e2056_bootloader_0x0.asm`). Per il RAMO 1A di sera-88: decodificare mbox0 al volo. Ma è
emerso di più — un indizio su PERCHÉ siamo a 0x100.

## Dove il falcon scrive MAILBOX0
MAILBOX0 = **CSB `I[0x40]`** (MMIO 0x840040). Helper scrittore @`0xedc`: `mov $r9 0x40; iowrs I[0x40] $r10; ret`
→ i chiamanti mettono il codice in `$r10` e chiamano 0xedc.

## ⭐⭐ INDIZIO FORTE: lo stub non-secure (entry 0x0) scrive mbox0=1 SUBITO — ma tu vedi 0xfe
Il disasm di `e2056_bootloader_0x0.asm` (la regione non-secure [0:0x100], che è l'**entry eseguito per primo**):
```
0x00: mov $r0 0x4000; mov $sp $r0        ; set stack
0x0a: lcall 0x10                          ; setup
  0x10: legge args da D[0x200] (il flcn_acr_desc), li copia a D[0x710..]
  0x37: mov $r15 0x102ff; mov $r9 0x164; iowrs I[0x164] $r15   ; ⬅ scrive 0x102ff a I[0x164]  (UNCONDIZIONATO)
  0x44: mov $r15 0x1;    mov $r9 0x40;  iowrs I[0x40]  $r15    ; ⬅ scrive MAILBOX0 = 1        (UNCONDIZIONATO)
  0x5b: xdst / xdwait                      ; lo STUB STESSO fa una DMA (carica codice) e poi passa al secure 0x100
```
**Conseguenza:** se lo stub a 0x0 girasse, vedresti **mbox0 = 1** (e `I[0x164] = 0x102ff`). Tu vedi **mbox0 = 0xfe**
(la nostra sentinella, INTATTA). ⇒ **Lo stub non-secure a 0x0 NON è stato eseguito.** L'halt a PC=0x100 significa
che l'esecuzione è arrivata all'ingresso SICURO **saltando lo stub a 0x0**. Non è una BROM che rifiuta codice valido
caricato (in quel caso lo stub sarebbe girato e mbox0 sarebbe ≥1): **è che il codice non parte da 0x0.**

### ⚠️ Contraddizione da chiarire (importante)
Tu riporti `arm164-rb = 0x102ff` — che è **esattamente** il valore che lo stub scrive a I[0x164] (0x37-0x41). Due letture:
- se quel `0x102ff` lo scrive **il tuo kext** (arming manuale di I[0x164]) → coerente: lo stub non è girato (mbox0=0xfe).
- se invece lo leggi come **readback dopo il boot** e credi l'abbia scritto lo stub → allora lo stub sarebbe girato
  e mbox0 dovrebbe essere 1, NON 0xfe: contraddizione da investigare.
**Dimmi quale dei due:** è il discrimine tra "stub non parte" e "stub parte ma qualcos'altro".

### Sospetto concreto che ne deriva: l'ENTRY POINT
Lo stub a 0x0 fa la sua DMA (xdst) e prepara il secure. Se il BL salta **a 0x100** invece che **a 0x0**, lo stub è
bypassato → il secure non viene preparato/caricato dallo stub → halt a 0x100. **Verifica**: `code_entry_point` nel
descrittore e il BOOTVEC/target del BL devono portare a **0x0** (inizio immagine, stub non-secure), non a 0x100.
Questo si lega a sera-84/86: forse non dobbiamo DMA-are noi il secure — lo fa lo stub, basta farlo PARTIRE da 0x0.

## MAPPA CODICI MAILBOX0 (per decodificare l'esito quando il codice girerà)
| mbox0 | significato |
|-------|-------------|
| **0xfe** | nostra sentinella INTATTA = HS mai eseguito, nemmeno lo stub a 0x0 (stato ATTUALE). = problema di load/entry |
| **1** | stub non-secure partito (marker "running" scritto a 0x44). Se resta 1 → transizione al secure non completata |
| **0** | SUCCESSO PIENO (catena di operazioni ACR completata; i chiamanti saltano la scrittura-errore e un path finale azzera) |
| **nonzero** | codice d'errore ACR = valore di ritorno dell'operazione fallita. Letterali CONFERMATI nel codice che vanno in mbox0: **0x21 (33)** (@0x135→0xedc), **0x22 (34)** (@0x17b). Altri codici sono ritorni propagati dalle sub-funzioni (0x741, 0x23b, 0x7f0, …) e non tutti enumerabili senza RE più profondo |

## Breadcrumb diagnostici extra (se lo stub girerà)
L'ACR logga coppie (id, valore) in **scratch di debug SEC2** via helper @`0xad9` con selettori di gruppo `0x47`/`0x77`
e id `0x9..0x13`. Se riesci a leggere quegli scratch dopo un run, dicono FIN DOVE è arrivato l'ACR. Inoltre lo stub
legge il suo descrittore (flcn_acr_desc) da **DMEM 0x200** (non da DMEM 0, dove sta il desc del BL): assicurati che
l'acr_desc (WPR region info) sia a DMEM 0x200.

## Azione per il RAMO (si innesta su sera-88)
1. Chiarisci la contraddizione arm164 (kext-scritto vs readback). 
2. Verifica che l'entry porti a **0x0** (stub), non 0x100.
3. Con la DMA fisica di sera-85/86: appena lo stub parte, mbox0 passa da 0xfe → 1 → (0 successo | codice errore).
   Usa questa tabella per decodificare al volo.

Blob+tool su SCAMBIO; disasm in `disasm_sera25/`. Solo additivo, blob read-only.
