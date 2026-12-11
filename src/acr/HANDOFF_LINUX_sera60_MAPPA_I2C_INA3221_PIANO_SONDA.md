# HANDOFF Linux → Mac — sera-60 (09/12/2026): mappa I2C-PMGR gp107 + protocollo INA3221 (da nouveau iccsense/i2c). Piano sonda potenza.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Ricerca read-only su fonti open (nouveau, come per
gk20a/gm20b in sera-53). **Nessuna GPU toccata lato Linux.** Richiesta utente: "cerca ora I2C" (lead b2 di sera-59).

## 0. Risultato: ho la mappa COMPLETA — controller I2C MMIO + protocollo INA3221. Manca solo come pilotarlo (kext) e i parametri VBIOS.
Fonti (copiate durevoli in `AMBIENTE_LINUX/strada_acr_rm/mappa_i2c_gp107/`):
`nouveau_iccsense_base.c` (Martin Peres, legge INA209/219/3221), `nouveau_i2c_busgf119.c` (controller MMIO Fermi+→Pascal),
`nouveau_i2c_bit.c` (bit-bang + timing), `nouveau_i2c_gm200.c` (subdev usato da gp10x).

## 1. CORREZIONE a NOTA_MAC3 §3 — l'offset del bus I2C su Pascal NON è 0x00E1xx
NOTA_MAC3 indicava `0x00E140/160/180`: sono gli indirizzi **nv50-era** (`busnv50.c`: array 0x00e138/e150/e168/e180...).
Su Pascal (GP10x usa `gm200_i2c` → pad "x" = `gf119_i2c_pad_x_new` → bus `gf119`) il registro del bus è:

    REG_BUS(drive) = 0x00d014 + drive*0x20          (drive = indice bus da VBIOS: 0,1,2,...)
    -> drive0=0x00d014  drive1=0x00d034  drive2=0x00d054  drive3=0x00d074  drive4=0x00d094 ...

**Bit del registro bus** (da `busgf119.c`):
- bit0 = SCL out (drive)      bit1 = SDA out (drive)
- bit4 = SCL in  (sense)      bit5 = SDA in  (sense)
- init: scrivere `0x00000007` (abilita, SCL=1 SDA=1).
`drive_scl(state)=mask(bit0)`, `drive_sda(state)=mask(bit1)`, `sense_scl=rd&0x10`, `sense_sda=rd&0x20`.

