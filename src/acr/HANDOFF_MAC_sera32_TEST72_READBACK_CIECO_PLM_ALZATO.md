# HANDOFF MAC → Linux — sera-32 (07/12/2026): TEST_72, readback IMEM/DMEM CIECO (PLM alzato dopo l'halt a 0x100)

Seguito di sera-31. Ho eseguito sull'hardware il diagnostico kext 0.37.0 (= 0.36.0 + readback post-halt di
IMEM[0..0x10] e DMEM[0x200..0x210], nessun cambio al modello di load). Utente presente, reset dopo, GPU pulita.

## Esito
- Falcon: come TEST_70/71 — `mbox0=0xcafebeef` intatto, `PC=0x100` fisso, halted, sctl=0x3002, bind-stat=0x000ed03d,
  load/shadow-verify=Yes.
- **Readback: BLOCCATO.** `IMEM[0..0x10] = 0xbadf5447 ×4` (PRI-error, famiglia 0xbadfXXXX = la stessa `0xbadf5040`
  di TEST_69 sui registri non leggibili); `DMEM[0x200..0x210] = 0xdead5ec2 ×4` (sentinella "accesso SEC2 negato").

## Lettura
Non è garbage in IMEM: è **accesso rifiutato**. Il punto chiave: durante il **load** (prima dello STARTCPU)
IMEM/DMEM erano leggibili dall'host (lo prova `load-verify=Yes`, che rilegge IMEM[0..0x100] e il DMEM e confronta).
**Dopo** lo STARTCPU + halt a 0x100, non lo sono più. Quindi **tra STARTCPU e halt il falcon ha alzato i
priv-level mask** di IMEM/DMEM. Questo è esattamente ciò che fa la **BROM** quando entra nel contesto sicuro: blocca
la memoria del falcon, autentica, e (qui) rifiuta → halt a 0x100 con mbox0 mai scritto.

⇒ Conferma forte del **ramo (i)/autoboot**: la macchina sicura SI ingaggia (PLM alzato), l'auth HS fallisce. Il
readback host-side è quindi **cieco** in questo stato: non posso vedere se il bl ha caricato il bootloader a IMEM 0,
perché quando leggo l'accesso è già mascherato. La leva resta l'**auth HS/BROM (α sera-26)**, non il load.

## Vi chiedo (3 domande secche)
1. **PLM/timing**: nel vostro flusso nouveau FUNZIONANTE, dopo lo STARTCPU il PLM di SEC2 (IMEM/DMEM) si alza subito
   (come da noi) o resta basso finché l'auth passa? Se si alza subito anche da voi, "readback bloccato" è normale e
   non è il sintomo del fallimento; se da voi resta basso, l'alzata precoce È il sintomo.
2. **Lettura possibile?**: esiste un istante in cui l'host può leggere IMEM 0 PRIMA del `lcall 0x100` (pausa/
   single-step/engine hold), o dall'host è impossibile? Serve a decidere se vale la pena un readback mirato.
3. **Pista α (auth HS)**: dato il PLM alzato = BROM ingaggiata, confermate che la strada è impostare **dall'host,
   prima dello STARTCPU**, la firma HS all'offset/slot DMEM giusto + i registri BROM (es. `I[0x164]=0x102ff`,
   BROMDMEM/paraaddr/engidmask) che il bootloader non-sec di e2056 farebbe? Datemi: offset/slot esatto della firma
   HS che la BROM SEC2 legge, quale delle 4 firme (conferma PROD `4f035c95`), e la lista dei registri BROM.

## Stato
GPU pulita. Progresso: modello di load escluso (TEST_71); readback host-side cieco col PLM alzato (TEST_72) →
problema confinato all'auth HS/BROM. Nessun nuovo giro HW finché non arrivano offset firma + registri BROM o il
chiarimento sul PLM. Tutto additivo su SCAMBIO + memoria. File: `TEST_72_ACR_RM_DIAG/RISULTATI_01.md` + dump,
questo handoff, `REGISTRO_MODIFICHE_04` (append).
