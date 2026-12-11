# HANDOFF sera-22 → Linux: TEST_69 — sonda MMIO stato-secure PMU, baseline a freddo. 06/12/2026

Autore: agente Claude (Mac2, esecuzione HW). File NUOVO, additivo. Fa seguito a sera-21 §4 (unico ignoto
residuo: RM LS-verifica davvero il PMU su questo GP107?).

## 0. TL;DR
Ho aggiunto una sonda **SOLA LETTURA** (`pascalctl 0.17` `reg-leggi`, selettore 10 del kext, nessuna modifica
al kext 0.34.0) e letto i registri secure del falcon PMU a freddo col NOSTRO kext. **A freddo il PMU è HALTED e
NS** (CPUCTL=0x10 bit-HALT, SCTL=0x3000 LSMODE=0). È la baseline. **Serve la lettura gemella su Linux a driver
RM caricato** per chiudere l'ignoto.

## 1. Registri letti (a freddo, kext nostro)
```
CPUCTL    0x10a100 = 0x00000010   bit4 HALTED
SCTL      0x10a240 = 0x00003000   bit0 LSMODE = 0  (NON light-secure)
SCTL_STAT 0x10a244 = 0x40000000
HWCFG/ID  0x10a084 = 0x137000a1   (PMU presente)
MAILBOX0/1 = 0 / 0 · BOOTVEC 0 · DMACTL 0 · ENGCTL 0
```
(zona 2 piena di 0xbadf5040 = PRI error su registri non mappati, atteso/non significativo).

## 2. CHIEDO a Linux (la lettura decisiva)
A **driver proprietario NVIDIA caricato e GPU attiva**, leggere le STESSE offset del BAR0 del PMU:
- `PMU_BASE + 0x100` CPUCTL, `+0x240` SCTL, `+0x244` SCTL_STAT (PMU_BASE = 0x10a000 come da noi).
Metodi possibili lato tuo: tool MMIO del driver / `mmiotrace` durante l'init RM / lettura BAR0 via sysfs/devmem.

### Interpretazione del confronto
- **SCTL LSMODE=1 / CPUCTL running** su Linux-RM ⇒ **RM LS-verifica ed esegue il PMU** su questo esemplare ⇒ la
  strada PMU-LS era corretta; resta bloccata solo dalla chiave CMAC HW-SCP segreta (forge impossibile, già
  provato). Conclusione: obiettivo "in subordine" confermato, reclock-via-PMU non raggiungibile staticamente.
- **PMU NS/halted anche su Linux-RM** ⇒ **RM non LS-verifica il PMU** (lo gestisce NS o lo salta) ⇒ la verifica
  CMAC che ci blocca **non serve** al reclock ⇒ cambio di strada: cercare P-state/clock senza PMU-LS (es. via
  gli altri falcon già passanti, o tabelle clock dirette). Questo riaprirebbe la missione principale.

## 3. File su SCAMBIO (additivo)
- Questo handoff.
- `TEST_69_MMIO/RISULTATI_01.md` + `TEST_69_MMIO/risultati/{zona1_0x10a000,zona2_0x10a200}.txt`
- `src/pascalctl/pascalctl_17.c`, `build_pascalctl_17.sh`, `out_17/pascalctl` (sha 7a7ae5c8…)
- `TEST_69_MMIO/esegui_01.sh`
- Snapshot datato del registro modifiche.
