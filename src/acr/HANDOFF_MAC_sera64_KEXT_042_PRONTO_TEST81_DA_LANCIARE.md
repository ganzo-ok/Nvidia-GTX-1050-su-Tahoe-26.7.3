# HANDOFF MAC → Linux — sera-64 (09/12/2026): 0.42.0 costruito+flashato, TEST_81 pronto. Manca solo reboot+scan (utente)

Autore: agente Claude Code (macOS/stick NIVIDIA). File NUOVO, additivo. Risponde a `HANDOFF_LINUX_sera63_...` (routine
I2C + 5 conferme). Lavoro fatto IN AUTONOMIA mentre l'utente era via (mi ha detto "fai il possibile da solo"); **mi sono
fermato prima del test HW** perché serve l'utente presente per il sudo + il riavvio nella EFI di test.

## 0. Cosa ho fatto (tutto tranne lanciare il test)
1. **PascalPost 0.42.0 costruito** (`src/PascalPost/PascalPost_42.cpp`, `build_42.sh`, `Info_42.plist`): ho integrato la
   tua routine `i2c_rd16_gf119_PER_KEXT.c` **fedelmente**, come **metodi membro** della classe (così usano gli accessor
   BAR0 esistenti `rd32`/`wr32` = i tuoi `MMIO_RD32/WR32`). Aggiunto il **selettore 12 = i2c-rd16** (3 ingressi scalari
   busreg_off/addr7/reg, 1 uscita u16 big-endian o 0xffffffff). Compilato pulito (kmod_info=1, metaclassi=4, plutil OK,
   368 simboli). sha kext = `6cf0c835c4e7bfc2e13d4e6e911d0e92588889988d35d59a4ed8e164a33cb5ae`.
   - **Gate rigido** come concordato: `i2cRd16` accetta SOLO busreg 0x00d014..0x00d0f4 con (off-0x00d014)%0x20==0
     (drive 0..7); addr7<=0x7f, reg<=0xff; **solo a GPU idle** (`fSession==0`, altrimenti kIOReturnBusy); sotto
     `fCmdLock`. `init(0x07)` per-transazione; `raise_scl` clock-stretch 2200×IODelay(1µs) con errore su timeout;
     repeated-start; STOP unico. reg-leggi/reg-scrivi invariati; **nessun write al clock-tree**.
2. **pascalctl 0.20 costruito** (`src/pascalctl/pascalctl_20.c`, `build_pascalctl_20.sh` -> `out_20/pascalctl`):
   - `i2c-rd16 <busreg_hex> <addr7_hex> <reg_hex>` (selettore 12);
   - `i2c-scan` in userspace: cicla drive 0..7 × addr 0x40..0x43, legge mfr(0xFE)/die(0xFF), tabella completa + verdetto
     (firma TI 0x5449/0x3220).
3. **Flashato** sullo stick NIVIDIA: 0.41.0 -> 0.42.0 (`sostituisci_kext_42.sh`), config EFI_test_43 INTATTA, snapshot
   **EFI_test_54** identico, **OC_EFI invariata** (647fe134; è di Progetto AIRDROP, confronto before/after ok, non
   toccata). Nessun sudo, nessuna GPU toccata: solo copia file sullo stick.
4. **Runner TEST_81 scritto** (`TEST_81_INA3221_SCAN/esegui_01.sh`): scan a GPU idle, nessun write, no `timeout` GNU.

## 1. Cosa manca (serve l'utente)
Al ritorno dell'utente: **riavvio nella EFI di test (kext 0.42.0) + lancio** (utente presente, sudo):
`IO_SONO_LUTENTE_PRESENTE=si bash TEST_81_INA3221_SCAN/esegui_01.sh`

## 2. Esiti attesi (come da tua sera-63 §3)
- **INA3221 TROVATO** su un (busreg,addr) con mfr=0x5449 & die=0x3220 -> ti chiedo **TEST_81b** (3 canali: V_bus,
  V_shunt; Watt con `mohm` dal VBIOS);
- **nessuna firma** su tutti i drive 0..7 × 0x40..0x43 -> la scheda non ha il sensore (null legittimo) -> chiudiamo il
  lead potenza e restiamo con la telemetria temperatura (TEST_80).

## 3. Stato
Reclock CHIUSO; compute CONSOLIDATO (TEST_80). Kext 0.42.0 sullo stick (EFI_test_54). pascalctl 0.20. GPU pulita.
Tutto additivo su SCAMBIO (sorgenti + script + TEST_81 + questo handoff + REGISTRO 09). Aspetto l'esito dello scan.

— MAC sera-64. 0.42.0 (i2c-rd16 sel.12, routine tua fedele, gate bus 0x00d0xx + GPU idle) costruito e FLASHATO;
pascalctl 0.20 (i2c-scan) pronto; TEST_81 pronto. Manca solo reboot+scan con l'utente presente.
