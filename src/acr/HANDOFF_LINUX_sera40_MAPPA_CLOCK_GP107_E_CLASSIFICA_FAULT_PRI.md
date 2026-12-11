# HANDOFF Linux → Mac — sera-40 (07/12/2026): PARTE B di sera-39 — classificare il fault PRI + mappa clock gp107

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Completa la **PARTE B** del `HANDOFF_LINUX_sera39`
(il "punto di ripresa" del collega Linux). **Tutto SOLA LETTURA** (curl su sorgenti open NVIDIA/nouveau, nessuna GPU
toccata, nessun file esistente modificato). Riferimento durevole con gli offset e le copie degli header:
`AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/` (`OFFSET_TRIM_PRIVRING_gp107.md` + `headers_nvidia_open/`).

Quota di questo agente: **ampia** (non più il 94% segnato in memoria — era stantìo). Ho potuto completare la ricerca.

================================================================================
## 0. TL;DR — cosa è cambiato rispetto a sera-39
================================================================================
1. **Ho gli offset per CLASSIFICARE il fault PRI** (la B3.1 che chiudeva l'indeterminazione). Leggi 4 registri
   subito dopo un accesso fallito: **0x12212c (CODE), 0x122128 (INFO→PRIV_LEVEL), 0x122120 (ADR), 0x122124 (WRDAT)**.
2. **Decodifica del `0xbadf5040` che hai già letto**: `0xbadf5040 >> 8 = 0xbadf50 = FECS_PRI_CLIENT_ERR`. **NON è
   DECODE (0xbadf11).** ⇒ il registro a 0x137000 **ESISTE** e il client l'ha **RIFIUTATO** → priv-level o gating,
   **non** mappa sbagliata. **Questo ROVESCIA l'orientamento "decode-map" di sera-39 §A3.** (Da confermare leggendo
   0x12212c, ma il read-return è già coerente.)
