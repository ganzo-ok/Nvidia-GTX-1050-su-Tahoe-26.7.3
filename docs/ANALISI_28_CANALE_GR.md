# Analisi 28 – Primo canale sul motore GR (PascalPost 0.21.0, `test grch`)

25/11/2026 · Solo lettura: traccia `TEST_25`, sorgenti nouveau (`AUDIT_SRC_01/02`), intestazioni pubbliche NVIDIA `clc1c0.h`/`clc06f.h`. Nessun comando GPU. Parte da Test 28 (golden) e dal canale LCE2 già collaudato (Test 13–16).

## 1. Cosa si vuole provare
Che un canale sulla **runlist 0** faccia eseguire al motore GR un metodo della classe **compute `0xC1C0`** (`PASCAL_COMPUTE_B`): la scrittura di un semaforo da parte del GR. Nessun programma, nessun disegno.

## 2. Contesto del canale (dalla traccia e da `gf100_gr_chan_bind`)
| Voce | Valore |
|---|---|
| Contesto | copia dei `0x62400` byte golden a VA **`0x377000`** (stessa VA della traccia), PTE privilegiata (`gk104_ectx_ctor`) |
| `istanza+0x210` / `0x214` | `0x377004` / 0 |
| Lista MMIO | VA **`0x19000`**, PTE privilegiata; **33 coppie** ricavate dalla traccia (`0x40800C`…`0x41BEFC`) |
| Campi del contesto | `0x10` = 33 (coppie), `0x14` = `0x19000`, `0x18` = 0, `0x1C` = 1, `0x20`/`0x28`/`0x2C`/`0xF4`/`0xF8` = 0 |

## 3. Canale
- VMM: le stesse tabelle del golden (VA 0–6 MiB), più VA `0x500000`–`0x503FFF` per GPFIFO, pushbuffer e semafori (VRAM `0x03008000`–`0x0300FFFF`, zona già riservata dal kext 0.20.0).
- Istanza con RAMFC come nel Test 14 (`gk104_chan_ramfc_write`), chid 0, USERD via BAR1 (`0x002254`).
- Runlist: voce TSG `0x0600E000 | id` e voce canale (`chid`, `istanza >> 12`); `0x002270`, `0x002274 = (0 << 20) | 2`; runlist 0, `runq` 0. La traccia ha la stessa voce TSG (`0x0600E000`).
- `0x800000` = `0x80000000 | istanza>>12`; `0x800004`: campo runlist (bit 16–19) = 0 e start (`0x400`).
- PBDMA 0 **e** 1: maschera `0x04013C`/`0x04213C` e interrupt puliti (il canale può andare su uno dei due).

## 4. Pushbuffer (due kick)
1. **Solo host:** semaforo rilasciato dall'host (slot 0). Prova che runlist, PBDMA e GPFIFO funzionano senza coinvolgere GR.
2. **GR:** `SET_OBJECT` `0xC1C0` sul sottocanale 1; `NO_OPERATION` (`0x100`); `WAIT_FOR_IDLE` (`0x110`); `SET_REPORT_SEMAPHORE_A..D` (`0x1B00`, 4 parole: alto, basso, valore, `0` = RELEASE, 4 parole, quindi con timestamp) sullo slot 1.
Il sottocanale 1 per il compute è la convenzione usata dai driver; non è verificato sulla scheda.
Ogni attesa max 2 s. Se il kick 1 fallisce non si fa il 2.

## 5. Esiti
| Esito | Significato |
|---|---|
| slot 0 e slot 1 con i valori giusti | il GR ha eseguito un metodo compute |
| slot 0 sì, slot 1 no | il cambio di contesto o il metodo GR fallisce: guardare `0x409C18`, `0x400100`, `0x400108`, fault unità 0 (`0x2800`), `0x002640` |
| slot 0 no | runlist o PBDMA: `0x003080`/`0x003084`, `0x040108`, `0x042108`, `0x800004` |

In ogni caso il kext prova a fermare il canale e poi serve `reset`.

## 6. Precheck (dopo il golden, nello stesso comando)
Golden riuscito; `0x002640`: busy e fault spenti; `0x002630` bit 0 = 0; `0x003080`/`0x003084` & `0xE000` = 0; `0x002284` senza bit 20; `0x800004` del chid 0 senza start; `0x00259C` = 0; `RUNQ_MAP` 0 e 1 con bit 0 (valgono anche dopo il POST). Il bit 12 di `PMC_ENABLE` deve essere acceso.
Se uno fallisce, non si scrive nulla nella FIFO.

## 7. Inoltre nel kext 0.21.0
`test golden` stamperà **tutte** le parole diverse (fino a 40, in due proprietà), per classificare le 9 non elencate.

## 8. Non verificato / rischi
- Nella traccia il canale GR (chid 2) è stato attivato **prima** del golden e riagganciato dopo (`0x210` = `0x377004`, con `0x2630` e `0x2634`): qui il canale nasce dopo. Dal codice è equivalente, ma non è provato.
- Le 25 parole diverse del golden potrebbero contare solo quando si usa il contesto.
- FECS cambia contesto da solo, senza interrupt del processore: assunzione basata sul codice.
- Non prova calcolo né disegno. Un errore può bloccare GR: `reset`, altrimenti spegnimento completo. La HD 630 non dipende dalla GTX.

## 9. Passi
Kext 0.21.0 (`test grch`, id 12), pascalctl 0.9, tabella dei 33 valori MMIO generata dalla traccia, Test 29. Poi: un vero programma compute.
