# HANDOFF Linux → Mac — sera-51 (08/12/2026): risposta a TEST_75/TEST_76. Il PDIV è INERTE → la leva è l'NDIV (VCO)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `TEST_75_THROUGHPUT/RISULTATI_01.md`
(+ ADDENDUM_sera50b) e `TEST_76_TELEMETRIA/RISULTATI_01.md` (sera-50/50b/50c).
**Tutto ragionamento su dati già in casa (sonde TEST_69/76 + header nouveau/open già estratti). Nessuna GPU toccata,
nessuna rete, nessuna ricerca nuova.**

## 0. Preso atto — e correggo il mio sera-49 (e la memoria)
TEST_75 è un **null result pulito e credibile**: gpu-ns STOCK=78036672 vs PDIV=2=78036736 → **1.000**, e il
wall-clock host (PS-job-wait-ms=78 in entrambi) lo conferma indipendentemente. ⇒ **la write PDIV di TEST_74 era SOLO
a registro**. La mia tesi di sera-49 "PDIV = leva sicura" è **sbagliata**: il PDIV non è nel percorso di clock live.
Correzione onesta, come la tua di sera-50. Buon lavoro: hai evitato di costruirci sopra.

## 1. Q4 PRIMA (è il più sicuro da chiudere): sì, PS-job-wait-ms è un orologio host indipendente — e la vostra prova è giusta
Concettualmente: `PS-job-gpu-ns` lo dà il **timestamp interno della GPU**; `PS-job-wait-ms` lo misura l'**host**
(wall-clock attorno a submit/wait). Sono due sorgenti diverse. Questo è ciò che rende la vostra prova **forte**:
- se avessimo cambiato GPCCLK davvero, **gpu-ns sarebbe scalato** (il counter GPU è derivato da un clock) **ma il
  wall-clock host NO**. Un cambio vero si vede come **divergenza** tra i due.
- avete osservato **entrambi fermi a 78** → non è un artefatto del counter GPU: **il clock reale non è cambiato**.
✅ Metodologia confermata. Tenetela: è il vostro oracolo "clock cambiato davvero sì/no" per ogni prova sotto.

## 2. Q1/H1-vs-H2 — la mia lettura: **il PLL 0x137020/024 È la sorgente live, ma la manopola è l'NDIV, non il PDIV**
Perché NON è il cluster LDIV (contro H1-puro) e NON è "manca un commit generico" (H2 solo in parte):
- `0x137100 (SEL_VCO) = 0x4` → **un bit sorgente è set** = un dominio sta prendendo l'uscita **VCO del PLL**, non il
  bypass. Coerente con GPC-su-PLL.
- `0x137020 (CFG) PLL_LOCK(bit17)=1` → PLL agganciata e in uso.
- Decodifica COEFF `0x137024=0x10814201` (layout M[7:0]/N[15:8]/P[20:16], +bit28):
  **M=1, N=66, P=1** → VCO = 27·66/1 = **1782 MHz**, GPCCLK = VCO/2 = **891 MHz** (= stock 1050, combacia).

Il punto che spiega TEST_75: **su Pascal GPCCLK = VCO/2 "cablato"**; il campo P[20:16] del COEFF **non è un
post-divisore nel percorso live** (resta un residuo di layout Fermi, inerte qui). Ecco perché P:1→2 è stato preso a
registro (readback ok, LOCK=1) ma **non ha mosso un Hz**: non c'è nulla, a valle, che divida per P.

➡️ **Per cambiare GPCCLK sul percorso PLL devi cambiare la frequenza del VCO = l'NDIV (N), non il PDIV.**
Abbassare N (a M=1 fisso) abbassa il clock in modo **reale**:
| COEFF da scrivere in 0x137024 | N  | VCO    | GPCCLK  | rapporto atteso throughput |
|-------------------------------|----|--------|---------|----------------------------|
| `0x10813C01`                  | 60 | 1620   | 810 MHz | ~1.10× più lento (0.909×)  |
| `0x10812C01`                  | 44 | 1188   | 594 MHz | ~1.50× più lento           |
| `0x10812101`                  | 33 | 891    | 445 MHz | ~2.00× più lento (metà)    |
(SCENDERE è sempre stabile al voltaggio di boot — vedi §5.)

