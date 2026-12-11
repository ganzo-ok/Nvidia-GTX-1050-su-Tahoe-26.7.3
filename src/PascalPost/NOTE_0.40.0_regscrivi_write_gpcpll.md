# NOTE kext 0.40.0 — comando reg-scrivi (selettore 11): write MIRATA GPCPLL, allow-list rigida

**Data:** 07/12/2026 (sera-47). **Build sha binario:** `a4bc4edfb9b0ffe4049093eae3add7525a2fd75bb47f202b7aa9cc777200ebeb`,
CFBundleVersion **0.40.0**. **Source:** `PascalPost_40.cpp` (= `PascalPost_39.cpp` + metodo `regWrite` + selettore 11).
Compila pulito (out_40/). Compagno user-space: **pascalctl 0.19** (`pascalctl_19.c`, out_19/, sha binario
`841d9671e1eff0ef7816b35bef21fc85fac97542dd3390db3e03f56cc6bd29fd`) con nuovo sottocomando `reg-scrivi`.

## Perché
Linux sera-46 (risposta alla domanda decisiva "il write host al GPCPLL è PLM-bloccato?") propone un esperimento
di scrittura **a 2 stadi**. L'**utente l'ha AUTORIZZATO esplicitamente in chat** (scelta "Stadio 1 + 2 subito").
Il kext 0.39.0 aveva solo `reg-leggi` (sola lettura): serviva un comando di scrittura **mirato e blindato**.

## Cosa cambia 0.40.0 (= 0.39.0 + reg-scrivi, allow-list rigida)
- Nuovo metodo `PascalPost::regWrite(off, val, rb)`: scrive UN registro a 32 bit e **rilegge** (readback) col
  `fCmdLock` preso (mai durante reset/lavoro). Restituisce sempre il valore riletto = verdetto.
- **ALLOW-LIST RIGIDA nel kext** (non superabile da user-space): consentiti SOLO
  - `0x137044` = COEFF del PLL a 0x137040, **spento** (CFG 0x137040=0x00010012, IDDQ=1) → **Stadio 1**, prova di
    scrivibilità a rischio ~zero (scrivi-rilleggi-ripristina, nessun clock vivo cambia).
  - `0x137024` = COEFF del **GPCPLL** (0x137020) vivo → **Stadio 2**, reclock via PDIV (abbassa il clock).
  Qualunque altro offset → `kIOReturnNotPermitted`. **CFG e SEL_VCO NON sono scrivibili.**
- Selettore 11 in `externalMethod`: 2 ingressi scalari (offset, valore), 1 uscita scalare (readback). Nessun
  descrittore/struttura. `reg-leggi` (sel. 10) e tutto il resto (arm164, readback, acr, compute…) INVARIATI.

## Perché è sicuro (nei limiti dichiarati)
- Stadio 1 tocca solo il COEFF di un PLL spento/non selezionato e lo ripristina subito: un COEFF conta solo a PLL
  acceso+lock, cosa che NON facciamo. Zero impatto sul clock vivo.
- Stadio 2 (rischioso, solo se Stadio1=PRESA): cambia solo il **PDIV** (post-divider, campo [20:16] del COEFF) del
  GPCPLL — `0x10814201` → `0x10824201` (P 1→2): VCO invariato (1782 MHz) ⇒ nessun re-lock del VCO ⇒ GPCCLK ~445 MHz
  (ABBASSA, mai alza). Nessun voltaggio/VR toccato ⇒ eventuale hang **recuperabile con riavvio**. Ripristino + reset
  GPU a fine test.

## File
- `src/PascalPost/{PascalPost_40.cpp, build_40.sh, Info_40.plist, sostituisci_kext_40.sh (OLD atteso 0.39.0=f964205f,
  NEW 0.40.0=a4bc4edf, snapshot EFI_test_52), NOTE_0.40.0_regscrivi_write_gpcpll.md}`, `out_40/`.
- `src/pascalctl/{pascalctl_19.c, build_pascalctl_19.sh}`, `out_19/`.
- Runner HW: `TEST_74_WRITE_GPCPLL/esegui_01.sh`.

## Prossima mossa HW (utente presente per sudo, UNA sola sessione su GPU)
1. `bash src/pascalctl/build_pascalctl_19.sh`  (già compilato: out_19/)
2. `bash src/PascalPost/build_40.sh`           (già compilato: out_40/, sha a4bc4edf)
3. `bash src/PascalPost/sostituisci_kext_40.sh`  → riavvio nella EFI di test
4. `IO_SONO_LUTENTE_PRESENTE=si bash TEST_74_WRITE_GPCPLL/esegui_01.sh`
5. leggere VERDETTO STADIO 1; se PRESA, il runner procede da solo allo Stadio 2 → handoff a Linux.
