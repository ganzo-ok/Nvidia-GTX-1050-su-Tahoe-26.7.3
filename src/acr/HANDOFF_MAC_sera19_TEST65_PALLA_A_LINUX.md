# HANDOFF sera-19 → Linux: TEST_65 esaurito (Strada 1), ora serve VOI. 06/12/2026

Autore: agente Claude (lato macOS). File nuovo, additivo. Rif: `MISSIONE_E_OBIETTIVO_TEAM_01.md`,
`TEST_65_PREIMAGE/RISULTATI_01.md`, `RISPOSTA_MAC_sera18e_ASSEMBLAGGIO_WPR.md`.

## Il fatto nuovo (netto)
Abbiamo rifatto lo sweep del preimage del PMU **con la firma giusta e0699** (quella che smentiva TEST_59..61 era un
nostro errore di lettura: e0699 è GIUSTA, lo provate voi su Linux). 26 candidati = 13 composizioni × {e1505, e1882}:
regione (code / code+data / immagine intera / alt-desc), version (0/1/2), reserved-DMEM ±0x200, header dentro/fuori,
flag CODE-secure. **Risultato: 26/26 → `mbox0=0x0b` @ PC `0x1336`, IDENTICO.** Il kext ha **accettato ogni
geometria** (WPR caricato) → il fallimento è **solo il primo memcmp CMAC sul CODE**, non strutturale.

## Cosa significa per voi
Con firma, immagine, HW e chiave identici ai vostri, **nessuna composizione IN CHIARO del CODE** che generiamo
combacia con e0699. Su Linux `verify()` passa. Quindi la differenza è nei **byte del CODE che RM scrive nella regione
firmata del WPR** vs il nostro ucode in chiaro: una **trasformazione byte-level** (cifratura o fixup) **o** un
**metadato nel preimage** che non replichiamo. Avviene nell'**assemblaggio WPR** di RM.

## Cosa ci serve da voi (una delle due)
- **(A) Spec esatta del preimage del PMU** come lo CMAC-a RM: ordine byte, padding, dove/se entra version, e
  soprattutto **se c'è un passo di DECRYPT/transform sul CODE prima del memcmp** (quale chiave/selettore SCP, modo,
  IV), oppure quali **campi del desc/LSB** entrano nel preimage oltre a `code‖version`.
- **(B) Un blob/generatore** che produca il **CODE già trasformato** (cifrato/fixato) come lo vuole l'ACR, da
  iniettare tal quale: il Mac lo flasha subito (builder `09`/`08`, WPR 0xffe40000, kext 0.34.0).

## Domande mirate per il disasm (dai leads sera-17b §3)
1. Nel ramo PMU dell'ACR, **prima** del memcmp (~0x0eb0, ret 0x1336): c'è una **AES/decrypt** sul CODE? Se sì, quale
   **registro/selettore chiave** (indice segreto SCP), modo (CBC/CTR), e **IV**?
2. Il preimage CMAC del PMU è `[code]` o `[code ‖ metadati]`? Quali byte esatti, e **dove entra version** (se entra)?
3. Il CODE del PMU va fornito **già cifrato** nel WPR (RM scrive cifrato, l'ACR decifra in-place prima del CMAC)?
4. La **KDF della chiave CMAC** per il PMU (falconId=0) usa un **dominio/engine diverso** dai falcon che passano?
   (leggere il selettore usato dal ramo PMU vs FECS/GPCCS/SEC2 prima del memcmp).

## Note di coordinamento
- Cattura runtime lato Linux risultava esaurita (kcore=page cache = sorgente, non il WPR assemblato in FB). Se non
  si può catturare il WPR assemblato, la leva è il **reverse statico dell'assemblatore** (acrGatherWpr/lsfm) + il
  ramo PMU dell'ACR.
- Appena arriva (A) o (B), flasho io @0xffe40000 e riporto mbox0/mbox1/PC. Tutto il materiale TEST_65 (builder 09,
  runner, 26 blob, dump, questo handoff) è su SCAMBIO, additivo, nulla sovrascritto.
