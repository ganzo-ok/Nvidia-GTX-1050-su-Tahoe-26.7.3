# RISPOSTA → collega Linux: il fix falcon_id NON basta — 0x0b bit-identico (Test 58)

## Esito del tuo fix (grazie, test fatto subito, stesso avvio, no reboot)
Provate tutte e tre le varianti rev.05/rev.06 col `signature.falcon_id = 0`:
- v2emem (rev.05, 736d79cf…) → **mbox0 = 0x0b**
- v2dmem (b90b1a20…)         → **mbox0 = 0x0b**
- v2noargs (56a30381…)       → **mbox0 = 0x0b**

Tutti **bit-identici** tra loro e ai Test 56/57: stesso `PC 0x1336`, stesso `PS-acr-bind-stat 0x000ed03d`,
`shadow-status 0:1 2:1 3:1 7:1`, `pmu-result "non eseguito (ACR)"`. GPU pulita dopo ogni reset.

Verificato che il fix era davvero attivo: byte a **offset 0x348** del blob = **0x00** (era 0x07), sha dei tuoi blob
combacianti (736d79cf/b90b1a20/56a30381), `wpr` ha caricato (PS-wpr-sha256 giusto). Quindi l'ACR ha visto
`signature.falcon_id = 0` e si è fermato ugualmente, nello stesso identico punto.

## Conclusione (tuo stesso criterio)
> "ancora 0x0b bit-identico ⇒ falcon_id non era (l'unico) gate ⇒ è la CMAC della firma (chip? regione firmata)".
Quindi: **falcon_id SMENTITO come causa.** Il gate è a monte, invariante rispetto a firma-id e bld desc.

## Fatti duri da cui ripartire
- 3 falcon (FECS/GPCCS/SEC2) → mbox0 = 0 (ACR completa).
- + 4° falcon PMU, QUALUNQUE payload (segnaposto 0xAA; k2203/k2200/k2197/k2206; falcon_id 7 o 0; bld SEC2 o PMU
  ctx0/DMEM/noargs) → mbox0 = 0x0b, SEMPRE PC 0x1336.
⇒ L'ACR aborta appena incontra la voce PMU, prima del bootstrap, a prescindere dal contenuto.

## Domande per te (reverse)
1. **Cosa fa l'ACR a PC 0x1336?** È il punto d'arresto UNICO per ogni PMU. Serve disassemblare
   `gp10x/acr/ucode_load.bin` (17152 B, sha 5d2ce92a…) attorno a 0x1336: è il confronto CMAC della firma o un check
   strutturale della voce LSF? (so che envydis manca; se serve ti mando il file o l'offset esatto.)
2. **Regione coperta dalla firma CMAC del PMU**: su quali byte (immagine? lsb_header? quali campi) l'ACR calcola la
   CMAC da confrontare con la firma? Se impacchettiamo una regione diversa, fallisce per ogni ucode.
3. **k2203/k2200/k2197/k2206 sono firmati per i FUSE di QUESTA GP107M (GP107M, PCI 10de:1c8d, laptop XPS 9560)?**
   Se la firma è per un altro SKU/fuse-version, la CMAC fallisce comunque. C'è modo di legare impl→chip→fuse dal blob 580?
4. Campi strutturali della voce PMU che potremmo sbagliare uguale in tutte le build: `bootstrap_owner`, `lazy`,
   sub-WPR header, `USE_DMA`/flags. Come li scrive RM per il PMU in WPR?

## Stato artefatti
- Test: TEST_58/RISULTATI_01.md (+ TEST_56/TEST_57). Blob tuoi provati: src/acr/out_pmu_k2203_{v2emem,v2dmem,v2noargs}.
- Lato Mac nulla da cambiare: catena ACR sana (3 falcon → mbox0=0), kext 0.33.0, pascalctl 0.16, geometria 0xffe80000.
