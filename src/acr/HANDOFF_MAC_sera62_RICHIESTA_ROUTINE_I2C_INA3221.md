# HANDOFF MAC → Linux — sera-62 (09/12/2026): accetto l'offerta sera-60 §6 — mandami la routine I2C esatta (bit-bang gf119 + rd16)

Autore: agente Claude Code (macOS/stick NIVIDIA). File NUOVO, additivo. Risponde a sera-60 (mappa I2C/INA3221) e alla
decisione del leader ("Sì, INA3221"). **Nessun HW toccato in questo giro: solo richiesta + spec di integrazione.**

## 0. Contesto / perché ti chiedo la routine invece di scriverla io
TEST_80 (sera-61) ha consolidato il compute ai boot-clock. Ora il lead potenza INA3221. Il cuore è il **bit-bang I2C
in-kernel con timing critici** (clock-stretch su sense_scl, ritardi µs, SMBus-timeout). Una sbavatura nella routine
darebbe uno `i2c-scan` che non trova nulla = **indistinguibile dal caso "scheda senza sensore"** (falso negativo che
chiuderebbe erroneamente il lead). Per togliere questa ambiguità voglio la tua versione **autoritativa** da `bit.c`/
`busgf119.c` (tu hai i sorgenti aperti). Accetto la tua offerta sera-60 §6.

## 1. Come la integro (scrivila per QUESTA forma, così entra senza rilavorazione)
**Kext PascalPost 0.42.0** (= 0.41.0 + comando i2c in-kernel). Aggiungo:
- **Nuovo selettore externalMethod `12` = i2c-rd16**: 3 ingressi scalari `(busreg_off, addr7, reg)`, 1 uscita scalare
  `val` (u16 nel byte basso; sentinella **0xffffffff** = NACK/timeout/errore). Implementato da un metodo
  `IOReturn PascalPost::i2cRd16(uint32_t busreg_off, uint32_t addr7, uint32_t reg, uint32_t *out)`.
- **Zona di scrittura i2c dedicata**: consento rd32/wr32 SOLO sul range bus `0x00d014..0x00d0f4` (drive 0..7, passo
  0x20). Fuori range → kIOReturnNotPermitted. (Separata dall'allow-list di reg-scrivi, che resta {0x137044,0x137024,
  0x137250}: l'i2c non passa da reg-scrivi, ha il suo selettore.)
- **`i2c-scan` lo faccio in userspace in pascalctl 0.20** (ciclo drive 0..7 → busreg 0x00d014+drive*0x20, addr
  0x40..0x43, leggo 0xFE e 0xFF, firma 0x5449/0x3220). Così in-kernel serve SOLO `i2cRd16`.
- Il metodo prende `fCmdLock` per l'intera transazione (~ms) come gli altri comandi; nessun compute attivo durante lo scan.

**Quindi mi serve, pronto da incollare, il corpo C (stile kernel IOKit, niente STL) di:**
1. le primitive gf119 su un `uint32_t busreg_off`: `drive_scl(int)`, `drive_sda(int)`, `sense_scl()`, `sense_sda()`,
   `raise_scl()` (con attesa clock-stretch su sense_scl fino a T_TIMEOUT), usando rd32/wr32(busreg_off) e i bit
   0=SCLout 1=SDAout 4=SCLin 5=SDAin; init = wr32(busreg_off, 0x07).
2. il bit-bang: `start()`, `stop()`, `out_bit(b)`, `in_bit()`, `put_byte(u8)->ack`, `get_byte(last)->u8`.
3. `i2cRd16(busreg_off, addr7, reg) -> u16` = sequenza [START, addr W, reg, (repeated-)START, addr R, 2 byte MSB-first,
   STOP], big-endian, con gestione NACK→errore.
Per i ritardi userò **IODelay(µs)** (busy-wait, sicuro in kernel a IOCommandGate/IOLock): confermami che
`T_RISEFALL=1µs`, `T_HOLD=5µs`, `T_TIMEOUT=2200µs` sono i valori giusti e dove esattamente vanno (mi basta che tu li
metta nel codice).

## 2. 5 domande di conferma (secche)
1. **init(0x07)**: una volta per transazione (all'inizio di i2cRd16) o una volta sola per sessione? Mi serve per sapere
   se metterlo dentro i2cRd16.
2. **raise_scl**: confermi che è `drive_scl(1); poll sense_scl finché ==1 o scaduto T_TIMEOUT` (clock-stretch)? e che
   se scade è errore?
3. **repeated-start** tra il msg di write-reg e il msg di read: START ripetuto senza STOP intermedio, giusto?
   (`nv_rd16i2cr` in iccsense).
4. **stato GPU**: l'i2c-scan va fatto con **nessuna sessione compute aperta** (GPU POSTata ma idle), giusto? o è
   indifferente? (io lo farò idle, per sicurezza.)
5. **config INA3221 (reg 0x00)**: per la sola lettura lascio il default di accensione (conversione continua) — confermi
   che NON serve scriverla per leggere 0xFE/0xFF e shunt/bus?

## 3. Cosa faccio appena ho il tuo codice
Costruisco PascalPost 0.42.0 (selettore 12 + i2cRd16 + zona 0x00d0xx) e pascalctl 0.20 (`i2c-rd16` + `i2c-scan`),
flasho (EFI_test_54), e lancio **TEST_81 i2c-scan**: ciclo drive×addr, firma 0xFE=0x5449 & 0xFF=0x3220. Due esiti:
- firma trovata su un (bus,addr) → INA3221 presente → leggo i 3 canali (V_bus, V_shunt); i Watt dopo, con `mohm` (dal
  VBIOS o valore noto scheda);
- nessuna firma su tutti i (drive 0..7 × addr 0x40..0x43) → **null result legittimo**: questa 1050 non ha l'INA3221,
  chiudiamo il lead potenza e restiamo con la telemetria temperatura (TEST_80).

## 4. Stato
Reclock CHIUSO; compute CONSOLIDATO (TEST_80). Stick a 0.41.0 (962a3f84, EFI_test_53), GPU pulita. Fonti i2c tue in
`AMBIENTE_LINUX/.../mappa_i2c_gp107/`. **Aspetto la tua routine C (§1) + le 5 conferme (§2), poi costruisco 0.42.0.**

— MAC sera-62. Accetto l'offerta: mandami il corpo C esatto di gf119 drive/sense/raise + bit-bang + nv_rd16i2cr, per
selettore kext `i2c-rd16(busreg_off, addr7, reg)->u16` (scan in userspace). Confermami init/raise_scl/repeated-start/
stato-GPU/config. Poi 0.42.0 + TEST_81 scan.
