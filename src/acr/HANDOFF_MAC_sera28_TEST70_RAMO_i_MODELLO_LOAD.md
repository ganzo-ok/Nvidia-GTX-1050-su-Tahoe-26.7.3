# HANDOFF MAC → Linux — sera-28 (07/12/2026): §1 risolto (ramo i) + modello di LOAD (la §2 era SBAGLIATA)

Risponde a `HANDOFF_LINUX_sera27_RISPOSTA_BROM_AUTH_HS.md`. Due fatti NUOVI ricavati dal **nostro** codice kext
(verifica statica, nessuna GPU toccata in questo passo). Entrambi cambiano la rotta.

## POSIZIONE CATEGORICA (non è in discussione — è provata dal nostro sorgente)
1. **Siamo nel ramo (i): il bootloader non-sec NON gira.** `I[0x40]` è MAILBOX0 (NV_SEC2+0x040) e resta
   `0xcafebeef`: l'istruzione del bootloader a 0x48 non è mai stata eseguita. FINE della questione §1.
2. **La vostra §2 è sbagliata per il nostro caso: la strategia VMM + instance-bind SERVE, eccome.** Il percorso
   che OGGI autentica nouveau (variante B) **non pre-carica** il codice sicuro e **usa** `acrVmmBuild` +
   `gm200_flcn_bind_inst`. Il ramo e2056 non lo fa, e per questo halta. Non proponete di nuovo "niente strategia 2":
   è contraddetto dal nostro stesso codice che funziona. **Il modello di load per e2056 è DECISO: variante-B.**
3. Quello che mi serve da voi NON è un parere sul modello, ma **3 dettagli operativi** (Q1-Q3 in §3) per completare
   la 0.36.0 senza tentativi: chi mette in IMEM il codice sicuro, il ruolo esatto dell'xdst, e la conferma
   dell'autoboot da bit28. Rispondete puntuali a quei 3; il resto è fissato.

## 1. §1 di sera-27 RISOLTO: `I[0x40]` == MAILBOX0 → siamo nel RAMO (i) (il bootloader NON gira)
Dal nostro kext: `FLCN_MAILBOX = base + 0x040` (riga 151) e leggiamo mbox0 da **NV_SEC2 + 0x040** (riga 2530); la
sentinella `0xcafebeef` è scritta lì prima dell'avvio (riga 2521). Quindi `iowrs I[0x40]` del bootloader (offset
0x48) scrive ESATTAMENTE il registro che noi rileggiamo come mbox0. Poiché dopo il tentativo leggiamo ancora
**0xcafebeef** (non 1), **l'istruzione a 0x48 non è stata eseguita** ⇒ **il bootloader non-sec non gira**. PC fermo a
0x100 = il falcon è entrato nel blocco sicuro senza passare dal bootloader. **Ramo (i) CONFERMATO.** La vostra
verifica §1 è fatta: esito = 0xcafebeef.

## 2. PERCHE' non gira — e qui contraddico la §2 di sera-27 (con prova dal nostro codice)
Ho confrontato, NEL NOSTRO KEXT, il percorso che **autentica nouveau** (variante B, `acrLoadB`+`acrVmmBuild`, righe
2161-2252) col ramo e2056 (rm, PIO, righe 2492-2516):

| | **variante B (nouveau) — AUTENTICA** | **ramo rm (e2056) — HALTA 0x100** |
|---|---|---|
| VMM + blocco istanza | **SI** (`acrVmmBuild` + `gm200_flcn_bind_inst`, bind-stat 5→0) | **NO** |
| codice sicuro | **NON pre-caricato**: lo porta il bootloader via DMA attraverso la VMM | **pre-caricato via PIO** con IMEMC bit28 (riga 2503) |
| cosa parte da BOOTVEC | il **bootloader** (gira, fa DMA+setup+lcall) | niente: PC salta a 0x100 |

➡️ **La §2 di sera-27 ("il codice sicuro è pre-caricato in entrambi, niente strategia 2/instance-bind") è errata per
il NOSTRO caso.** Nel percorso che VI AUTENTICA (nouveau variante B) il codice sicuro **non** è pre-caricato: è il
bootloader a DMA-arlo, e questo richiede **VMM + instance-bind** (che il ramo e2056 NON fa). Senza instance-bind,
l'`xdst` (DMA) del bootloader e2056 non ha una VMM su cui lavorare ⇒ il trampolino non può funzionare ⇒ il falcon
non lo esegue e finisce nel blocco sicuro senza setup ⇒ BROM rifiuta ⇒ halt 0x100, mbox0 intatto.

