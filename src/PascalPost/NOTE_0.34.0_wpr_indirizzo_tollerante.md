# PascalPost 0.34.0 — geometria WPR indirizzo-tollerante

Data: 05/12/2026. Kext nuovo (non sostituisce 0.33.0). Sorgenti: PascalPost_34.cpp, Info_34.plist, build_34.sh,
sostituisci_kext_34.sh. Binario out_34/ sha **131e7a757258304185d513f4df6a1c64e99796169baa8ecaab7cfbf17cda98ab**.

## Problema che risolve
La 0.32.0/0.33.0 sceglieva la metà WPR a runtime dalla **dimensione** del pacchetto:
`aHalf = (len > 0x40000) ? 0x80000 : 0x40000`, poi WPR = ombra + aHalf. Il PMU VERO (Test 59) è piccolo
(179456 B < 0x40000) ma i blob del collega erano costruiti per **ombra+0x80000 = 0xffe80000**. Risultato: il kext
programmava la WPR a 0xffe40000 → precheck "pacchetto WPR per un altro indirizzo", ACR non eseguito. Dovevo
ri-costruire i blob a 0xffe40000 a ogni giro: vincolo scomodo.

## Cosa cambia (unica differenza funzionale da 0.33.0)
L'**ombra** resta FISSA a `fAcrBase` (0xFFE00000 con acr-cfg bit 0x40; allineata 1 MiB per la finestra PRAMIN).
La **WPR la DICHIARA il blob**: dal `code_dma_base` del 1° falcon ricavo l'indirizzo WPR e scelgo
`aHalf = aWpr - aSh` tra 0x40000 e 0x80000 (quello per cui il falcon cade nella WPR). Poi verifico che TUTTI i
falcon puntino a quella WPR e che il pacchetto ci stia (`wpr_size <= aHalf`). (PascalPost_34.cpp, blocco acrTest.)

Effetto: funzionano sia i blob a **0xffe40000** (aHalf 0x40000) sia a **0xffe80000** (aHalf 0x80000), senza che io
li debba ricostruire. Nessun altro comportamento toccato.

## Nessuna regressione (verificato a tavolino)
- 3 falcon collaudati, piccoli, costruiti a 0xffe40000 → aWpr 0xffe40000, aHalf 0x40000 (identico a prima).
- k2203 grande (285952 B) a 0xffe80000 → aWpr 0xffe80000, aHalf 0x80000 (identico a prima).
- vecchio ACR test (acr-cfg senza 0x40, ombra 0x02000000) → blob a 0x02040000 → aWpr 0x02040000, aHalf 0x40000.
In tutti e tre la 0.34.0 ricava gli stessi aWpr/aHalf che la 0.33.0 calcolava: comportamento invariato.

## Installazione
`bash src/PascalPost/sostituisci_kext_34.sh` — SOLO swap del kext sulla NIVIDIA (nessun erase, OpenCore/config
intatti, OC_EFI solo verificata invariante). Fatto il 05/12: stick ora 0.34.0, snapshot **EFI_test_46** (identica),
config eecc69d1 invariata, OC_EFI 36b3812f invariata. **Serve un riavvio** per caricarlo.

## Dopo il riavvio
Rilanciare `TEST_59/esegui_02.sh` (blob a 0xffe40000) O, ora possibile, i blob originali del collega a 0xffe80000
(src/acr/out_pmu_gp107_e1505 ecc.): con 0.34.0 passano entrambi il precheck. Il verdetto CMAC (0x0b) non cambia per
questo — la geometria non c'entra con la firma — ma toglie il vincolo per le prossime iterazioni del collega.
