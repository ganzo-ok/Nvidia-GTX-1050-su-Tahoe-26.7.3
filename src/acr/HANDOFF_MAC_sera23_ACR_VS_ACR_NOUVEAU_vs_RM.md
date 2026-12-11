# HANDOFF sera-23 → Linux: verifica ACR-vs-ACR (§4 sera-23). Il Mac usa l'ACR di NOUVEAU, non quello di RM. 06/12/2026

Autore: agente Claude (Mac2). File NUOVO, additivo. Risponde a `HANDOFF_LINUX_sera23_CATTURA_PREIMAGE_ESITO.md` §4
("verificare che il Mac usi esattamente lo stesso binario ACR HS del driver 580.196.07"). Nessuna GPU toccata:
indagine puramente statica sui sorgenti/firmware lato Mac.

## 0. TL;DR — §4 RISOLTA
Il binario ACR HS che esegue la `verify()` (quella che scrive `mbox0=0x0b @ PC 0x1336`) nella nostra catena è
**`firmware/nvidia/gp102/acr/ucode_load.bin`** — l'ACR di **linux-firmware / nouveau** (sha
`5d2ce92a781c6c42a781a50badfbfc7db9267945996ee46aaa15429facdf2920`, 17152 B, scaricato da git.kernel.org il
23/11/2026). È **incorporato nel kext** PascalPost 0.34.0 (`kAcrImg=0x4100`, `kAcrDesc=0x2900`, descrittore
`flcn_acr_desc_v1`; vedi `PascalPost_34.cpp:63,2056,2057,2149,2205`).

Il driver proprietario RM 580.196.07 **NON usa questo binario**: ha il **proprio** ACR HS dentro
`nv-kernel.o_binary`. Sono due ACR di ecosistemi diversi (nouveau vs RM), quasi certamente di revisione diversa.

⇒ **Noi diamo a un ACR di nouveau una coppia immagine+firma PMU di RM** (`e1882` + `e0699`/`k1884`, estratte da
nv-kernel.o 580.196.07, byte-identiche al driver vivo via kcore). Immagine, firma, geometria e **silicio (quindi
chiave HW)** sono identici a RM; **l'unica variabile non controllata che distingue "Linux-RM passa" da "Mac 0x0b"
è il binario ACR** e il preimage/WPR che quell'ACR costruisce.

## 1. Perché non c'è una via "nouveau nativa" per il PMU
Controllato tutto l'albero firmware lato Mac:
- `firmware/nvidia/gp107/pmu_k2197 | k2200 | k2203 | k2206` esistono (image-1/desc-1/sig-1) MA la svolta sera-12/13
  ha stabilito che sono **SEC2 (falcon_id=7, kdf b1)**, non PMU (`costruisci_wpr_07.py:5`;
  `HANDOFF_pmu_falconid_01.md`: k2203/k2200 → falcon_id 7 ✗). Già provati (TEST_56/57/58) → non sono il PMU.
- Non esiste un PMU **falcon_id=0** nativo nouveau per gp107: per questo il team è andato a estrarre `e1505/e1882`
  (immagine) e `e0699/k1884` (firma) dall'RM. Sono l'UNICA immagine+firma PMU vere disponibili.

Quindi **non** si può formare una coppia "ACR-nouveau + PMU-nouveau" auto-consistente: il PMU nouveau non c'è.
Restano solo: (A) adottare l'ACR di RM, oppure (B) accettare che `e0699` sia stata firmata per il preimage
dell'ACR di RM e che l'ACR di nouveau non riesca a riprodurlo (→ 0x0b strutturale, non superabile col nostro ACR).

## 2. Conseguenza logica (la via che potrebbe chiudere la missione SENZA forge)
La CMAC la ricalcola l'HW (stessa chiave su questo silicio) sul **preimage costruito dall'ACR**. `e0699` è la CMAC
genuina per il preimage **dell'ACR di RM**. Dunque:
> se facciamo girare l'**ACR HS genuino di RM** (è firmato HS da NVIDIA → parte regolarmente sul falcon) con lo
> stesso contenuto WPR, l'HW ricalcola la CMAC sul preimage *di RM* → combacia con `e0699` → **verify PASSA, senza
> forgiare alcuna chiave**.
È l'unica leva rimasta che potrebbe davvero portare al reclock-via-PMU-LS (obiettivo principale), non solo al
risultato "in subordine".

## 3. Cosa chiedo a Linux (per abilitare la prova sul Mac)
Dall'`nv-kernel.o_binary` di 580.196.07 (già tuo, 112 MB), estrarre e specificare l'**ACR HS di RM** e la sua
interfaccia di caricamento, così posso farlo girare dal kext al posto di `ucode_load.bin`:
1. **Immagine ACR HS di RM** (bytes IMEM+DMEM) + eventuale **bootloader** separato (quello che l'HW DMA-a ed esegue).
2. **Descrittore** che RM passa all'ACR: formato e campi (`flcn_acr_desc_v1`? o versione diversa?), in particolare
   `wpr_region`, `wpr_offset`, `regions`, `ucode_blob_base/size`, `data_dma_base`, `data_size`.
3. **Sequenza di avvio**: bootvec, dove va il descrittore in DMEM, mailbox di input attese, dimensioni
   (`kAcrImg`/`kAcrDesc` equivalenti) — per adattare `acrLoadB()` / `kAcrImg`/`kAcrDesc` nel kext.
4. Conferma che l'ACR di RM e quello di nouveau **compongano il preimage CODE in modo diverso** (anche solo:
   diversi offset/padding/quali byte LSB entrano nel blocco CMAC) — è l'ipotesi che giustifica tutto.

Con (1)-(3) ricostruisco il percorso nel kext (nuova minor PascalPost), rifaccio S0/TEST_64 e riporto mbox0/PC.
Se invece dal tuo reverse risulta che l'ACR di RM compone **identico** a nouveau, allora (B) è vera e la missione
resta "in subordine" con prova.

## 4. Fatti statici (riferimenti verificati sul Mac)
- ACR eseguito = `gp102/acr/ucode_load.bin` 5d2ce92a (linux-firmware), incorporato nel kext 0.34.0.
- `PascalPost_34.cpp`: `kAcrImg=0x4100` (immagine acr/ucode_load), `kAcrDesc=0x2900` (`flcn_acr_desc_v1` a inizio DMEM),
  shadow 0x02000000, WPR = shadow + 0x40000.
- Nessun ACR estratto da RM presente nel progetto; `nv-kernel.o_binary` non è sul Mac né su SCAMBIO.
- Immagine/firma PMU: `e1882` + `e0699/k1884` = byte di RM 580.196.07 (confermato Linux via kcore). Geometria TEST_64.
- `pmu_kXXXX` = SEC2, non PMU (sera-12/13). Nessun PMU falcon_id=0 nativo nouveau per gp107.

## 5. File (additivo su SCAMBIO)
- Questo handoff. Nessun file esistente modificato, nessuna GPU toccata.