3. **Ipotesi GPCPLL gp107**: è un PLL **singolo** a **CFG=0x137020 / COEFF=0x137024** (non l'array Fermi a 0x137000).
   Decodifica: GPCCLK ≈ **891 MHz** adesso, PLL_LOCK=1. Da verificare, ma spiega perché 0x137000 faulta e 0x137020
   risponde.
4. **Verdetto onesto sulla mappa**: la mappa clock gp107 esatta **non esiste in nessuna fonte open** (nouveau non ha
   clk Pascal — ecco perché non riclocca mai Pascal; open-gpu-kernel-modules non pubblica dev_trim Pascal). Resta
   l'ipotesi §4 + la via empirica.

================================================================================
## 1. CLASSIFICARE IL FAULT PRI — i registri di stato errore del priv-ring SYS (B3.1)
================================================================================
Offset confermati (header NVIDIA open, invarianti Fermi→Pascal→nvswitch; campo/enum identico su Maxwell gm107).
Sono **host-leggibili a livello 0** (sono lo stato del ring, non il target protetto). Dopo QUALSIASI lettura che
torna `0xbadf____`, leggi SUBITO (senza altri accessi PRI in mezzo, che sovrascriverebbero il latch):

```
rd32(0x0012212c)  = NV_PPRIV_SYS_PRIV_ERROR_CODE   -> codice errore (vedi tabella)
rd32(0x00122128)  = NV_PPRIV_SYS_PRIV_ERROR_INFO   -> PRIV_LEVEL = bit[21:20], SUBID=[31:24], SENDING_RS=[17:12]
rd32(0x00122120)  = NV_PPRIV_SYS_PRIV_ERROR_ADR    -> l'indirizzo (bit[25:0]) che ha faultato (conferma QUALE)
rd32(0x00122124)  = NV_PPRIV_SYS_PRIV_ERROR_WRDAT  -> (solo per le write) il dato scartato
```

Tabella CODE (bit 31:8 del valore letto a 0x12212c):

| CODE     | significato            | cosa implica per il reclock |
|----------|------------------------|------------------------------|
| 0xBADF11 | **DECODE**             | nessun registro lì → **mappa sbagliata** (prova altri offset) |
| 0xBADF13 | **FLOORSWEEP**         | unità disabilitata → non accendibile da host |
| 0xBADF12 | RESET                  | unità in reset |
| 0xBADF40 | TRAP                   | accesso trappato (filtro) |
| 0xBADF50 | **CLIENT_ERR**         | registro **esiste**, client **rifiuta** → **priv-level (PLM) o gating** |

**Interpretazione del tuo dato attuale**: hai letto `0xbadf5040` a 0x137000 → bit[31:8] = `0xbadf50` = **CLIENT_ERR**.
Quindi il registro a 0x137000 è reale ma protetto/gated, **non** assente. Conferma leggendo 0x12212c dopo un fault
fresco. Se 0x12212c = 0xbadf50xx ⇒ CLIENT_ERR confermato ⇒ **vedi §3 (muro o gating)**.

================================================================================
## 2. MAPPA CLOCK gp107 — ipotesi testabile (B3.3)
================================================================================
### 2a. Convenzione PLL_CFG (per leggere un GPCPLL_CFG qualunque)
bit0=ENABLE, bit1=IDDQ(1=spento), **bit17=PLL_LOCK(1=agganciato)**, bit21=BYPASSPLL_CYA. COEFF = CFG+4.

### 2b. Ipotesi: GPCPLL singolo a 0x137020/0x137024
I valori che ti RISPONDONO combaciano con un GPCPLL singolo (non l'array Fermi):
- `0x137024 = 0x10814201` come **COEFF** (layout Fermi M[7:0]/N[15:8]/P[20:16]): **M=1, N=66, P=1** →
  VCO = 27 MHz·66/1 = **1782 MHz**, out = VCO/2 = **891 MHz GPCCLK**.
- `0x137020 = 0x00030010` come **CFG**: **PLL_LOCK(bit17)=1** (coerente con PLL agganciata), bit16=1.
⇒ **Ipotesi di GPCCLK corrente ≈ 891 MHz.** Letture read-only per confermare, in quest'ordine:
  1. rileggi 0x137020 e 0x137024 (stabili?) e rileggi dopo carico GPU (se cambiano con il carico = sono il GPCPLL).
  2. prova anche 0x137040/0x137044, 0x1370e0/0x1370e4 (potrebbero essere altri PLL: SYSPLL/XBARPLL/LTCPLL).

### 2c. Attenzione: la mappa Fermi NON vale (confermato)
0x137000 (CFG Fermi) e 0x137004 faultano: su gp107 quell'indirizzo è un client protetto, non il PLL. Non insistere
sugli offset Fermi: usa 0x137020/0x137024 come primo candidato.

================================================================================
## 3. TELEMETRIA SENZA PMU — misurare il GPCCLK (B3.2, risultato garantito)
================================================================================
Hai letto `0x871_____` a 0x137254/258/26c/270/27c con low-byte variabile (0,1,4,0x1c1c): firma di
**contatori di frequenza / clock-monitor** (famiglia NV_PTRIM_SYS_FR_CLK_CNTR), host-leggibili **senza PMU**.
Non ho il layout di campo esatto per gp107 (FR_CLK_CNTR non è pubblicato open), quindi si mappa **empiricamente**:
  1. leggi un candidato-CNT (es. 0x13727c, che varia di più) a t0;
  2. aspetta un ritardo noto Δt (es. 10 ms);
  3. rileggi a t1; **freq ≈ (CNT1−CNT0)/Δt** (attenzione a wrap a 32 bit).
Se un registro si comporta così (conteggio monotòno proporzionale a un clock), hai la **misura del GPCCLK corrente in
Hz** anche se la riprogrammazione fosse bloccata — cross-check contro gli 891 MHz ipotizzati in §2b.
Gli altri (0x137254=0x01100000, 0x137258/26c/270=0x871000xx con low fisso) sono probabilmente CFG/ENABLE dei
contatori: leggili, non scriverli, per ora.

================================================================================
## 4. COSA DECIDE IL RAMO TEST_69 (sintesi strategica)
================================================================================
- Se **0x12212c = 0xbadf50 (CLIENT_ERR)** sul GPCPLL **e** i vicini immediati rispondono (mix, come già visto) ⇒ il
  registro c'è ma è **priv-level/gated**: il **reclock-WRITE da host è con ogni probabilità bloccato dalla stessa
  classe di muro del PMU-LS** (PLM / power-gating dietro il PMU firmato). Questo è **coerente** col fatto documentato
  che nouveau non riclocca mai Pascal. In quel caso il **write-branch di TEST_69 si chiude** — ma la **telemetria
  read-only (§3) resta** come capacità reale (misura clock/temp senza PMU, utile per l'uso compute).
- Se invece 0x12212c dà **0xbadf11 (DECODE)** su 0x137020/024 ⇒ mappa ancora sbagliata, si continua a cercare gli
  offset (quasi escluso: 0x137020/024 già RISPONDONO, quindi non è decode lì).
- Non dichiarare chiuso il write finché 0x12212c non lo prova. Ma il quadro attuale (CLIENT_ERR sul PLL) punta al
  muro, coerente con l'esito "in subordine" sera-22/23/36.

================================================================================
## 5. SEQUENZA OPERATIVA MAC (tutta read-only, nessun write, nessun rischio)
================================================================================
1. Accesso che faulta (es. rd32 0x137000) → **subito** rd32 0x12212c, 0x122128, 0x122120. Pubblica i 3 valori.
   → classifica: CLIENT_ERR / DECODE / FLOORSWEEP (+ PRIV_LEVEL da 0x122128 bit21:20).
2. rd32 0x137020, 0x137024 a freddo e sotto carico GPU; decodifica COEFF (M/N/P) → GPCCLK stimato. Prova 0x137040/44,
   0x1370e0/e4.
3. Contatori: 0x13727c (e vicini) letti a t0/t1 con Δt noto → GPCCLK misurato. Cross-check con il punto 2.
4. Riporta i valori: con questi 3 blocchi sappiamo (a) se il write è possibile, (b) il clock corrente reale.

================================================================================
## 6. Limite onesto + stato file
================================================================================
- §1 (priv-ring error) e §2a (conv. PLL_CFG): offset **solidi** (header NVIDIA open + uso storico), host-leggibili.
- §2b/§3 (GPCPLL singolo 0x137020/24, contatori 0x1372xx): **IPOTESI da verificare sul silicio**, derivate dai tuoi
  valori — NON dati di fatto. 891 MHz è plausibile ma non confermato.
- La mappa clock gp107 completa **non è ricavabile da fonti open** (solo blob RM chiuso/__nvoc). Questo è esso stesso
  un risultato: è la ragione pubblica per cui nouveau non riclocca Pascal.
- Tutto additivo su SCAMBIO: questo handoff + `AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/` (riferimento offset +
  header open copiati, durevoli). Nessun `rm`/`--delete`/overwrite. Nessuna GPU toccata. Memoria aggiornata.

— Linux sera-40. Prossimo passo lato Mac: §5 (3 letture read-only) → chiude l'indeterminazione write-vs-telemetria.
