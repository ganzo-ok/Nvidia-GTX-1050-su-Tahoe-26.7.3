# Analisi 45 – Reverse per l'immagine PMU firmata: stato e prossima cattura (30/11/2026)

Obiettivo (giustificato da ACR-1 positivo, Test 55): ottenere l'**immagine PMU firmata** di RM (immagine ucode + `lsf_signature` 192B +
descrittore) da dare a `costruisci_wpr_03.py` per caricarla via la nostra catena ACR.

## Cosa dicono i dump attuali (TEST_54/log_01, log_02)
Lavoro sui dump centrati sul **bootstrap** (367 B): 8 copie (hit_00..07) + il primo container + IMEM/DMEM vivi.
- **Le firme pubbliche (linux-firmware) NON compaiono** nei dump → il driver 580 usa le **sue** firme (diverse).
- **Nessun array `lsf_signature`** con layout noto (falcon_id a +0x48, 64B ad alta entropia) trovato in modo pulito (un solo candidato
  debole, hit_07, con campi incoerenti → scartato).
- **Nessun array di intestazioni `wpr_header`** (il "blob WPR" di RM) nelle finestre.
- hit_00 ha ~116 KiB di codice contiguo dopo il bootstrap, **ma** condivide solo il **15%** col codice del primo dump → il contorno
  del bootstrap **varia tra le copie**: RM copia il bootstrap in più buffer, e ciò che lo circonda non è affidabilmente l'ucode.

**Conclusione:** firma e descrittore del PMU **non sono** nelle finestre centrate sul bootstrap. RM tiene i pezzi sparsi, collegati da
puntatori (`0xffffffffc3xxxxxx`, zona modulo). I dump attuali, da soli, **non bastano** a ricostruire l'immagine firmata.

## La cattura giusta: il "blob WPR" di RM
RM assembla in RAM (prima del DMA in WPR) un **blob** = array `wpr_header_v1` (24 B: falcon_id, lsb_offset, owner, lazy, versione,
stato) terminato da `0xffffffff`, seguito dagli `lsb_header` (**firma 192B** + coda col descrittore) e dalle **immagini ucode** di
tutti i falcon. È esattamente la struttura che costruiamo noi: se lo troviamo, abbiamo **firma + descrittore + immagine del PMU** in un
colpo, nel formato giusto.

`TEST_54/dump_04.sh` (= `/cdrom/dump4.sh`): scandisce l'**intera RAM** cercando quell'array (≥3 record validi, lsb_offset distinti e
crescenti, almeno un id in {0,2,3,7}, terminatore) e ne dumpa una finestra (−4 KiB..+512 KiB) in `wprblob_NN.bin`. Scanner **validato
offline** sul nostro stesso pacchetto out_03 (trovato: PMU@0x300, FECS@0x2300, GPCCS@0x9700, SEC2@0xdd00). Mostra avanzamento, tetto 20
min. Copiato su LINUXLIVE (sha `57ce2cd4…`).

## Rischi onesti
- RM **potrebbe** assemblare il WPR direttamente in FB (memoria GPU) e non tenere un blob contiguo in RAM di sistema → dump4 non
  troverebbe nulla. In quel caso: seguire i puntatori di RM da un bootstrap via `/proc/kcore` (legge VA arbitrari del kernel), oppure
  leggere la FB/WPR prima del lock. Più complesso.
- Anche con firma+immagine, restano da azzeccare i campi dell'LSB e la versione fuse (ma la firma, non calcolabile da noi, è il pezzo
  che conta e che il blob fornirebbe).

## Prossimo passo
Sessione Linux: GRUB "Test 24" + Wi-Fi + `bash /cdrom/dump4.sh`. Se escono `wprblob_NN.bin`, li analizzo e ne estraggo
firma+descrittore+immagine del PMU, poi `costruisci_wpr_03.py <prefisso_pmu>` → `test pmu-dry` (jackpot se mbox0=0).

## Aggiornamento 30/11 (sera): dump4 eseguito – inconcludente
- dump4 ha girato 20 min pieni (tetto) e trovato **0 blob WPR**, 2 bootstrap (boot_00/01 in TEST_54/log_03).
- La scansione del blob WPR è Python byte-per-byte → **troppo lenta**: in 20 min non ha coperto tutta la RAM (e l'output a schermo non era salvato). Quindi "0 blob" **non prova** l'assenza.
- boot_00/01: nessun array wpr_header; boot_01 ha le strutture interne di RM (array di dimensioni/offset tipo 0x124f80, 0x3423a8…; più indietro i puntatori kernel 0xffffffffc3…). Non un'immagine firmata contigua.
- **Stato del reverse:** la firma/descrittore del PMU non sono estraibili dalle catture fatte. O RM non tiene un blob WPR contiguo in RAM (assembla in FB o in formato diverso), o serve seguire i puntatori interni (RE pesante, legata alla versione del driver), o leggere la FB/WPR prima del lock (complesso).
- **Acquisito e solido:** ACR-1 positivo (la nostra catena gestisce il PMU e si ferma alla firma). È il risultato concettuale grande.
