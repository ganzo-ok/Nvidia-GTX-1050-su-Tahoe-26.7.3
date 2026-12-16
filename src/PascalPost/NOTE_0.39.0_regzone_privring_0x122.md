# NOTE kext 0.39.0 — RegZone read-only 0x122000-0x122200 (priv-ring SYS error status)

**Data:** 07/12/2026 (sera-41→42). **Build sha:** `f964205f2d498225fdec28096e0e07a2475223b086028a7ac8b2a8b6227bff60`,
CFBundleVersion **0.39.0**. **Source:** `PascalPost_39.cpp` (= `PascalPost_38.cpp` + UNA riga nell'array `kRegZones`).
**Compila pulito, kext in `out_39/`.**

## Perché
Linux sera-40: il fault `0xbadf5040` letto nella sonda GPCPLL = `>>8 = 0xbadf50 = CLIENT_ERR` (il registro esiste ma
è protetto/gated), NON "mappa sbagliata". Per **classificare** i fault serve leggere lo **stato errore del priv-ring
SYS**: `0x122120 (ADR)`, `0x122124 (WRDAT)`, `0x122128 (INFO → PRIV_LEVEL bit21:20)`, `0x12212c (CODE)`. Questi
offset stanno in `0x122xxx`, FUORI dalle zone ammesse dal kext 0.38.0 (c'è `0x120000-0x121000` ma non `0x122xxx`).

## Cosa cambia 0.39.0 (= 0.38.0 + 1 RegZone, SOLA LETTURA)
In `kRegZones` (PascalPost_39.cpp) aggiunta: `{ 0x122000, 0x122200 }`. Nient'altro. `reg-leggi` (selettore 10,
read-only, già esistente) ora può leggere i 4 registri di stato errore. **NESSUNA scrittura abilitata, nessun PMU,
nessun cambio al resto** (resta tutto 0.38.0: arm164, readback, acr, compute...).

## Come usarlo (TEST_69 sonda_03)
Dopo un accesso che faulta (es. `reg-leggi 0x137000`), leggere SUBITO `0x122120` (4 parole = ADR/WRDAT/INFO/CODE)
**senza altri accessi PRI in mezzo** (che sovrascriverebbero il latch). Decodifica CODE = valore>>8:
`0xbadf50`=CLIENT_ERR (protetto/gated), `0xbadf11`=DECODE (registro assente/mappa sbagliata), `0xbadf13`=FLOORSWEEP
(unità disabilitata). PRIV_LEVEL da INFO (0x122128) bit21:20 = livello richiesto dal registro.

## Decisione che abilita
- CLIENT_ERR sul GPCPLL (0x137000) + GPCPLL 0x137020/24 leggibili a livello 0 → probabile che il **write** al PLL
  sia PLM-bloccato come il PMU-LS (ramo write si chiude, resta la telemetria). Da confermare con PRIV_LEVEL.
- DECODE → mappa ancora sbagliata (ma 0x137020/24 rispondono, quindi quasi escluso lì).

## File
- `src/PascalPost/{PascalPost_39.cpp, build_39.sh, Info_39.plist, sostituisci_kext_39.sh (OLD atteso 0.38.0=97d4f27d,
  NEW 0.39.0=f964205f, snapshot EFI_test_51), NOTE_0.39.0_regzone_privring_0x122.md}`, `out_39/`.
- Runner HW: `TEST_69_CLOCK_PROBE/sonda_03.sh`.

## Prossima mossa HW (utente presente per sudo, UNA sola sessione su GPU)
1. `bash src/PascalPost/sostituisci_kext_39.sh`  → riavvio nella EFI di test
2. `IO_SONO_LUTENTE_PRESENTE=si bash TEST_69_CLOCK_PROBE/sonda_03.sh`
3. leggere CODE (0x12212c) + PRIV_LEVEL (0x122128) → classifica fault → handoff a Linux.
