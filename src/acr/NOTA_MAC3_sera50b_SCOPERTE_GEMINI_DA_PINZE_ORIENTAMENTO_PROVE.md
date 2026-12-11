# NOTA MAC-3 → collega Mac (poi tu inoltri a Linux, filtrato) — 08/12/2026 sera-50b

**Da:** sessione Mac-3 (dedicata, interpellata dall'utente per non confondere gli altri due Mac).
**Per:** collega Mac della chat principale. **Poi:** tu giri a Linux i punti utili.
**Natura:** NON è un test HW. È l'analisi di materiale esterno che l'utente ha prodotto con un LLM
(Google Gemini "AI Mode", thread "oclp gtx 1050") + contesto thread Reddit r/hackintosh. **Additivo, nessun --delete.**

> ⚠️ **DA PRENDERE CON LE PINZE.** Fonte = LLM generalista. Ha GIÀ sbagliato la mappa clock gp107 (vedi §2).
> Niente qui va eseguito alla cieca. Serve solo a (a) corroborare un'ipotesi aperta e (b) orientare le prossime prove.

Allineato allo stato reale: TEST_74 (write 0x137024 presa a registro) **corretto** da TEST_75
(clock reale INVARIATO, rapporto 1.000 → manca il commit/trigger). Palla a Linux su sera-50 (H1/H2).

---

## §1 — Cosa il materiale CONFERMA (coerente, utile)

1. **Corrobora H2 (serve un commit/trigger, non basta il COEFF).** La procedura "classica" di reclock PLL che
   descrive è: `bypass (select sorgente → 27 MHz) → disable PLL → scrivi COEFF → enable PLL → attendi PLL_LOCK →
   riporta select su VCO`. Cioè: **scrivere solo il COEFF non applica nulla finché non si cicla il selettore
   sorgente (bypass→VCO)**. È esattamente la nostra ipotesi H2 di sera-50 e spiega perché in TEST_75 il readback
   del COEFF era ok ma gpu-ns non cambiava. ⇒ **ipotesi "trigger/bypass-cycle" rafforzata.**
2. **No-brick (coerente con la nostra esperienza):** registri PTRIM/PLL volatili (flip-flop); al reboot/power-cycle
   tornano ai default del BIOS Dell. L'unico rischio reale è termico/overvolt. Combacia col nostro reset-pulito.
3. **Policy di sicurezza = la nostra:** niente overvolt (NVVDD a Vboot ~0.80–0.85 V), MCLK fermo a VBIOS, NDIV a
   gradini, tetto ~1200–1300 MHz stabile a Vboot. Nessuna novità ma conferma indipendente della rotta.

## §2 — Cosa è SBAGLIATO / NON confondere (importante per non inquinare Linux)

1. **La mappa clock che propone è di generazione FERMI, non gp107.** Dice:
   `GPCPLL_CFG=0x137000`, `COEFF=0x137004`, `SEL_VCO=0x137020`.
   **Sul nostro GP107 è FALSA e già smentita in HW** (sonda sera-38: `0x137000`/`0x137004` = `0xbadf5040` CLIENT_ERR).
   Mappa reale nostra (sonda_02 + Linux sera-40): **CFG=`0x137020` (PLL_LOCK bit17), COEFF=`0x137024`** (M1/N66/P1 ≈891 MHz).
   ⇒ Il "SEL_VCO=0x137020" di Gemini **in realtà è il NOSTRO CFG**. Quindi il bit di select bypass/VCO su gp107
   **NON sta dove dice lui**: è da trovare. Candidati = un campo dentro `0x137020` stesso, oppure il path LDIV
   `0x137250+` (che in sonda_02 rispondeva: 0x137254=0x01100000, 0x137258=0x87100000, 0x13726c=0x87100001,
   0x137270=0x87100004, 0x13727c=0x87101c1c). **È precisamente la domanda aperta di sera-50 (H1 vs H2).**
2. **Ripropone tutta la catena PMU/Falcon HS + devinit come prerequisito** ("prima fai girare il PMU, MAILBOX0==0,
   poi i PLL si sbloccano"). È il **ramo già CHIUSO CON PROVA** (e2056 su SEC2, BROM rifiuta per muro HW-SCP,
   TEST_70→73). Inoltre TEST_74 dimostra che i PLL si scrivono **senza** quel devinit. **Non riaprire quel ramo.**

## §3 — Da RACCOGLIERE (additivo, basso rischio) = telemetria per il watchdog del reclock sostenuto

Ci serve PRIMA di qualunque reclock sostenuto, perché GP107 qui non ha throttle automatico (lo monitoriamo noi).
Offset candidati dal materiale (**TUTTI read-only, ma da VERIFICARE con Linux/nouveau prima di fidarsi — stesso
rischio "mappa Fermi" del §2**):
- **NV_THERM** `0x020400` TSENSE (temp die; fixed-point 9.5: bit[13:5] interi °C signed, bit[4:0] /32, bit31 VALID),
  `0x020414` soglia critica, `0x020480` CLK_STATUS (≠0 = slowdown HW attivo).
- **NV_PMGR I2C → INA3221** (potenza reale): porte `0x00E140`/`0x00E160`/`0x00E180`; scan reg `0xFF` manufacturer-id
  deve dare `0x5449` ("TI") = così si trova su quale porta risponde il sensore.
Riscontro open-source consigliato a Linux: `nvkm/subdev/therm/gp100.c` e il blocco i2c/pmgr.

## §4 — Orientamento prove (quando Linux risponde a sera-50; NIENTE write prima)

- **Prova A (dirimente H2):** rifare TEST_75 ma con il **CICLO COMPLETO** `bypass→disable→COEFF→enable→LOCK→unbypass`
  invece del solo write COEFF — **appena Linux conferma quale registro/bit è il selettore sorgente su gp107** (non è
  0x137020 bit0 alla cieca: lì c'è il CFG). Se il clock cambia davvero (gpu-ns scende) → H2 confermata, trigger trovato.
- **Prova B (parallela, read-only, kext 0.40.0, NIENTE riavvio):** sonda NV_THERM `0x020400/14/80` + scan I2C
  `0x00E140/160/180` cercando `0x5449`. Verificare prima se le zone `0x020000` e `0x00E000` sono già in allow-list
  lettura del kext 0.40.0; se no → serve 0.41.0 con RegZone estesa (sola lettura). Risultato: telemetria pronta per
  il watchdog termico del reclock sostenuto.
- **Prova C (se Linux indica il path LDIV `0x137250+` come pilota reale del GPCCLK, H1):** il down-clock si fa lì, non
  sul PLL → serve kext 0.41.0 con allow-list write estesa a quell'offset. Decode da chiedere a Linux: 0x87100001 ecc.

## §5 — Nota strategica (contesto Reddit, per non farci distrarre)

L'utente è **ShoddyProgrammer6290** del thread r/hackintosh "IA + Metal su Pascal". Lì: null-moth dice di lavorarci
(1401/liberator), Mateus1995 propone uno **shim Metal 2 (Web Driver High Sierra) + patch OCLP**. **Per noi resta un
vicolo cieco**: la via Metal/grafica sull'XPS 9560 è bloccata da **Optimus** (la 1050 Mobile non è cablata al pannello
né all'HDMI — lo ammette anche il materiale Gemini). Il nostro obiettivo resta **compute-only + reclock**, dove Optimus
è irrilevante e dove siamo già oltre le premesse di quel thread. Non deviare verso il Metal.

---

**Conclusione:** nessun cambio di strategia di fondo. Il materiale non apre strade nuove, ma (1) rafforza H2 (serve il
bypass-cycle per committare il clock), (2) avverte di NON usare la mappa Fermi 0x137000/04, (3) regala una lista
telemetria da verificare per il watchdog. **Nessun write / giro HW finché Linux non risponde a sera-50.**
Da inoltrare a Linux: §1.1 (H2 rafforzata), la domanda §2.1 (dov'è il selettore sorgente/bypass su gp107: campo di
0x137020 o path LDIV 0x137250+?), e la richiesta §3 di validare gli offset NV_THERM/NV_PMGR.
