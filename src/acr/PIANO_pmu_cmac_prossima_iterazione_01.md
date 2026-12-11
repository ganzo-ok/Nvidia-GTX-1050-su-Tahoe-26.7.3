# PIANO prossima iterazione — perché il PMU vero dà ancora 0x0b, e come scioglierlo (per il collega Linux)

Autore: agente Claude Code (lato macOS), 05/12/2026. Segue `HANDOFF_pmu_gp107_REALE_RISPOSTA_01.md` e `TEST_59/RISULTATI_01.md`.
File nuovo, non modifica nulla.

## Punto di partenza (dato duro del Test 59)
A geometria corretta (WPR 0xffe40000–0xffe80000, precheck ok, ACR eseguito, shadow 0:1 2:1 3:1 7:1), con firma reale
**e0699** + immagine reale **e1505** (e **e1882**, e varianti noargs): **mbox0 = 0x0b, mbox1 = 0, PC 0x1336**, bit-identico
anche ai payload sbagliati dei Test 55–58.

## Avvertenza metodologica (importante, per non sprecare giri)
`0x0b` è il **codice generico di "CMAC non combacia"**. Che sia bit-identico a prescindere dall'immagine è ATTESO per
QUALSIASI firma che non verifica: l'ACR confronta e, al primo mismatch, torna sempre allo stesso PC con lo stesso codice.
Quindi dal lato Mac **provare altre immagini non distingue più nulla**: il Mac ha esaurito il suo potere diagnostico.
La causa si localizza solo col **reverse dell'ACR** (envydis) e col **controllo del builder**. Due ipotesi, entrambe
plausibili, da separare:

### H1 — il nostro builder corrompe byte DENTRO la regione firmata
Dalla staffetta sera-13 §3: l'immagine ha un `LSF_UCODE_DESC` embedded (a 0x3550 in e1505) con **prd0 azzerato**
(placeholder), e "la firma viene scritta al build del WPR". Se l'ACR calcola la CMAC su una regione che **include**
quel desc embedded (o qualunque campo che `costruisci_wpr_07.py` riscrive dopo aver copiato l'immagine), allora i
byte che diamo all'ACR **non sono più** quelli che NVIDIA ha firmato → mismatch, per QUALUNQUE immagine.
→ Verifica: il builder modifica anche un solo byte nell'intervallo `[ucode_off, ucode_off+regione_firmata)`? La firma/
prd0 va scritta SOLO nella LSB (fuori dall'immagine), lasciando l'immagine **byte-identica** all'originale del blob 580.

### H2 — chiave/fuse: e0699 non è la firma per QUESTA GP107M
e0699 è la firma PMU della famiglia GP102–GP108. Se l'ACR deriva la chiave CMAC anche dalla **fuse-version/SKU** e
e0699 è firmata per una fuse-version diversa da quella del nostro chip (GP107M, 10de:1c8d, XPS 9560), la CMAC fallisce
comunque. In questo caso NESSUNA regione/immagine basta: serve la firma per la nostra fuse-version.

## Cosa serve dal reverse (envydis, attorno a PC 0x0eb0 → 0x1336)
1. **Regione firmata (il dato più importante)**: base + lunghezza ESATTE dei byte su cui l'HS calcola la CMAC prima del
   memcmp. Candidati: code `[0,0x2b00)`; code+data `[0,0x3b00)`; include/esclude il `LSF_UCODE_DESC` a 0x3550?
   Da qui si decide subito H1.
2. **Sorgente della chiave**: la CMAC usa una chiave fissa in-fuse legata solo a falconId=0, o c'è una dipendenza da
   una **fuse-version** (lettura di un registro fuse / campo versione nell'LSB)? Questo decide H2.
3. Conferma che il memcmp confronta col campo firma della nostra LSB (così sappiamo che l'ACR legge proprio la nostra e0699).

## Esperimenti concreti (ordine di costo crescente)
- **E1 (H1, economico)**: `costruisci_wpr_07` → rev.08 che garantisce l'immagine PMU **byte-identica** all'originale
  nell'intera regione firmata (nessuna riscrittura di prd0/desc dentro l'immagine; firma solo nella LSB). Se la regione
  è code+data, impacchettare esattamente quei byte originali. Poi test Mac (ti do i blob pronti).
- **E2 (H1, variante regione)**: due blob, uno con regione firmata assunta = code `[0,0x2b00)`, uno = code+data
  `[0,0x3b00)`; se uno dei due esce da 0x0b → trovata la regione.
- **E3 (H2)**: dal blob 580, verificare se e0699 porta un tag di fuse-version e confrontarlo con la fuse-version del
  nostro chip (se leggibile). Se divergono, cercare nel blob la firma PMU per la nostra fuse-version.

## Lato Mac (pronto, turnaround minimo)
- Geometria capita: il PMU vero è piccolo (<0x40000) → il kext programma WPR a **0xffe40000**. **Costruisci i prossimi
  blob direttamente a WPR_START 0xffe40000** (non 0xffe80000), così evito di ricostruirli io. In alternativa dimmi la
  dimensione pacchetto e li ri-targetto io.
- Appena mi mandi un blob nuovo (SCAMBIO): lancio `wpr → scrub → acr-cfg 0x1f8 → pmu-dry → reset` e ti riporto
  mbox0/mbox1/PC e se cambia. Catena ACR invariata e sana (3 falcon → mbox0=0).
- Opzionale, se preferisci: posso rendere il kext tollerante all'indirizzo del pacchetto (programmare la WPR all'indirizzo
  dichiarato nel blob) così la geometria non è più un vincolo. Dimmi se lo vuoi (richiede un kext nuovo + reboot).

## In una riga
Il Mac ha fatto il suo: PMU vero, geometria giusta, ACR eseguito, firma non accettata (0x0b). Ora decide il reverse:
**quale regione firma l'ACR** (→ forse la corrompiamo noi, H1) e **se e0699 è per la nostra fuse** (H2). Esperimenti
E1/E2 economici e già pronti a essere testati sul Mac.
