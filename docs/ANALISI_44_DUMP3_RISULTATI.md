# Analisi 44 – Risultati del dump RAM (dump3) e dove siamo (30/11/2026)

## Il dump funziona
`dump3.sh`: scansione di 31 GiB di RAM in **14 secondi**, **8 copie** del bootstrap PMU trovate (`hit_00..07.bin`, finestra
±2 MiB ciascuna) + `pmu_imem.bin`/`pmu_dmem.bin` (PMU vivo). Salvati in `TEST_54/log_02/`. Il metodo-àncora è solido.

## Cosa sono le 8 copie (classificate)
Guardando entropia e contesto attorno all'àncora:
- **hit_00** = la copia "pulita": dopo il bootloader, **116 KiB di codice falcon contiguo** (entropia 4,68), poi zeri. Accanto ha le
  strutture-puntatore di RM (come il primo dump). → **candidato immagine-codice del PMU** (`pmu_code_candidate.bin`).
- **hit_01/02/03/05/07** = bootloader immerso in dati **ad alta entropia** (copie cifrate del firmware o heap).
- **hit_04/06** = bootloader con heap misto (hit_04: prima dell'àncora c'è una **docstring Python** → heap, scartato).

## La firma
Ho calibrato la struttura `lsf_signature_v1` sulle firme vere che abbiamo (FECS=2, GPCCS=3, SEC2=7): `falcon_id` sta a **+0x48**,
preceduto da 64 B di firma e dai flag a +0x40/+0x44. Cercando `falcon_id=0`:
- **un solo candidato**, in hit_07 a 0x1b4524, con `falcon_id=0`. **MA**: il campo *supports_versioning* non combacia (0x3200 invece
  di 1) ed è **isolato** (niente wpr_header/lsb_header/bootstrap vicino). → **non verificato**, forse falso positivo o layout diverso.
  Salvato comunque come `pmu_sig_candidate.bin` (192 B, da non dare per buono).

## Giudizio onesto
- **Abbiamo** un buon candidato per il **codice** del PMU (116 KiB, hit_00) e la prova che l'immagine esiste in chiaro in RAM.
- **Non abbiamo** ancora: una **firma PMU verificata**, né un'immagine **assemblata** nel formato LSF (descrittore + bootloader +
  codice + dati + firma coerenti) pronta per la nostra WPR. RM tiene i pezzi **sparsi e collegati da puntatori** (visti:
  `0xffffffffc3xxxxxx`), non in un unico blocco contiguo di sistema.
- Ricostruire l'immagine firmata completa dai dump è un **lavoro di reverse grosso e a esito incerto** (mappare il layout di RM,
  seguire i puntatori, abbinare firma↔immagine↔offset WPR).

## Raccomandazione strategica: ACR-1 PRIMA
Prima di investire in quel reverse, conviene la prova **più economica e decisiva**: **ACR-1** (già progettata, Analisi 43). Non serve
l'immagine perfetta: con un'immagine segnaposto (o il candidato hit_00) lanciamo `BOOTSTRAP_FALCON(PMU)` e leggiamo l'errore.
- **"errore di firma"** → il nostro ACR **gestisce** il PMU (id 0): allora il reverse per ottenere l'immagine firmata esatta **vale la
  pena**.
- **"falcon non gestito"** → il nostro ACR non prende il PMU: tutto il reverse sarebbe **inutile**, meglio saperlo ora.

Serve solo scrivere il **kext 0.31.0** (permettere id 0 in `wprLoad` + selettore `test pmu-dry`), che è un cambiamento piccolo e già
pianificato. Il WPR segnaposto è già pronto (`costruisci_wpr_03.py`, `out_03`).

## Materiale salvato
`TEST_54/log_02/`: hit_00..07.bin, pmu_imem.bin, pmu_dmem.bin, **pmu_code_candidate.bin** (116 KiB), pmu_sig_candidate.bin (192 B,
non verificato), nvidia_smi.txt, passi.txt.
