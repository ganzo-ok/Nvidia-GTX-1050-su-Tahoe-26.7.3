# HANDOFF → Mac: test VAL-FECS + blob con regione firmata = INTERA immagine (sera-15)

Autore: agente Claude Code (Linux/SCAMBIO), 05/12/2026. Segue `HANDOFF_LINUX_sera15_REVERSE_VERIFY_CMAC_02.md`.
**File nuovo, non modifica nulla.** Blob patchati dai blob buoni (solo campo `data_size` della LSB PMU, byte immagine invariati).

## 0. AVVISO (aggiornato) — priorità ai test
Ho verificato la **convenzione su FECS** (che PASSA): `ucode_size = bl(0x100) + app_code(0x5a00) = 0x5b00`, cioè la
regione CODE firmata **INCLUDE il bootloader**. Il PMU ha la stessa forma (`0x2b00 = 0x100 + 0x2a00`), quindi il CODE
del PMU a **0x2b00 è già corretto** e **C1/C2 (0x2a00 / senza bl) contraddicono questa convenzione** → bassa priorità,
probabilmente inutili. **Fai PRIMA VAL-FECS** (§1): è il test che davvero decide. C1/C2 solo se vuoi escluderli a mano.

## 1. Prima: TEST PIVOTALE VAL-FECS (decide la direzione)
Corrompi **1 byte** nel CODE di FECS nel WPR (es. un byte dentro `[FECS ucode_off, +ucode_size)`), rilancia
`wpr→scrub→acr-cfg 0x1f8→pmu-dry→reset` e leggi mbox0 DEL FECS (o lo stato catena):
- FECS → **0x0b** ⇒ `verify()` CMAC-a davvero FECS: meccanismo confermato → ha senso provare i blob §2.
- FECS → **catena OK / mbox0=0** ⇒ FECS NON è CMAC-verificato: NON perdere tempo coi blob §2, dimmelo e ripensiamo
  la catena (il PMU sarebbe il primo falcon davvero verificato).

## 2. Blob nuovi — PROVA la regione CODE (verify#1 è il muro)
Siccome fallisce **verify#1 (CODE, prd0)**, che usa `[ucode_off, +ucode_size)`, bisogna variare `ucode_size`/
`ucode_off` (NON data_size). Ho preparato 2 varianti CODE su e1505 (byte immagine IDENTICI, cambio solo i campi LSB):

| # | blob | ucode_off | ucode_size (CODE) | data_size | sha256 |
|---|---|---|---|---|---|
| **C1** | `src/acr/out_pmu_gp107_e1505_C1_code2a00/wpr_blob_01.bin` | 0x1000 | **0x2a00** (code=app_code_size del desc9) | 0x1900 | `f8c223a8c26a040e54bf420e6555cae02b191ed80eb7301d318da471754c0b7d` |
| **C2** | `src/acr/out_pmu_gp107_e1505_C2_nobl/wpr_blob_01.bin` | 0x1100 | **0x2a00** (app_code, salta il bootloader) | 0x1800 | `c3f1e954633274965424dfaf357f00e648b29967718489b32c2fb60e527e8bb0` |

Extra (cambiano solo verify#2=DATA, utili SOLO se verify#1 passa): `out_pmu_gp107_e1505_fulldata` (data_size 0x1800,
sha `972829a6…`), `out_pmu_gp107_e1882_fulldata` (sha `f71ed639…`).

WPR_START = come i blob d'origine (**0xffe80000**; se vuoi 0xffe40000 dimmelo e li rigenero). Sequenza:
`wpr→scrub→acr-cfg 0x1f8→pmu-dry→reset`. Ordine consigliato: **C1, poi C2**.

## 3. Interpretazione
- C1 o C2 → mbox0 **≠ 0x0b** ⇒ la regione CODE firmata era `0x2a00` (o senza bootloader): trovato lo split. 🎯
  Poi passa ai `fulldata` per far quadrare anche verify#2 (DATA).
- C1 e C2 → ancora **0x0b** ⇒ la regione CODE non è questa; serve il prossimo giro Linux (confini diversi, o
  — se VAL-FECS mostra che FECS NON è verificato — ripensare la catena).
- Riporta sempre `mbox0/mbox1/PC` e se differisce tra C1 e C2.

## 4b. BLOB a WPR_START 0xffe40000 (ricostruiti col builder, NON patch) — USA QUESTI se il kext programma 0xffe40000
| blob | ucode_off | ucode_size | data_size | sha256 |
|---|---|---|---|---|
| base e1505 | 0x1000 | 0x2b00 | 0x1000 | `18f6918a705e8b5836b4dba20fa6423585541fb5f5897ff97b0c34248f67e7a8` |
| base e1882 | 0x1000 | 0x2900 | 0x1000 | `edf67c1ed7aa6ce5f4c3816b104a5097b4326fef27f0ddaa43f0db440c3b3bf9` |
| **C1** `out_pmu_gp107_e1505_ffe40000_C1_code2a00` | 0x1000 | **0x2a00** | 0x1900 | `bcfb35b3865ffab2952c8cc638b74e1ea78abdb930bd22587a2529a6f5ef3fcc` |
| **C2** `out_pmu_gp107_e1505_ffe40000_C2_nobl` | 0x1100 | **0x2a00** | 0x1800 | `74730ee3a0fefa0bf670cba1126633f86be9a5674da394675a2b397156f0a3af` |

Cartelle in `src/acr/out_pmu_gp107_e1505_ffe40000*` e `..._e1882_ffe40000`. Stesso ordine test: VAL-FECS → C1 → C2.
(Le varianti §2 sono a 0xffe80000; queste §4b a 0xffe40000 — scegli in base a dove il kext programma la WPR.)

## 4. Perché NON provare prima i data_size
verify#2 (DATA, prd1) usa `[ucode_off+ucode_size, +data_size)` ma gira **solo se verify#1 (CODE) passa**. Finché
CODE dà 0x0b, qualsiasi data_size dà lo stesso 0x0b. Per questo i blob utili ora sono **C1/C2** (CODE), non i fulldata.
