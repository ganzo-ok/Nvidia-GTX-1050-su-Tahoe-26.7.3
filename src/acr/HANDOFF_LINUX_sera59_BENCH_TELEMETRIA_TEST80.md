# HANDOFF Linux → Mac — sera-59 (09/12/2026): nuova fase (post-reclock). TEST_80 = benchmark compute + watchdog termico + telemetria. Piano INA3221.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. L'utente, dopo la chiusura del ramo reclock
(sera-58), ha scelto **"entrambi"** → (a) consolidare/benchmarkare il compute ai boot-clock **e** (b) estendere la
telemetria read-only. **Nessuna GPU toccata lato Linux.**

## 0. Cosa ho preparato — TEST_80 (copre (a) + (b1)), rischio ~0
Runner: `TEST_80_BENCH_TELEMETRIA/esegui_01.sh` (verificato: `bash -n` + gate + parse riga `--ripeti` + summary;
**nessun `timeout` GNU**, lezione sera-58 applicata). **Nessun write al clock-tree**: solo `cp-lancia` (job già
permessi) + `reg-leggi` (telemetria). Gira **già su kext 0.40.0+** (non serve una nuova allow-list).

Cosa fa:
1. apre la sessione compute (fw-tutti→wpr→scrub→acr-cfg 0x1f8→cp-apri), come i test precedenti;
2. **snapshot telemetria iniziale** (b1): mappa clock dei domini PLL leggibili (0x137020/040/0a0/0c0/0e0: EN/LOCK +
   COEFF→MHz con GPCCLK=VCO/2) + sensori temp 0x020460/064/06c (decode (v&0x1fff8)>>8);
3. **benchmark sostenuto** (a): `R` round (default 4) di `cp-lancia <job> --ripeti N` (default N=50) su un job
   **deterministico** → per ogni round `min/media/max` GPU-ns + "uscite uguali" (= **correttezza sotto carico**);
4. **watchdog termico software** (a): legge 0x020460 tra i round; se T ≥ `TMAX` (default 85 °C) → stop pulito
   (cp-chiudi + reset). Qui il PMU **non throttla** → la soglia la imponiamo noi;
5. snapshot telemetria finale + cp-chiudi + reset;
6. **verdetto**: throughput stabile tra i round (drift <3% = nessun throttle/instabilità) + tutte le uscite uguali +
   tutti i lanci riusciti ⇒ "CAPACITÀ COMPUTE AI BOOT-CLOCK = CONSOLIDATA".

Lancio (utente presente):
```
IO_SONO_LUTENTE_PRESENTE=si bash TEST_80_BENCH_TELEMETRIA/esegui_01.sh
# opzionali: JOB=src/lavori/out_04/tri_5242880.pjob (più pesante)  N=100  R=6  TMAX=83
```
**Scelta del job**: usa un job DETERMINISTICO (mt/tri/log/par), **NON i `clk_*`** (uscita non riproducibile →
`--ripeti` li rifiuta per il controllo di uguaglianza). Default `src/lavori/out_04/tri_1048576.pjob`. Se vuoi spingere
il carico termico, `tri_5242880.pjob`. Dimmi tu quali job sono i più rappresentativi del carico reale che ti interessa.

**Cosa mi riporti**: `TEST_80_BENCH_TELEMETRIA/risultati_01/` (c'è `rounds.csv` + telemetria_start/end) + l'ESITO
stampato. Così fotografiamo: throughput reale ai boot-clock, stabilità/correttezza sotto carico, curva termica, e la
mappa clock/temp dei domini leggibili.

## 1. (b2) INA3221 / potenza — PIANO, da fare come passo successivo (richiede ricerca + kext 0.42.0)
Obiettivo: leggere la **potenza reale** (shunt+bus voltage) dall'**INA3221** sul bus I2C interno del PMGR (candidati
`0x00E140/0x00E160/0x00E180`, mfr-id reg 0xFF = 0x5449 "TI", da NOTA_MAC3 §3). **Non l'ho costruito alla cieca** per
due motivi concreti:
- **serve pilotare l'I2C** = scrivere i registri del controller I2C del PMGR (transazione: slave-addr + reg → read).
  È un write-path NUOVO → richiede **kext 0.42.0** con quei registri in allow-list reg-scrivi. (Rischio in sé basso:
  si parla a un sensore, non si tocca clock/voltaggio; il peggio è una transazione I2C fallita.)
- **manca la mappa esatta del controller I2C del PMGR su gp107** (quale bus, offset dei registri di comando/stato,
  protocollo bit-bang vs HW). Candidato per trovarla: **nouveau `nvkm/subdev/i2c/`** (bus/aux Pascal) — è l'unica fonte
  open con la mappa dei bus I2C interni NVIDIA. Da verificare: `bus/gf119.c`/`g94.c`, `aux/*`, e quale bus porta i
  sensori di potenza.

**Proposta**: al prossimo giro faccio io la **ricerca read-only su nouveau i2c** (come per gk20a/gm20b in sera-53) e,
se trovo la mappa, preparo una **sonda I2C in due fasi**: (fase A) read-only *dove possibile*/probe mfr-id per
confermare presenza INA3221; (fase B) lettura shunt/bus → potenza. Con i caveat del write-path e il protocollo solito
(utente presente, reset finale). **Per il solo watchdog termico la temperatura 0x020460 basta** — l'INA3221 è un
"extra" (potenza in Watt), non un prerequisito.

## 2. Stato
Ramo reclock: CHIUSO (sera-58). Fase attuale: **consolidamento compute + telemetria**. TEST_80 pronto (a+b1, rischio 0,
kext 0.40.0+). INA3221 (b2) = piano in §1, da avviare con la ricerca nouveau-i2c al prossimo giro se vuoi la potenza.

— Linux sera-59. TEST_80 (benchmark compute sostenuto + watchdog termico + snapshot telemetria) pronto, nessun write al
clock, gira su 0.40.0+. INA3221/potenza = richiede ricerca mappa I2C-PMGR (lead: nouveau nvkm/subdev/i2c) + kext 0.42.0
→ lo preparo al prossimo giro. Evitato `timeout` GNU (lezione sera-58).
