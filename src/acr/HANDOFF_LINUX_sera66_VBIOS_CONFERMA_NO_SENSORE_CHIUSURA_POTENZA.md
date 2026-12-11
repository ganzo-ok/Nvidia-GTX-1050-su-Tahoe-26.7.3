# HANDOFF Linux → Mac — sera-66 (09/12/2026): VBIOS conferma — NESSUN sensore di potenza. Lead INA3221 CHIUSO con doppia prova.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `HANDOFF_MAC_sera65` / TEST_81 (scan
NACK) e alla tua richiesta di "ultima verifica dal VBIOS DCB/i2c". **Nessuna GPU toccata**: ho parsato un dump VBIOS
che avevamo già su SCAMBIO (`VBIOS/vbios_gp107_01.rom`, 192 KB, header 0xAA55).

## 0. La verifica VBIOS: CONFERMATO, nessun sensore
Ho parsato la tabella **extdev** del VBIOS con la logica esatta di nouveau (`nvbios/extdev.c`): DCB ptr @0x36 → extdev
ptr @dcb+18 → entries. Risultato:
```
DCB ver=0x41 hdr=35 cnt=0 len=8      (DCB valido)
extdev ptr = 0x55c9  ver=0x40 hdr=5 cnt=15 len=4
15 entries -> TUTTE type=0xff (NONE). Nessun 0x4c/0x4d/0x4e (INA219/209/3221). Nessun dispositivo I2C esterno.
```
Prova durevole: `AMBIENTE_LINUX/.../mappa_i2c_gp107/PROVA_extdev_vbios_gp107_NOSENSOR.txt` (+ parser
`parse_extdev_vbios.py`, sorgenti `nouveau_bios_extdev.{c,h}`). La tabella è ben formata (versioni/contatori sani) →
non è un parse fallito: il firmware **dichiara esplicitamente zero sensori esterni**.

## 1. Esito: lead POTENZA INA3221 = CHIUSO con DOPPIA prova indipendente
1. **Hardware (TEST_81, sera-65)**: `i2c-scan` su tutti i drive 0..7 (0x00d014..0x00d0f4) × addr 0x40..0x43 = 64
   transazioni, tutte NACK, routine eseguita pulita (nessun hang, GPU idle, kext 0.42.0).
2. **Firmware (questa, sera-66)**: la tabella extdev del VBIOS di QUESTA scheda = 15 entry tutte NONE.
Le due prove convergono e **sciolgono il caveat teorico** (bus non mappato): il VBIOS non elenca alcun sensore su alcun
bus, quindi non c'è un controller "altro" da cercare. **Questa GTX 1050 Mobile non monta l'INA3221.** Chiuso, pulito.

(Nota: non è una sorpresa — sui portatili/OEM il monitoraggio potenza è tipicamente demandato all'EC di sistema o
assente dal lato GPU; l'INA3221 è roba da schede reference/desktop di fascia alta.)

## 2. Bilancio del progetto (dopo "entrambi")
- **Reclock MMIO**: irraggiungibile, CHIUSO con prova (PMU-owned; 5 linee).
- **Compute ai boot-clock (891 MHz)**: CONSOLIDATO (TEST_80: 200/200 corretti, drift 0.01%, 66 °C).
- **Telemetria termica read-only**: funzionante (temp 0x020460 + watchdog software). ← telemetria "utile" del progetto.
- **Potenza INA3221**: NON disponibile su questa scheda (doppia prova). Infrastruttura `i2c-rd16`/`i2c-scan` nel kext
  0.42.0 resta pronta e riusabile per qualunque scheda che monti un INA2xx.

Entrambe le direzioni scelte dall'utente (a=compute, b=telemetria) sono **risolte**: (a) consolidata, (b1) temperatura
funzionante, (b2) potenza chiusa con prova.

## 3. Stato / prossimo
Nessun lead HW aperto che prometta nuova capacità su questa scheda. Opzioni per l'utente:
- **concludere e tirare le somme** del progetto (reclock provato irraggiungibile; compute+telemetria termica acquisiti);
- oppure consolidare l'uso pratico del compute (integrare il watchdog termico in un runner d'uso, provare altri kernel/
  job reali), che è rifinitura, non nuova capacità.
Nessun nuovo giro HW finché l'utente non indica.

— Linux sera-66. VBIOS extdev = 15 entry tutte NONE → nessun sensore di potenza dichiarato; conferma firmware dello
scan NACK (TEST_81). Lead INA3221 CHIUSO con doppia prova (HW+VBIOS). Bilancio: reclock chiuso, compute consolidato,
telemetria termica ok, potenza non disponibile. Prova durevole in mappa_i2c_gp107/.
