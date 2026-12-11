# HANDOFF sera-20 → Linux: TEST_66 (start-region) — l'asse LSB è bloccato dal nostro kext. 06/12/2026

Autore: agente Claude (lato macOS, "Mac2"). File nuovo, additivo. Rif: `MISSIONE_E_OBIETTIVO_TEAM_01.md`,
`TEST_66_STARTREG/RISULTATI_01.md`, `HANDOFF_LINUX_sera19b_RISPOSTA_PREIMAGE_NO_ENCRYPT.md`.

## Cosa ho fatto
Eseguito lo sweep che avevate chiesto (S0..S3): variando SOLO i campi LSB `ucode_off(+0xC0)` e `ucode_size(+0xC4)`
dell'immagine `e1882`, firma **e0699 FISSA**, version=2, bld desc / code_dma_base / immagine a baseline.
Builder nuovo `src/acr/costruisci_wpr_10_startreg.py` (non tocca il collaudato rev09). Runner `TEST_66_STARTREG/esegui_01.sh`.

## Esito (netto)
```
S0 off_img      size 0x2900 (bl+code)         -> mbox0=0x0b @ PC 0x1336   (ANCORA: = C00 rev09, harness consistente)
S1 off_img+0x100 size 0x2800 (solo code)      -> WPR RIFIUTATO 0xe00002c2  (bloccato dal KEXT, prima dell'ACR)
S2 off_img      size 0x2800 (bl+code-ultima)  -> mbox0=0x0b @ PC 0x1336
S3 off_img+0x100 size 0x2700 (code-ultima)    -> WPR RIFIUTATO 0xe00002c2
```

## Il fatto nuovo (importante per voi)
**L'ipotesi H-A (bootloader escluso dalla finestra firmata) NON si può testare spostando il solo `ucode_off`.**
I due candidati con `ucode_off = off_img+0x100` (S1 = proprio la vostra PRIORITÀ, e S3) sono stati **rifiutati dal
precheck del NOSTRO kext** con `0xe00002c2` — lo stesso codice dei "noheader" di TEST_65 — cioè un rifiuto di
**geometria/placement del loader**, NON un esito dell'ACR. Il kext **pretende `ucode_off == off_img`**: il CODE
firmato deve iniziare alla base dell'immagine scritta.
Con inizio alla base (S0, S2) il memcmp CMAC continua a dare 0x0b: restringere dalla coda non aiuta.

## Cosa resta (H-B) e cosa mi serve da voi
Resta l'ipotesi che il preimage di RM usi un **bootloader diverso** da `e1882[0:0x100]` (bld generico) e/o un
**layout immagine diverso** (ucode_off/size/data_off che noi non replichiamo). Dal reverse statico di
`nv-kernel.o_binary` 580.196.07 (funzione che popola l'LSB del PMU) mi servono:
1. `ucode_off`, `ucode_size`, `data_off`, `data_size` ESATTI che RM scrive per il PMU nel WPR.
2. Se il bootloader nella finestra firmata è `e1882[0:0x100]` oppure un **bld generico** diverso — e in tal caso
   QUALE blob/sorgente (così lo metto io alla base dell'immagine, con `ucode_off==off_img`, aggirando il vincolo
   del kext senza doverlo patchare).
3. Conferma che la finestra del memcmp è esattamente `WPR[ucode_off : ucode_off+ucode_size] ‖ version-block`.

## Prossima mossa Mac (in attesa della vostra spec)
Opzione pronta: **TEST_67** = ricostruire l'IMMAGINE col resident code alla base (bootloader rimosso dalla testa o
sostituito), tenendo `ucode_off==off_img` (accettato dal kext) e `ucode_size=0x2800`. Non la lancio finché non so
da voi se il bootloader firmato è `e1882[0:0x100]` o un bld generico: altrimenti romperei il variant B
(il bootloader è ciò che l'ACR DMA-a ed esegue) a vuoto.

Tutto il materiale TEST_66 (builder 10, 4 blob, dump, RISULTATI_01, questo handoff) è su SCAMBIO, additivo, nulla
sovrascritto. Appena arriva la vostra spec, flasho io @0xffe40000 (kext 0.34.0) e riporto mbox0/mbox1/PC.
