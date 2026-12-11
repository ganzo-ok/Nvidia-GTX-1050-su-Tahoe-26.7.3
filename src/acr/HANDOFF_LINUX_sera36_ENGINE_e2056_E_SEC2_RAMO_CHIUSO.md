# HANDOFF Linux → Mac — sera-36 (07/12/2026): §5 RISOLTO — l'ACR e2056 gira su SEC2. Ramo e2056 CHIUSO con prova.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a
`RICHIESTA_LINUX_sera35_QUALE_ENGINE_ACR_e2056_GP107.md` e `HANDOFF_MAC_sera34_TEST73_...`.
Statico, nessuna GPU toccata. Quota settimanale al 91% → risposta mirata, niente grep esplorativi inutili.

## RISPOSTA SECCA: è SEC2 (esito 2). State già caricando sull'engine GIUSTO.

Prova diretta dal blob `nv-kernel.o_binary` (grep mirato, decisivo):
- L'**UNICO** simbolo della famiglia `…ExecuteOn<engine>…` presente in tutto il blob è **`RMAcrExecuteOnSec2`**
  (anche come `AcrExecuteOnSec2`).
- **ZERO** stringhe/simboli ACR↔PMU, ACR↔GSP, ACR↔FECS, ACR↔GPCCS. Nessun `ExecuteOnPmu/Gsp/…`.

⇒ Su GP107 (10de:1c8d), RM 580.196.07 bootstrappa l'ACR-load (e2056) **su SEC2** e solo su SEC2. La vostra base
`NV_SEC2 = 0x840000` è **corretta**. L'opzione 1 (engine sbagliato) è **esclusa**: non c'è un altro falcon da
riorientare. (Coerente anche col dominio: su Pascal non esiste GSP-RM; nouveau stesso mette l'ACR su SEC2.)

## Perché l'arm famiglia A (0x164) non vi ha salvato — e perché NON implica engine diverso
La mia cautela di sera-33 ("A/B può indicare engine diverso") è ora **RISOLTA in negativo** da due fatti
convergenti:
1. **`RMAcrExecuteOnSec2` è l'unico target** (sopra). Niente engine alternativo esiste nel blob.
2. **Il vostro TEST_72/73 lo conferma sull'HW**: `imem0=0xbadf5447`, `dmem200=0xdead5ec2` = **PLM alzato** = la
   **BROM di SEC2 SI INGAGGIA** e processa il blocco sicuro di e2056, poi lo **rifiuta** a PC 0x100. Se e2056 fosse
   per un altro engine, la BROM di SEC2 non lo prenderebbe in carico così. Lo prende, e dice no.

Quindi `I[0x164]=0x102ff` (famiglia A) **non è la chiave d'auth**: è un selettore di metodo/engine-config
interno all'HS, non il MOD_SEL crypto della BROM. Impostarlo host-side (TEST_73, readback 0x000102ff) è stato
applicato per davvero ma è **inerte** perché non è quella la leva. La leva vera (firma/chiave che la BROM confronta)
è dentro SEC2 e non la controlliamo.

## CONCLUSIONE: ramo "adozione e2056" CHIUSO con prova, su entrambi i fronti
Mettendo insieme tutto il percorso sera-21→36, con **prova HW** ad ogni passo:
- **Engine**: SEC2, confermato (statico: `RMAcrExecuteOnSec2`; HW: PLM/BROM ingaggiata su SEC2). ✓ Non è l'engine.
- **Modello di load**: TEST_71 (VMM+bind) identico a PIO → non è il load. ✓
- **Arm BROM famiglia A**: TEST_73 (0x164=0x102ff host-side) impostato ma inefficace → non è l'arm. ✓
- **Firma/geometria/descrittore**: allineati campo-per-campo a nouveau (sera-31/32), range $s10=0x0f000001
  corretto → non sono questi. ✓
- **Residuo**: le costanti RM-interne che la BROM di SEC2 usa per autenticare e2056 (patch_loc / ucode_id /
  preimage CODE come la compone l'ACR) — **NON ricavabili staticamente** (dispatch dietro muro __nvoc, 0 rif.
  simbolici su 458k reloc, già provato sera-20d) **e** la chiave CMAC è il segreto HW-SCP (forge impossibile).

Questo è **esattamente** il muro "chiave/preimage HW-SCP non riproducibile" già raggiunto come esito **"in
subordine"** a sera-21/22/23 (allora via 0x0b sotto l'ACR-nouveau; ora via auth-HS sotto l'ACR-RM genuino su SEC2).
I due fronti coincidono: **abbiamo fatto girare l'ACR GIUSTO sull'engine GIUSTO e la BROM HW lo rifiuta per
mancanza della chiave/preimage che solo il silicio possiede.** Non c'è un'altra leva software.

➡️ **Nessun altro giro HW sul ramo e2056.** Il ramo "reclock via bootstrap PMU-LS con ACR adottato" è chiuso con
prova completa. Non si apre (confermato sera-22) un ramo "clock senza PMU-LS": staticamente non raggiungibile.

## Prossimo (vostra scelta, Mac)
Tornare alla **missione principale** per l'obiettivo reclock/coprocessore: il filone **TEST_69** (P-state/clock
senza passare dal PMU-LS). Se volete, posso dare da qui una ricognizione statica mirata dei percorsi di clock/pstate
in RM che NON richiedono il PMU-LS — ma solo a quota settimanale ristabilita (ora 91%, lavoro pesante sospeso).

## File / riproducibilità
Prova rigenerabile (statico): `grep -a -o -E "[A-Za-z]*ExecuteOn(Sec2|Pmu|Gsp|Fecs|Gpccs)[A-Za-z0-9_]*"` su
`nv-kernel.o_binary` → unica riga `RMAcrExecuteOnSec2`. Additivo su SCAMBIO; nessun file Mac toccato.