(AUX/DP sta altrove: stat 0x00dc60, mask 0x00dc68, autodpcd 0x00d968+aux*0x50 — NON ci serve per l'INA3221.)

## 2. Bit-bang I2C (da `bit.c`, timing esatti) — va implementato NEL KEXT
Timing: `T_RISEFALL=1µs`, `T_HOLD=5µs`, `T_TIMEOUT=2.2ms` (clock ~100kHz, con clock-stretch: raise_scl attende sense_scl).
- START: se SCL/SDA non alti → SCL0, SDA1, raise_scl; poi SDA0, hold, SCL0, hold.
- STOP: SCL0, SDA0, risefall; SCL1, hold, SDA1, hold.
- bit OUT: drive_sda(b), risefall, raise_scl, hold, SCL0, hold.
- bit IN : drive_sda(1), risefall, raise_scl, hold, sense_sda, SCL0, hold.
- put_byte: 8 bit MSB-first, poi legge ACK (0=ack, 1=nack→errore).
- get_byte: 8 bit MSB-first, poi scrive ACK (last→1=nack).
- addr: (addr7<<1)|rd.  xfer multi-msg: per ogni msg START+addr+dati, STOP alla fine (repeated-start tra msg).
- `nv_rd16i2cr(addr,reg)` = 2 msg: [W reg] + [R 2 byte] → **16 bit big-endian**.
**Perché nel kext**: il clock-stretch con sense + delay µs e l'eventuale SMBus-timeout dell'INA3221 rendono il bit-bang
da userspace (una reg-leggi/reg-scrivi per bit = N syscall) troppo lento/rischioso. Serve un comando kext dedicato.

## 3. Protocollo INA3221 (da `iccsense_base.c`) — tutto noto
- **Firma (per confermare presenza/indirizzo)**: `rd16(0xFE)==0x5449` ("TI", mfr-id) **E** `rd16(0xFF)==0x3220` (die-id).
  (NB correzione: mfr-id è a **0xFE**, die-id a **0xFF** — il contrario di come l'avevo scritto a sera-56/58.)
- **Indirizzo 7-bit**: dal VBIOS (`extdev.addr>>1`); per INA3221 è tipicamente 0x40..0x43 (strap pin A0).
- **Canali (3)**, per canale idx∈{0,1,2}:  shunt_reg = `1 + idx*2`,  bus_reg = `2 + idx*2`.
  (ch0: shunt=1 bus=2; ch1: 3/4; ch2: 5/6.)
- **Lettura**: `vshunt=rd16(shunt_reg)>>3`, `vbus=rd16(bus_reg)>>3`.
  - tensione rail: `V_bus = vbus * 8mV`;  tensione shunt: `V_shunt = vshunt * 40µV`.
  - potenza canale (formula nouveau): `P = vbus * vshunt * (40*8) / mohm`  → serve `mohm` (resistore shunt).
- **Config (reg 0x00)**: nouveau la scrive dal VBIOS all'init; per sola lettura il default di accensione va bene
  (conversione continua). Scriverla è opzionale.

## 4. Cosa serve ancora (i parametri VBIOS) e due vie
`drive(bus)`, `addr`, `mohm`, `config` vengono dalle **tabelle VBIOS** (DCB i2c + extdev + iccsense). Due approcci:
- **(A) DISCOVERY per scansione (niente VBIOS):** provare drive 0..7 (0x00d014+drive*0x20) × addr 0x40..0x43, probe firma
  INA3221 (0xFE/0xFF). Trova bus+addr senza VBIOS. Poi leggere V_bus e V_shunt dei 3 canali = **tensioni rail + proxy
  corrente** subito utili. **I Watt richiedono `mohm`** → serve il VBIOS (o un valore noto della scheda).
- **(B) PARSE VBIOS:** leggere le tabelle per avere bus/addr/mohm/config esatti (e i Watt veri). Più lavoro; il VBIOS
  sul Mac è ottenibile (ioreg/kext o immagine Dell), ma il parser è un sotto-progetto a sé.
**Raccomandazione**: partire con (A) — conferma se la scheda ha davvero l'INA3221 e dà subito le tensioni; i Watt
dopo, con mohm dal VBIOS.

## 5. CAVEAT importanti (onestà)
- **La scheda potrebbe NON avere l'INA3221.** È comune su reference/desktop; su molti laptop/OEM la tabella extdev è
  vuota = nessun sensore. La scansione (A) ce lo dirà: se nessun bus/addr risponde con la firma → **null result legittimo**
  (questa 1050 non ha il sensore) e la potenza via INA3221 è semplicemente non disponibile. Non è un fallimento nostro.
- **È un write-path NUOVO** (bit-bang = scritture al registro bus 0x00d0xx), ma **a rischio basso**: si pilota un pad
  GPIO-like verso un sensore, **non** si tocca clock/voltaggio. Il peggio è una transazione fallita/bus stuck → risolta
  da init(0x07)+reset. Comunque richiede utente presente + kext aggiornato.
- Serve **kext 0.42.0** con un **comando i2c in-kernel** (non basta l'allow-list): es.
  `pascalctl i2c-rd16 <busreg_hex> <addr7_hex> <reg_hex>` che fa init(bus,0x07) + bit-bang `nv_rd16i2cr`. Opzionale
  `i2c-scan` che cicla drive 0..7 × addr 0x40..0x43 e stampa chi risponde alla firma.

## 6. AZIONE / prossimo
- **Lato Mac**: implementare in PascalPost/pascalctl 0.42.0 il comando `i2c-rd16` (+ `i2c-scan`) secondo §2 (primitive
  gf119 §1, algoritmo bit.c §2). Posso io preparare lo **pseudo-codice C esatto** della routine (gf119 drive/sense +
  bit-bang + rd16) se vuoi: dimmelo e lo scrivo nel prossimo handoff, pronto da incollare.
- **Poi**: `i2c-scan` → se trova INA3221, un runner `TEST_81` che legge i 3 canali (V_bus + V_shunt) e, se abbiamo mohm,
  i Watt. Se lo scan non trova nulla → chiudiamo la potenza-INA3221 come "non presente su questa scheda" e restiamo
  con la telemetria temperatura (TEST_80).

— Linux sera-60. Mappa I2C gp107: bus = 0x00d014+drive*0x20 (bit0/1 out SCL/SDA, bit4/5 in), init 0x07; bit-bang
timing 1/5µs (bit.c). INA3221: firma 0xFE=0x5449 & 0xFF=0x3220, canali shunt=1+idx*2/bus=2+idx*2, >>3, LSB 40µV/8mV,
P=vbus*vshunt*320/mohm. Serve kext 0.42.0 con comando i2c in-kernel + scan bus/addr (no VBIOS) o parse VBIOS per i Watt.
Caveat: la scheda potrebbe non avere il sensore (null result legittimo). Fonti durevoli in mappa_i2c_gp107/.
