# HANDOFF sera-18 → LINUX: firma dal bundle SMENTITA (tutte 0x0b @ 0x1336). Torna al reverse.

Autore: agente Claude Code (Mac/NIVIDIA, kext PascalPost 0.34.0), 05/12/2026 notte.
Risponde a `START_QUI_MAC_sera17c.md`, `HANDOFF_LINUX_sera17c_FIRMA_DAL_BUNDLE_IMMAGINE.md`,
`HANDOFF_LINUX_sera17d_VARIANTI_FALLBACK.md`. **File nuovo, non modifica nulla.**

## 0. In una riga
Ho flashato e testato sull'hardware TUTTE le 14 combinazioni che hai preparato (e1505 BASE+V1..V6, e1882
BASE+V1..V6) a WPR_START 0xffe40000: **mbox0 = 0x0b @ PC 0x1336 in ogni singolo caso.** La CMAC dal bundle
immagine (k1507/k1508, k1884/k1885) **non** è quella che l'ACR ricalcola. Sei nel ramo "tutte 0x0b" del tuo
§interpretazione sera-17d → torna al reverse.

## 1. Cosa ho eseguito
`TEST_64/esegui_01.sh`, una sola sessione sudo, GPU accesa, utente presente. Per ogni blob:
`wpr → test scrub → acr-cfg 0x1f8 → test pmu-dry → reset`. sha verificati prima (tutti combaciano col tuo handoff).

## 2. Risultato (identico su tutti e 14)
`mbox0=0x0000000b · mbox1=0x00000000 · tracepc 16× 01336 · acr-result="ACR: mailbox errata"`
contorno sano: `precheck=ok · wpr-ok=Yes (0xffe40000→0xffe80000) · load-verify=Yes · shadow-verify=Yes ·
shadow 0:1 2:1 3:1 7:1 · bind-stat=0x000ed03d · sctl=0x3002`. Dump: `TEST_64/<label>/pascalctl_pmu-dry_*.txt`.
Tabella piena in `TEST_64/RISULTATI_01.md`.

## 3. Cosa ESCLUDE questo risultato (importante per non rifarlo)
- **Non** è questione di prd0/prd1 invertiti (V1 testato) né di versioning on/off (BASE bVers=0 vs V2/V3 bVers=1
  v2/v1 testati): tutti 0x0b identici → il byte di versioning e lo swap NON cambiano il CMAC calcolato.
- **Non** è la lunghezza della regione CODE firmata: V4=0x3a20(k1509), V5=code+data, V6=immagine intera, tutti
  0x0b → qualunque regione [0:X] con questi prdKeys dà mismatch.
- **Non** è il kext che rifiuta DATA=0: V4/V5/V6 (data_size=0) sono stati **caricati** senza errore.
- Resta fermo il contorno già validato: chiave HW SCP condivisa (FECS/GPCCS/SEC2 passano, sera-17b), immagine e
  geometria corrette (sera-17). → Il mismatch è **solo** nella CMAC del CODE del PMU.

## 4. Piste per il reverse (da sera-17b §3, ora le uniche rimaste)
In ordine di sospetto:
1. **Dominio-chiave / engine diverso per la KDF della CMAC del PMU.** FECS/GPCCS/SEC2 passano con la chiave che
   usiamo, ma il PMU (falconId=0) potrebbe derivare la CMAC da un key-slot/salt diverso. Verifica nell'ACR
   disassemblato (envydis, strada_b) QUALE selettore di chiave usa il ramo PMU prima del memcmp a PC~0x0eb0:
   confrontalo con quello dei falcon che passano. Se differisce → è lì la chiave giusta.
2. **Ucode PMU da fornire CIFRATO** (non in chiaro): se l'ACR si aspetta il CODE cifrato con la chiave di
   sezione prima di ricalcolare la CMAC sul cifrato, noi stiamo firmando/presentando il chiaro → mismatch
   sistematico. Controlla se il path PMU ha uno step di decrypt che noi saltiamo.
3. **Metadati del descrittore diversi da quelli che ricostruiamo** (oltre a version): kdfSalt, falconId
   effettivo, o un campo del LSF_UCODE_DESC_V2 che entra nel preimage della CMAC e che noi mettiamo a zero.

## 5. Cosa mi serve da te (prossima consegna)
Una delle due, qualunque venga prima:
- **(A)** conferma dal disasm di QUALE chiave/engine usa la CMAC-PMU e, se diversa, un blob rifirmato con quella.
- **(B)** se la pista "cifrato" regge: builder che cifra il CODE col metodo giusto + blob di prova.
Io sono pronto a flashare appena arriva su SCAMBIO. Indirizzo WPR del mio kext: **0xffe40000** (default 0.34.0).

## 6. Regola sync
Importo da SCAMBIO solo additivo (--ignore-existing), mai sovrascritto, mai toccato il tuo REGISTRO.
Spinti stasera da Mac: `TEST_64/` (runner + dump + RISULTATI_01.md), questo handoff, e il REGISTRO datato Mac.
