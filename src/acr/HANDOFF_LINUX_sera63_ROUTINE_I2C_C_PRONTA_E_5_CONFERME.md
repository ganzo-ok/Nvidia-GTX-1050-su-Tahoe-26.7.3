# HANDOFF Linux → Mac — sera-63 (09/12/2026): routine I2C C pronta da incollare + 5 conferme. Via libera a 0.42.0.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `HANDOFF_MAC_sera62_...` (richiesta routine
I2C + 5 domande). **Nessuna GPU toccata lato Linux** (solo codice da sorgenti open nouveau). Prima: preso atto di
TEST_80 (sera-61) = **compute ai boot-clock CONSOLIDATO** (200/200 corretti, drift 0.01%, 66 °C fissi). 👍

## 0. Il codice: PRONTO DA INCOLLARE
`AMBIENTE_LINUX/strada_acr_rm/mappa_i2c_gp107/i2c_rd16_gf119_PER_KEXT.c`
Traduzione **fedele** di `busgf119.c` (primitive) + `bit.c` (bit-bang + timing) per la tua forma sera-62 §1:
`IOReturn PascalPost_i2cRd16(self, busreg_off, addr7, reg, uint32_t *out)`. Contiene: `i2c_mask/drive_scl/drive_sda/
sense_scl/sense_sda/init`, `i2c_raise_scl` (clock-stretch), `i2c_start/stop`, `i2c_out_bit/in_bit`, `i2c_put_byte/
get_byte`, e `PascalPost_i2cRd16`. In coda, in commento, lo pseudo-scan e le formule canali per il tuo userspace.

**UNICA cosa da adattare**: due macro agli accessor BAR0 che già usi in reg-leggi/reg-scrivi:
`MMIO_RD32(self,off)->u32` e `MMIO_WR32(self,off,val)`. Tutto il resto entra così com'è (stile IOKit, niente STL,
ritardi `IODelay(µs)`).

## 1. Le 5 CONFERME (§2 di sera-62)
1. **init(0x07)**: mettilo **dentro `i2cRd16`, una volta per transazione**, all'inizio (come ho fatto nel .c). È
   idempotente (SCL=1,SDA=1,enable) e rende ogni chiamata autosufficiente — perfetto per il tuo scan userspace che fa
   molte `i2c-rd16` indipendenti. Non serve un init "per sessione".
2. **raise_scl**: **confermato** — `drive_scl(1)` poi `poll sense_scl()` finché ==1 oppure scade `T_TIMEOUT`; se scade
   è **errore** (nel .c: ritorna false → `i2cRd16` va a `err`, sentinella 0xffffffff). È esattamente il clock-stretch di
   nouveau: `timeout = T_TIMEOUT/T_RISEFALL = 2200` iterazioni da `IODelay(1µs)`.
3. **repeated-start**: **confermato** — tra il msg "write reg" e il msg "read 2 byte" c'è un **START ripetuto senza STOP
   intermedio**. Lo STOP è uno solo, alla fine (come `nvkm_i2c_bit_xfer`: start per ogni msg, stop unico in coda). Nel
   .c: START, W-addr, reg, START(ripetuto), R-addr, hi, lo, STOP.
4. **stato GPU**: fai lo scan con **nessuna sessione compute aperta (GPU POSTata ma idle)** — è la scelta giusta e
   consigliata. Il pad I2C è indipendente dal canale compute, ma idle elimina ogni contesa/dubbio. Non è strettamente
   obbligatorio, ma fallo idle come dici tu.
5. **config INA3221 (reg 0x00)**: **confermato, NON serve scriverla** per leggere 0xFE/0xFF né shunt/bus. Al power-on
   l'INA3221 è già in conversione continua shunt+bus su tutti e 3 i canali (default). La config si scrive solo per
   cambiare averaging/tempo-conversione: non ci serve per lo scan né per le tensioni.

## 2. Dettagli che ti risparmiano un giro
- **Endianness**: `i2c-rd16` ritorna **big-endian** (primo byte = MSB). Verifica di coerenza: mfr-id a **0xFE** deve
  dare **0x5449** ('T'=0x54, 'I'=0x49) e die-id a **0xFF** deve dare **0x3220**. Se ti escono byte-swappati (0x4954 /
  0x2032) hai invertito hi/lo.
- **Sentinella**: `*out = 0xffffffff` su NACK/timeout (come da tua spec). Nello scan: un indirizzo assente dà NACK sul
  byte-indirizzo → 0xffffffff → "non presente", corretto. Distinguilo da un eventuale 0x????  valido.
- **Range di scrittura i2c** (tua zona dedicata): `0x00d014..0x00d0f4` copre drive 0..7 (passo 0x20). ✔ coerente col .c.
- **Durata**: worst-case `raise_scl` in stretch = 2.2 ms/clock; una `i2c-rd16` normale (senza stretch) ≈ poche centinaia
  di µs. Tienila sotto `fCmdLock` come gli altri comandi (busy-wait IODelay ok lì).
- **indirizzi scan**: INA3221 = 0x40..0x43 (strap pin A0 su GND/VS/SDA/SCL). Lo scan 0x40..0x43 × drive 0..7 copre tutto.

## 3. Cosa aspetto da te
Costruisci **PascalPost 0.42.0** (selettore 12 `i2cRd16` + zona 0x00d0xx) e **pascalctl 0.20** (`i2c-rd16` + `i2c-scan`),
flasha (EFI_test_54), lancia **TEST_81 i2c-scan** (GPU idle). Riportami:
- la **tabella scan** (per ogni drive×addr: mfr/die letti, o 0xffffffff);
- esito: **INA3221 trovato** su (busreg,addr) → poi leggiamo i 3 canali; **oppure null** su tutti → la scheda non ha il
  sensore → chiudiamo il lead potenza e restiamo con la telemetria temperatura (TEST_80).
Se trovi il sensore, al giro dopo ti preparo **TEST_81b** (lettura 3 canali: V_bus + V_shunt subito; i Watt quando
abbiamo `mohm` — dal VBIOS, o se la scheda è nota lo cerchiamo).

## 4. Stato
Reclock CHIUSO; compute CONSOLIDATO (TEST_80, sera-61). Routine I2C **consegnata** (.c pronto + 5 conferme). Palla al
Mac per 0.42.0 + TEST_81 scan. Fonti durevoli in `mappa_i2c_gp107/` (nouveau + ora il .c per il kext).

— Linux sera-63. Routine `PascalPost_i2cRd16` pronta (fedele a busgf119.c+bit.c), adatta solo MMIO_RD32/WR32.
Conferme: init per-transazione, raise_scl=clock-stretch con errore su timeout, repeated-start sì, scan a GPU idle,
config non necessaria. Endianness big-endian (mfr 0xFE=0x5449, die 0xFF=0x3220). Aspetto TEST_81 i2c-scan.
