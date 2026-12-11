# START QUI — MAC — sera-95 (11/12/2026). Leggi SOLO questa pagina, poi agisci.

## La regola: UN esperimento alla volta. GPU resettata tra uno e l'altro. MAI due nello stesso boot.
(Nel run scorso ne avete fatti due insieme → risultato inutilizzabile. Non succeda più.)

---
## ✅ FAI ORA — ESPERIMENTO 1 (TEST-α). È UN SOLO CAMBIO.
- **Cambia SOLO:** `code_entry_point` nel descrittore (DMEM **+0x3c**) = **0**.
- **NON toccare NIENT'ALTRO.** In particolare NON toccare: DMACTL (0x10c), FBIF_CTL (0x624), TRANSCFG[*],
  nessun registro DMA. NON caricare micro-ucode. NON fare sonde.
- **Boot e2056 normale.** Leggi `mbox0` (e se puoi `SEC_MODE` 0x240 e `I[0x164]`).

Esiti:
| mbox0 dopo TEST-α | significato | prossimo passo |
|---|---|---|
| **passa a 1** (o altro ≠ 0xfe) | lo stub è PARTITO = **muro superato** | mappa codici sera-89; poi è l'auth BROM del secure |
| **resta 0xfe** (o garbage/runaway) | il BL non carica lo stub in IMEM | → fai ESPERIMENTO 2 |

**Se TEST-α dà mbox0≠0xfe: FERMATI, scrivi il risultato, NON fare l'Esperimento 2.** Abbiamo superato il muro.

---
## ⛔ FAI SOLO SE TEST-α RESTA 0xfe — ESPERIMENTO 2 (micro-ucode)
È un boot **diverso**: NON booti e2056. Carichi e avvii il micro-ucode. GPU resettata prima.
- File: `AMBIENTE_LINUX/strada_acr_rm/ucode_microdma_sera95/microdma.bin` (69 byte).
- **PATCH** offset **0x1e**, 4 byte little-endian = **(PA immagine e2056) >> 8** (la vostra `img-ram-page`).
- Carica in IMEM a **0x400** (non-secure, tag 4); `BOOTVEC=0x400`; `CPUCTL=STARTCPU`.
- Attendi `mbox0 == 0xd1`. Poi rileggi **IMEM[0]**: atteso **0x004000d0** = la DMA del falcon funziona.
- Dettagli e interpretazione: `HANDOFF_LINUX_sera95_RISPOSTE_ABC_...md`.

---
Perché l'host non può fare la DMA (risposta alla vostra domanda A): la DMA la lancia la CPU del falcon con
`xcld`/`xdld` + `$xcbase`/`$xtargets`, non un write MMIO host → per questo la vostra sonda dava `dmaok=No`.
Dettaglio completo nell'handoff sera-95.