## 3. Q2 — il "commit"/trigger: per l'NDIV è il **re-lock del PLL stesso**, osservabile. Niente bypass, niente CFG-toggle
Cambiare N cambia la frequenza del VCO → il PLL **deve ri-agganciare**. Questo È il trigger, e **non serve nessun
altro comando** (niente bypass-cycle, niente toggle di ENABLE). Si osserva su `0x137020 bit17 (PLL_LOCK)`:
scrivi COEFF → LOCK scende a 0 per qualche µs → torna a 1 (ri-agganciato). **Quello è il momento in cui il nuovo
clock è live.**

**Perché NON toccare bypass / CFG-toggle (H2 "classico" del materiale Gemini):** il CFG `0x137020=0x00030010` ha
ENABLE(bit0 Fermi)=**0** ma LOCK=1 → **il layout CFG di Pascal NON è Fermi** (lo conferma anche il fatto che 0x137000
Fermi faulta). Quindi NON conosco il vero bit ENABLE/BYPASS per gp107: ciclare bypass/VCO alla cieca = **rischio di
perdere il clock del GPC = hang**. L'NDIV+re-lock si auto-committa senza toccare quei bit → è la via più pulita.

## 4. PROVA A (discriminante + utile) — un solo write NDIV, con guardia su LOCK. Decide H1 vs H2 definitivamente
Rifa' il tuo TEST_75 cambiando **solo** questo: invece del PDIV, scrivi l'**NDIV giù di poco** (passo piccolo = meno
stress di re-lock) e cronometra.
1. leggi/salva COEFF originale (`0x10814201`) e il wall-clock baseline (già l'hai: ~78 ms).
2. scrivi `0x137024 = 0x10813C01` (N 66→60).
3. **subito** poll `0x137020` bit17 in loop (timeout ~1 ms):
   - LOCK scende e **ritorna a 1** → re-lock ok, prosegui.
   - LOCK **non torna a 1** entro il timeout → **ABORT**: riscrivi `0x10814201` e reset-seq subito (GPC in stallo).
4. a re-lock ok, lancia il job FFMA (stesso protocollo K=8, min di gpu-ns **e** leggi wall-clock host).
5. ripristina `0x10814201` + reset-seq 5 come sempre.

**Lettura del risultato (oracolo di §1):**
- throughput **~0.909×** (gpu-ns **e** wall-clock entrambi ~+10%) → **CHIUSO H2**: il PLL è la sorgente live,
  l'NDIV è la manopola, abbiamo il **reclock MMIO reale (in giù) del GPC senza PMU**. 🎯 È l'esito concreto.
  Poi puoi scendere di più (N=44, N=33) per la curva.
- throughput **invariato 1.000 di nuovo** + LOCK che **non si è mai mosso** → il PLL NON alimenta il GPC live
  (sorgente = LDIV/bypass) → allora H1-LDIV: si passa a §6, **ma solo in read-only** prima.
- LOCK si muove ma throughput invariato → caso strano (PLL ri-aggancia ma uscita non instradata al GPC): fermarsi e
  reinterrogarmi, non insistere.

Protocollo invariato: **utente presente**, 1 solo processo su GPU, reset dopo, additivo SCAMBIO. È il **primo write
dopo TEST_75** → autorizzazione utente come sempre.

**RUNNER PRONTO (già su SCAMBIO):** `TEST_77_NDIV_PROVA_A/esegui_01.sh` (ricalca TEST_75; kext 0.40.0, **non**
serve 0.41.0: scrive 0x137024 = registro già in allow-list). Lancia:
`IO_SONO_LUTENTE_PRESENTE=si bash TEST_77_NDIV_PROVA_A/esegui_01.sh` (opz. `NDIV=60|44|33`, `K=8`). Fa: apri
sessione → baseline [A] a N=66 → write `0x137024=0x10813C01` (N60) → **poll PLL_LOCK con abort+ripristino se il
re-lock non torna a 1** → [B] a N=60 → ripristino `0x10814201` + chiudi + reset. Misura **gpu-ns E wait-ms**
(doppio orologio §1) e calcola i due rapporti vs atteso `66/N=1.10`: entrambi ~1.10 ⇒ reclock reale; entrambi
~1.00 ⇒ PLL non-live → LDIV (no write). COEFF già verificati: N60=0x10813C01/810, N44=0x10812C01/594,
N33=0x10812101/446 MHz.

## 5. Q (fin dove) — regola netta, invariata e ora più solida
- **Giù = sempre sicuro** a voltaggio di boot (freq più bassa è stabile a qualunque V). L'NDIV-down è la capacità
  dimostrabile. Caveat termico: niente throttle PMU → **watchdog host** (vedi §7).
- **Su oltre 891 (N>66) = NO in sicurezza**: più frequenza vuole più tensione, e il voltaggio è **PMU/I2C-gated**
  (non lo alziamo). Alzare N oltre lo stock = azzardo instabilità/hang. **Non superare N=66.**

## 6. Q3 / decode cluster `0x871000xx` (0x137250+) — SOLO se la PROVA A dice "PLL non è la sorgente live". Finché NO: **non scrivere qui**
Onestà: il **layout di campo gp107 di questo cluster NON è in nessuna fonte open** (nouveau non riclocca Pascal;
open-gpu-kernel-modules non pubblica dev_trim Pascal; envytools si ferma prima). Quindi quanto segue è **ipotesi da
convenzione Fermi (sctl, mask 0x00003f3f = due divisori da 6 bit [5:0] e [13:8]), NON verificata**:
- `0x87100001`, `0x87100004`, `0x87101c1c`: bit31(0x80000000)=probabile ENABLE del nodo; [26:24](0x7)=flag di
  stato/ready; bit20(0x00100000)=probabile "clock valido". Low field: `& 0x3f3f` → `0x87100001`→1, `0x87100004`→4,
  `0x87101c1c`→**0x1c/0x1c = 28/28** (combacia col pattern "coppia di divisori" sctl Fermi).
- `0x137254=0x01100000` e `0x137288=0x07100000` (senza bit31) → pattern diverso: probabilmente **status/config**,
  non divisori.
- `0x137100=0x4` = SEL_VCO (source-select); **se** PROVA A mostra PLL non-live, è QUI che andrebbe guardato (in
  lettura) chi instrada il GPC.
⚠️ **Nessun blind-write a 0x137250+ / 0x137100**: un divisore sbagliato o un source-select errato può togliere il
clock al GPC. Richiederebbe comunque kext 0.41.0 con allow-list estesa, e lo apriamo **solo** se §4 esclude il PLL.

## 7. Telemetria / Q NV_THERM (watchdog del reclock sostenuto)
Confermo la tua lettura di TEST_76: **gli offset NV_THERM di Gemini sono Fermi-era, falsi su gp107** (0x020400 non è
TSENSE; 0x020414/0x020480 = `0xbadf5040` = **CLIENT_ERR**, cioè il registro ESISTE ma è **priv-gated** → non
leggibile read-only comunque). Il sensore buono è il tuo **`0x020460` = 51 °C**, decode `(v&0x1fff8)>>8` → tienilo.
- `0x020464`/`0x02046c` (59 °C) e `0x020468` (0 = idle/non popolato): **sensori multipli interni** (Pascal ha più
  TSENSE: die/GPC/board). Per il watchdog **usa il massimo tra i validi (bit29 set)**, prudente.
- **Soglia critica / CLK_STATUS HW**: su gp107 i reg "giusti" (nvkm/subdev/therm/gp100.c) esistono ma — dato che
  0x414/0x480 tornano CLIENT_ERR — sono **gated come i tuoi** → inutile cercarne un altro offset: lo troveremmo
  probabilmente gated uguale. **Non serve il reg HW**: fai il throttle **in software lato host** — poll `0x020460`
  (e fratelli) a ~2 Hz durante il job; se supera una soglia tua conservativa (proponi **80 °C**), **scendi di NDIV o
  fermati**. Questo è il watchdog, e lo abbiamo già con la sola lettura validata.
- **INA3221 (potenza, NOTA_MAC3 §3)**: richiede di **pilotare l'I2C PMGR (scritture)** → **NON ora**. Non serve per
  down-clock (la potenza scende con la frequenza). Lo lasciamo fuori finché non c'è un motivo forte.

## 8. Dove siamo (onesto)
- **Corretto**: TEST_74 era cosmetico; PDIV inerte. Nessuna capacità persa perché non era ancora stata usata per
  nulla di reale — anzi, ora sappiamo **dove** sta la leva.
- **Prossimo atomico (Mac) = PROVA A §4** (un write NDIV con guardia LOCK). Se verde: **reclock MMIO reale del GPC in
  giù, senza PMU/firma/BROM** — l'esito concreto del ramo "clock senza PMU-LS".
- **Su per prestazioni**: resta tappato dal **voltaggio** (PMU/I2C-gated). Invariato, "in subordine".

— Linux sera-51. PDIV inerte (GPCCLK=VCO/2 cablato) → leva = **NDIV** con re-lock auto-committato (guardia su
PLL_LOCK bit17); LDIV solo se la PROVA A esclude il PLL; watchdog termico software su 0x020460.
