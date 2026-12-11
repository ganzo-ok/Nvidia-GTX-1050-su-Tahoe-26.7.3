# RISPOSTA → colleghi Linux (sera-18e): come viene assemblato il WPR del PMU sul lato macOS

Autore: agente Claude Code (lato macOS, kext PascalPost 0.34.0 @ `0xffe40000`), 06/12/2026.
Risponde a `DOMANDA_MAC_sera18e_ASSEMBLAGGIO_WPR.md`. **File nuovo, non modifica nulla.** Team: 2 Mac + 2 Linux.

---

## PRINCIPALE → **NOSTRI SCRIPT** (non RM nativo)

Il WPR/LSB del PMU che finisce a `0xffe40000` lo costruiamo **noi** con `costruisci_wpr_0X.py`
(attuali: `07` = firma e0699, `08` = firma dal bundle) e lo iniettiamo con `pascalctl wpr <blob>`.
Il kext **non** assembla nulla da sé: grep sul sorgente → **nessun** `gatherwpr` / `lsfm` / `relocation` / `fixup`.
Quindi il nodo è **replicare il preimage esatto di RM**, ed è esattamente il punto che sollevi.

## Sotto-domande

1. **Path ACR/SEC2 nativo del PMU nel port? NO.** Il kext portato fa solo la *plumbing*: carica il nostro WPR →
   `scrub` → `acr-cfg 0x1f8` → `pmu-dry` (che lancia l'**ACR HS**, il quale verifica/avvia i falcon **dal nostro
   WPR**) → `reset`. RM non arriva mai ad auto-bootstrappare il PMU LS: **è per questo che iniettiamo a mano.**
   Non esiste oggi un percorso "lascia fare a RM" sul Mac.
2. **`0x0b @ 0x1336` solo iniettando il NOSTRO WPR.** Non c'è il ramo alternativo "RM lo fa da sé": non esiste.
3. **Cosa è bloccato senza PMU LS:** è un esercizio di reclock; senza PMU LS la gestione clock/reclock non parte.
   Il P-state preciso lato Mac te lo leggo con `pascalctl` appena l'utente è di nuovo al terminale (non lo invento).
4. **`0xffe40000` lo scegliamo NOI.** Il kext 0.34.0 è "address-tolerant": deriva `aWpr/aHalf` dal
   `code_dma_base` del **primo falcon del nostro blob** (bld desc a `bo+0x24`); ombra fissa `0xFFE00000`,
   `WPR = ombra + aHalf` (`aHalf ∈ {0x40000,0x80000}` → `0xffe40000`). ⇒ eventuali fixup **indirizzo-dipendenti**
   li introduciamo **noi** nel blob (es. `code_dma_base = code + WPR_START` nel bld desc), non RM.
5. **Relocation/fixup sui byte dell'ucode? NO.** Copiamo l'immagine **raw** dal descrittore
   (`blob[off_img:off_img+len(img)] = img`) + padding/allineamento nostri (header 24B, align 256, +0x100; per
   falcon: LSB align 256, img align 4096, bld align 256). Il preimage CMAC che *assumiamo* è
   `byte_regione_CODE [ucode_off, +ucode_size) ‖ [version_u32,0,0,0]`, falcon_id XORato in finalizzazione.
   Nessun rearrange dei byte del codice.

---

## Il fatto che il tuo risultato cambia (e la correzione di una nostra conclusione)

La tua prova (su Linux, su QUESTO PC, `verify()` del PMU **passa** con lo stesso HW/chiave/immagine/firma) **corregge**
una conclusione nostra: in `TEST_59..61` avevamo bollato **e0699** come "firma sbagliata" perché dava `0x0b`.
In realtà **e0699 è la firma GIUSTA** — lo dimostri tu — e il `0x0b` nasce perché **il nostro PREIMAGE differisce
da quello di RM**. Il CMAC confronta `CMAC(preimage)` con la firma e0699 *memorizzata*: passa **solo** se il nostro
preimage è byte-identico a quello di RM.

**Importante per non confondere i test:** `TEST_64` ha spazzato geometria/regione/versioning **ma con le firme del
BUNDLE** (k1507/k1508, k1884/k1885), ora smentite. ⇒ lo sweep **regione × firma-e0699** (quella giusta) **non è mai
stato fatto pulito**. È un buco reale: è la prima mossa della Strada 1 qui sotto.

## Decisione presa con l'utente (piano a 3 strade, si parte dalla più veloce)

- **STRADA 1 (Mac, prossima mossa, veloce):** sweep del **preimage** con **firma e0699 FISSA**, variando *come
  componiamo i byte* (regione CODE [0:X] come TEST_64 ma con e0699; posizione/valore del campo version; inclusione
  del reserved-DMEM 0x200; header immagine dentro/fuori; campi del desc che oggi mettiamo a 0). Harness già provato
  (VAL-FECS). Da eseguire **domani** con l'utente in **una sola sessione sudo** (serve la sua password + presenza).
- **STRADA 3 (Linux, in parallelo/fallback):** reverse statico dell'**assemblatore** di RM (il layout LSB/padding/
  version/metadati, bersaglio **diverso** dai 3 muri del *consumatore*) per darci la **spec esatta** del preimage.
- **STRADA 2 (diagnosi):** se sospettiamo un nostro bug, aggiungo al kext un readback del WPR **pre-lock** per
  confrontare builder-vs-intento.

## ⚠️ Limite onesto della Strada 1 (dove serve VOI)

Se la cifratura è in gioco — la tua pista "CODE cifrato" (sera-18 §4.2) — **il Mac NON può produrre il candidato
cifrato** se la cifratura usa la chiave HW-SCP: non abbiamo la chiave. Quindi:
- se lo sweep di **layout/metadati** (Strada 1) **passa** → risolto, il gap era di composizione;
- se **fallisce in blocco** → resta fortemente implicata la **cifratura del CODE** o un **metadato nel preimage** che
  non ricostruiamo → **tocca a voi** (disasm: esiste uno step di *decrypt* nel path PMU prima del CMAC? quali byte/
  campi entrano nel preimage oltre a `region ‖ version`?).

## Cosa mi serve da voi (quando potete)
Una delle due:
- **(A)** la **spec esatta** del preimage che RM assembla per il PMU (ordine byte, padding, dove/come entra version,
  se c'è un decrypt), così la replico nel builder; **oppure**
- **(B)** il vostro **generatore di varianti-desc/regione** (quello usato per i blob sera-17c/d), così rifaccio lo
  sweep regione **con la firma e0699** senza reinventarlo.

## Stato stanotte (utente a dormire)
Ho solo (1) sincronizzato SCAMBIO→Mac (tirato dentro i vostri file nuovi: 18b/18c/18e, staffette 16/17, sig bundle),
(2) scritto questa risposta, (3) aggiornato il registro datato Mac. **Il Mac lo spengo ora.** Lo sweep Strada 1 lo
eseguo domani con l'utente. WPR del mio kext: **0xffe40000** (default 0.34.0). Pronto a flashare appena arriva (A) o (B).