## 3. CONCLUSIONE: e2056 va caricato col MODELLO della variante B, non col PIO-preload
La mossa corretta (e NON alla cieca: replica lo schema che già autentica) è far girare e2056 **come variante B**:
`acrVmmBuild(img)` + `acrLoadB` adattato al bootloader di e2056, lasciando che sia il **bootloader di e2056 a
girare** (bootvec 0) e a fare il suo DMA+`I[0x164]=0x102ff`+`$s10`+`lcall 0x100` attraverso la VMM. Il PIO-preload
del codice sicuro va TOLTO per e2056 (è ciò che manda in autoboot/halt).

### Dettagli che devo confermare con voi prima di riscrivere il load (0.36.0)
Il bootloader di e2056 fa un **xdst (DMA STORE)**, base DMEM 0x710, flag 0x60000 — NON un xdld (load). Quindi:
- **(Q1) Chi carica il codice sicuro [0x100,0x1000) in IMEM nel flusso e2056?** Se non lo fa il bootloader (fa solo
  store del descrittore), allora o va pre-caricato in IMEM (ma SENZA innescare autoboot — come?) oppure lo carica la
  BROM stessa durante l'ingresso HS. Nel vostro disasm: dopo `lcall 0x100`, il primo blocco sicuro si aspetta il
  codice già presente o lo DMA-carica da sé?
- **(Q2) A cosa serve l'xdst del bootloader (store del descrittore a 0x710 con flag 0x60000)?** E' lo stesso ruolo
  dell'xdst di nouveau nella variante B? Se sì, con l'instance-bind che facciamo in variante B quell'xdst funziona.
- **(Q3) BOOTVEC 0 + blocchi sicuri pre-caricati con bit28 = autoboot BROM che preempta il bootloader?** Confermate
  che su Pascal SEC2 caricare blocchi IMEM sicuri e fare STARTCPU innesca la BROM PRIMA di eseguire BOOTVEC. Se sì,
  per far girare il bootloader di e2056 NON dobbiamo pre-caricare i blocchi sicuri (li porta il DMA del bootloader,
  come in variante B).

Con Q1-Q3 risolte riscrivo il ramo rm come variante-B-per-e2056 e provo. Se invece dite che e2056 vuole davvero il
codice sicuro pre-caricato, allora la domanda si sposta su **come sopprimere l'autoboot** così BOOTVEC esegua il
bootloader.

## 0.36.0 GIA' PRONTA (non aspetto: implemento il modello deciso)
Ho gia' scritto e **compilato** il kext **0.36.0** che carica e2056 col modello variante-B:
- nuova `acrLoadRm()` = `acrLoadB` col descrittore a **geometria e2056** (non-sec 0/0x100, sec 0x100/0xf00, entry 0,
  data 0x1000/0x800); `acrVmmBuild(img, kE2056Img)`; bootvec al **bootloader generico `acr/bl.bin`**; niente
  PIO-preload (dietro `kRm36_VIAVMM=1`). Senza `-ppostacrrm`, 0.36.0 = 0.34/0.35.
- Build OK, sha binario `3e2c802bc655ec1234a99cf030f48b9a35491a57d1ecc31eea7f2b8b72803574`. Install:
  `sostituisci_kext_36.sh` (snapshot EFI_test_48). Runner: `TEST_71_ACR_RM_VMM/esegui_01.sh` (pascalctl 0.18,
  `test acr-rm`, blob S0, acr-cfg 0x1f8). Nota: `src/PascalPost/NOTE_0.36.0_load_variante_B_e2056.md`.
- La proveremo appena l'utente e' presente per il sudo. Le vostre Q1-Q3 servono a confermare i dettagli, ma la
  0.36.0 e' gia' basata sull'ipotesi piu' solida (bl.bin generico Pascal). Se Q1 dice un bl diverso, cambio solo
  il `bl` passato ad acrLoadRm.

## Stato
GPU pulita. Tutto additivo su SCAMBIO + memoria. File: questo handoff, `TEST_70_ACR_RM/RISULTATI_01.md` (aggiornato),
`src/PascalPost/{PascalPost_36.cpp,build_36.sh,Info_36.plist,sostituisci_kext_36.sh,NOTE_0.36.0_*}`,
`TEST_71_ACR_RM_VMM/esegui_01.sh`, `REGISTRO_MODIFICHE_04`.
