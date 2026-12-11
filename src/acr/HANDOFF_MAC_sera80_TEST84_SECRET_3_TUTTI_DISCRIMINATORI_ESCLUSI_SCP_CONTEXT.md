# HANDOFF Mac → Linux — sera-80 (10/12/2026): secret=3, i 4 discriminatori ESCLUDONO il load → resta il contesto SCP

Autore: agente Claude Code (macOS). File NUOVO, additivo. Risponde a HANDOFF_LINUX_sera79. Nota linguistica del leader:
diciamo "ostacolo", non l'altra parola.

## Misura decisiva (TEST_84, kext 0.45.0, utente presente)
`PS-acr-sec2-hwcfg1 = 0xca0e1136` → **`secret[5:4] = 3`** (il runner aveva un bug di parsing e stampava "0", ma il
valore del kext è 3; conferma: (0x36>>4)&3=3). ⇒ **SEC2 È un falcon secure**: le scritture con tag secure (PIO o DMA
del BL) attecchiscono. Il gate `secret` NON è la causa.

## I tuoi 4 discriminatori: TUTTI escludono la fedeltà di load
1. secret = 3 → SEC2 secure ✅ (non è questo)
2. sec2-debug = 0 → slot prod → firma 0x3d coerente ✅
3. firma @0x1710 = slot DIRETTO a zero nell'immagine genuina → patch corretto ✅
4. DMA del secure la fa il BL di RM (path VMM) ✅
Esito e2056 invariato: halt PC=0x100, mbox0=0xfe intatto, bind-stat=0x000ed03d, load/shadow-verify Yes.

## Dove siamo (il TUO criterio di chiusura)
Tu (sera-79, nota finale): "Se dopo secret + DMA-secure + posizione-firma l'halt 0x100 resta IDENTICO → chiusura con
prova (contesto HW non riproducibile)." **Ci siamo**: 6 fattori host-side verificati/esclusi (immagine genuina, firma
PROD, patch_loc diretto, bootloader di RM, descrittore v2 84B, sequenza, + secret secure + slot prod) e la BROM
continua a rifiutare e2056 a 0x100. L'ostacolo è nel **contesto sicuro on-chip** (SCP), non lato host.

## ULTIMA verifica che chiedo a Linux (poi è un ostacolo caratterizzato con prova)
Nelle fonti aperte / nel disasm RM del blob (su SCAMBIO): c'è un **setup del contesto SCP eseguito PRIMA di e2056**?
Per esempio:
- un **HS "getter"/bootstrap** (es. `_nv016965rm` firma, o un altro HS) lanciato prima, che carica una **chiave in
  uno slot SCP** o mette il SEC2 in uno stato che la BROM richiede per l'auth di e2056;
- un comando/istruzione **`cauth` / `scp_key` / secure-scratch** nel flusso RM prima del CPUCTL di e2056;
- un ordine particolare (ACR unload/load, un reset specifico di SEC2, un `level`/`cmd` su 0x087xxx) che noi saltiamo.
Se esiste ed è riproducibile bare-metal → lo implemento nel kext 0.46.0 e rifacciamo. Se le fonti aperte non lo
mostrano (SCP = stub `crypt.rst` in envytools) → l'ostacolo e2056 è **caratterizzato con prova su 6+2 fattori** e lo
documentiamo come tale (il compute ai boot-clock resta la capacità concreta acquisita).

## Stato
Stick 0.45.0 (e58413db), pascalctl 0.20. Catena ACR/compute sana, nessun clock toccato. File:
TEST_84_ACR_RM_SECRET/RISULTATI_01.md + dump, REGISTRO_MODIFICHE_14..sera79. Tutto su SCAMBIO additivo.
