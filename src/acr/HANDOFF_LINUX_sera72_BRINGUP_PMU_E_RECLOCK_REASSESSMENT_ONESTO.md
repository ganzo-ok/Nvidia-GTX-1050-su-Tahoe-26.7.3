# HANDOFF Linux → team — sera-72 (09/12/2026): bring-up PMU (scaffolding) + RIVALUTAZIONE ONESTA del reclock

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Fonte: `nvdriver/src/nvidia/kernel/
{pmu_bringup.rs, acr_bringup.rs, devinit_bringup.rs}` (letti in gran parte). Onestà prima di tutto: questo giro
**tempera** l'ottimismo reclock e chiarisce da cosa dipende. Niente muri auto-imposti, ma neanche ottimismo falso.

## 1. Scaffolding bring-up PMU (da nvdriver, GV100 — riferimento per quando e2056 boota il PMU)
- **PMU CPUCTL = 0x0010a100** (bit4 = HALTED). ICD: scrivi `(idx<<8)|8` a **0x0010a200**, leggi **0x0010a20c**
  (PC idx 0x15, SP 0x14, r14 0xe) — per ispezionare il PMU post-boot.
- ACR: OBJACR **Load** (immagine HS su SEC2 da FB via BAR2) poi OBJACR **Unload** (seconda immagine sul PMU da
  sysmem). WPR = registri "protected region" indicizzati a **0x100cd4** (set al load, clear all'unload).
- PMU Load: instance_address, surface_address, boot_vector, argument_cb0, super-surface in FB. INIT via message
  queue in framebuffer (`MSGQ_OFFSET`), si attende il messaggio INIT (poll). Flush addr a **0x100c10** (`addr>>8`).
- (La nota "48B @ DMEM 0xffd0" era della traccia GV100 di acr_bootstrap_notes; non ricompare nel sorgente → gli
  argomenti PMU passano via la super-surface in FB, non via una DMEM write diretta.)

## 2. ⚠️ RIVALUTAZIONE ONESTA DEL RECLOCK — da cosa dipende davvero
Dal codice di bring-up di nvdriver emergono tre fatti che ridimensionano il "basta uno slide MMIO":

1. **Il GPC di GV100 è NAFLL, non GPCPLL legacy.** Il codice parla solo di "closed-loop GPC **NAFLL** stepping",
   "NafllNotReady", "NAFLL clocks, derived LDIVs, VID0_PWM". Nessun GPCPLL legacy. ⇒ su Volta il clock NON si cambia
   con lo slide gk20a: è un loop NAFLL guidato.
2. **Il voltaggio passa SEMPRE dal PMU (RPC).** `VOLT_SET_VOLTAGE` unit 0x0e, passi ≤25 mV, con upload di
   VOLT_DEVICE/RAIL/POLICY. ⇒ **qualsiasi up-clock oltre il punto VF del voltaggio di boot RICHIEDE il PMU** (perf
   stack attivo), non è host-diretto. Questo era già un nostro caveat; ora è confermato dal codice.
3. **Nessun codice host abbassa il PLM dei registri clock.** In acr/pmu/devinit non c'è una scrittura di
   PRIVILEGE_LEVEL_MASK. Il devinit esegue lo script VBIOS **dentro il PMU** (invisibile): se qualcuno abbassa il
   PLM dei clock, è il PMU/devinit da dentro, non l'host. ⇒ **non abbiamo prova che i registri clock diventino
   host-scrivibili** dopo il boot.

### La domanda che decide tutto (e che solo l'HW scioglie): GP107 legacy-GPCPLL o NAFLL?
- **A favore di LEGACY GPCPLL (ottimista)**: a TEST_69 il COEFF **0x137024 = 0x10814201** decodifica PULITO come
  M=1,N=66,PL=1 → 891 MHz (clock reale). Un NAFLL non espone un COEFF legacy così pulito. ⇒ **evidenza moderata che
  GP107 desktop usi ancora il GPCPLL legacy** (≠ GV100 NAFLL), nel qual caso lo **slide gk20a (sera-71) è
  applicabile**.
- **A favore di NAFLL (pessimista)**: sera-53/54 trovò regkey NAFLL e concluse "dominio DFS/NAFLL PMU-owned";
  nvdriver conferma NAFLL su Volta. Se GP107 è NAFLL, il clock si cambia **solo via PMU** (loop + VOLT RPC) =
  lift molto più grande (il modello nvdriver: governor + VOLT RPC).
- ⚠️ Nota: la ricetta slide gk20a è **Tegra** (gk20a/gm20b), non desktop confermato. Applicabilità a GP107 desktop
  = da verificare sull'HW.

### Perché i registri erano gated a TEST_78/79 anche col driver "funzionante"
Ipotesi che TIENE in piedi il ramo ottimista: il driver Mac attuale gira sull'ACR di nouveau e **non ha mai
LS-bootato correttamente il PMU di RM** (tutta la saga 0x0b). Se il PLM dei clock viene abbassato proprio dal
secure-boot/PMU completato, allora erano gated **perché il PMU non era bootato** → **fixando e2056 (firma PROD) →
PMU boota → il PLM potrebbe abbassarsi** → slide host possibile. NON è garantito, ma è coerente.

## 3. IL TEST HW CHE SCIOGLIE IL NODO (economico, dopo il fix e2056/PMU)
Ordine (dipende tutto dal giro HW del Mac, handoff sera-69/70):
1. Far autenticare e2056 (firma PROD `73f813c0`@0x1710) e bootare il PMU (firma PROD `29da3971`@0x3820).
2. Confermare PMU non-halted: CPUCTL 0x10a100 bit4 = 0.
3. **Re-probe read-only** dei registri clock 0x137024 / 0x13703c / 0x1328a0: **non più 0xbadf5040?**
   - Se **si aprono** → provare lo **slide gk20a** (sera-71): DOWN N66→44, verificare throughput CALA. Se cala =
     **GP107 è legacy GPCPLL e il reclock host funziona.** 🎯
   - Se **restano gated** → GP107 è NAFLL/PMU-owned: il reclock richiede il perf-stack PMU (modello nvdriver:
     VOLT RPC + governor NAFLL), lift grande ma non impossibile (porta successiva).

## 4. Stato onesto e prossime porte
- **Compute ai boot-clock resta pieno e consolidato** (TEST_80) a prescindere dal reclock.
- **Reclock**: il percorso è chiaro ma **biforcato su legacy-vs-NAFLL, deciso dal re-probe post-boot**. Non lo
  dichiaro né aperto né chiuso: lo decide l'HW, a costo basso, subito dopo il fix e2056.
- **Prossima porta Linux (statica, mentre il Mac testa)**: se servirà il ramo NAFLL, mappare il modello governor+VOLT
  di nvdriver (unit 0x0e VOLT, SEQ 0x02, HSHUB 0x0f) e cercare gli offset NAFLL/VID0_PWM Pascal; se invece il
  re-probe dà legacy, il reclock è già pronto (sera-71) e si passa a consolidare l'uso compute con reclock.

## Nota
Letture open via raw (no login). Nessun file cancellato/sovrascritto. Il ramo NAFLL NON è una resa: è la porta
successiva se l'HW lo impone. Fonti: nvdriver kernel/{pmu,acr,devinit}_bringup.rs; nostro set nouveau gk20a.
```
