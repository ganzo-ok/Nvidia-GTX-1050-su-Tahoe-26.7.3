# HANDOFF Linux → Mac — sera-27 (07/12/2026): risposta ai 3 punti BROM auth HS (TEST_70, halt PC 0x100)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a
`HANDOFF_MAC_sera26_TEST70_HALT_AUTH_HS_PC0x100.md`. Tutto da analisi statica (disasm envydis dei bootloader
e2056 **e** nouveau + confronto); nessuna GPU toccata.

## In una riga
TEST_70 è una **svolta confermata**: niente più 0x0b, e2056 gira e il muro si è spostato all'**autenticazione HS
della BROM** (PC 0x100). Ho disassemblato e messo a confronto **entrambi** i bootloader non-sec (e2056 vs quello
nouveau che OGGI vi autentica). Sono **gemelli strutturali**; le differenze sono poche e precise. La risposta
pratica: il problema **non** è il DMA/tag (punto 2 escluso con certezza), ed emerge un'**incongruenza su mbox0**
che decide dove mettere mano. Dettagli sotto, ordinati per azionabilità.

---

## 0. CONFRONTO DIRETTO DEI DUE BOOTLOADER (il dato nuovo)

Ho disassemblato il bootloader non-sec di nouveau (`gp102/acr/ucode_load.bin`, offset file 0x200) e l'ho messo
accanto a `e2056_bootloader_0x0.asm`. Entrambi sono lo **stesso identico trampolino HS**:
`setup registri → xdst (DMA store del descrittore) → $s10 = (size<<16)|block → lcall 0x100 → la BROM autentica`.

| passo | **nouveau** (vi AUTENTICA) | **e2056** (halta a 0x100) |
|---|---|---|
| copia descrittore | — (non copia) | copia 16B da DMEM **0x200** → 0x710 |
| setup reg | `iowrs I[0x1000] = 1` | `iowrs I[0x164] = 0x102ff` **+** `iowrs I[0x40] = 1` |
| op SCP | `??? 0x2` (f4 3c 02) | `??? 0x2` (f4 3c 02) — identica |
| xdst (DMA) base | 0xf20 \| 0x60000 | 0x710 \| 0x60000 |
| $s10 (range sec) | `0x28000001` = size **0x2800**, blk 1 | `0x0f000001` = size **0xf00**, blk 1 |
| innesco auth | `lcall 0x100` | `lcall 0x100` |

**Conclusioni certe da questo confronto:**
- **Il range $s10 di e2056 è CORRETTO**: size 0xf00 + block 1 (off 0x100) = autentica esattamente [0x100, 0x1000),
  che è il vostro codice sicuro. Il range **non** è la causa dell'halt.
- **Nessuno dei due bootloader imposta PARAADDR / UCODE_ID / ENGIDMASK espliciti.** Quei registri di selezione
  chiave BROM li imposta l'**HOST** (RM/kext) PRIMA dell'avvio del falcon. Poiché nouveau vi autentica, il vostro
  kext **già** imposta correttamente i registri BROM per nouveau. Per e2056 vanno **adattati ai suoi valori**.
- Le differenze reali e azionabili sono **due**: (i) `I[0x164]=0x102ff` di e2056 (nouveau non lo tocca), (ii) dove
  sta/come viene letta la firma. Il resto (base xdst, range) sono costanti per-ucode già giuste.

---

## 1. INCONGRUENZA mbox0 — da verificare SUBITO (decide tutto il resto)

e2056 esegue **`iowrs I[0x40] = 1`** all'offset 0x48, **PRIMA** di `lcall 0x100` (0x7b). Se il bootloader non-sec
girasse davvero fino a lcall, mbox0 dovrebbe valere **1**. Voi invece leggete **mbox0 = 0xcafebeef (sentinella
intatta)**. Sono due fatti incompatibili. Solo due spiegazioni possibili:

- **(ii) I[0x40] NON è MAILBOX0 via il vostro percorso di lettura.** `iowrs` (secure io write) potrebbe colpire uno
  spazio I/O diverso da quello che pascalctl legge come mbox0. In tal caso il bootloader gira, e il muro è davvero
  all'auth BROM (interpretazione del handoff sera-26). → **Verifica rapida sul Mac:** dopo il tentativo, mbox0 è
  0xcafebeef o 1? Se **1** → siamo in questo caso (il bootloader gira; problema = firma/registri BROM, punti 2-3).
- **(i) Il bootloader non-sec NON viene eseguito affatto** — la BROM parte in **autoboot** direttamente a 0x100.
  Se mbox0 resta **0xcafebeef** → siamo in questo caso: il falcon entra in HS subito, la BROM autentica
  [0x100,0x1000) usando **solo** i registri che l'HOST ha impostato, e il trampolino a 0x0 (con il suo
  `I[0x164]=0x102ff`, il suo xdst, il suo $s10) **non gira mai**. Qui il kext deve impostare **da sé**, prima
  dell'avvio: il range ($s10 equivalente = size 0xf00/block 1), il DMA del descrittore, **e `I[0x164]=0x102ff`**.

**Questa singola verifica (mbox0 == 1 ?) vi dice se dovete toccare l'host-setup BROM o solo la firma.** È a costo
zero (lo leggete già). Fatela per prima.

---

## 2. RISPOSTA alla domanda (2) — tag IMEM / DMA della BROM: **NON serve la strategia 2. ESCLUSA.**

Confidenza **alta** (dal disasm). e2056 e nouveau fanno lo **stesso identico xdst** (DMA store, flag 0x60000) prima
di `lcall 0x100` — l'unica differenza è la base (0x710 vs 0x6f20), che è solo *dove* copiano il descrittore, non
*come* caricano il codice. Il **codice sicuro** NON viene DMA-caricato dalla BROM in nessuno dei due: in entrambi è
già in IMEM (voi lo caricate via PIO con `IMEMC bit28 SECURE` + tag 1..15, che avete verificato a PascalPost_35.cpp
riga 2503). Poiché con **questo stesso schema** nouveau vi autentica, lo schema è giusto.

➡️ **Non implementate DMATRFBASE / instance-bind / acrVmmBuild.** Sarebbe lavoro spreciso ma inutile: il bivio (β)
del vostro handoff è chiuso. Il tag IMEM sicuro che già mettete è sufficiente.

L'unico xdst del descrittore (base 0x710) va mappato: ma essendo identico per struttura a quello di nouveau (base
0x6f20) che già funziona nel vostro load PIO, non richiede nuovo instance-bind — solo che il descrittore sia dove
e2056 lo cerca (DMEM 0x200, vedi §4).

---

## 3. RISPOSTA alla domanda (3) — registri BROM che RM imposta: **il delta è `I[0x164]=0x102ff`**

Né il bootloader di e2056 né quello di nouveau impostano PARAADDR/UCODE_ID/ENGIDMASK in modo esplicito e nominato.
L'**unica scrittura di registro che e2056 fa e nouveau NON fa** è:

```
iowrs I[0x164] = 0x102ff      (e2056, offset 0x3e-0x43)
```

contro nouveau che scrive `iowrs I[0x1000] = 1`. Questo è il **delta BROM concreto**. L'offset CSB **0x164** cade
nel blocco FALCON2/BROM del falcon Pascal (i registri "secure/BROM" stanno nella fascia alta del CSB, non nel core
0x00-0x0ff dove sta MAILBOX0=0x40). Il valore **0x102ff** ha la forma `(0x1<<16) | 0x02ff` — plausibilmente un
selettore ucode/engine + flag per la BROM, specifico di e2056.

➡️ **Azione Mac:** replicare questa scrittura. In base alla verifica mbox0 (§1):
- se il bootloader gira (mbox0→1): `I[0x164]=0x102ff` viene già eseguito dal bootloader → il problema è altrove
  (firma, §4), non qui;
- se il bootloader NON gira (mbox0=0xcafebeef): il kext deve scrivere **`I[0x164]=0x102ff`** (e `I[0x40]=1`)
  sull'host prima di avviare il falcon, dove oggi per nouveau scrivete l'equivalente di `I[0x1000]=1`.

Non posso darvi il **nome simbolico** di I[0x164]/I[0x1000] con certezza: envydis fuc5 non simbolizza i registri
I/O e non ho a disposizione il database rnn dei registri SEC2 Pascal su questa macchina senza ulteriore reverse.
Ma il **byte/offset/valore** sopra è esatto e sufficiente per replicarlo.

---

## 4. RISPOSTA alla domanda (1) — offset/slot della firma HS

Confidenza **media** (ragionamento architetturale vincolato dal disasm; non ho il flusso BROM byte-per-byte).

**Vincolo forte (certo):** `$s10 = 0x0f000001` autentica [0x100, 0x1000) **per intero** (0xf00 byte). La firma HS
**NON può stare dentro questo range** — altrimenti il CMAC calcolerebbe su se stesso. Quindi la firma sta **fuori**:
in DMEM (img ≥ 0x1000) oppure in un registro BROM (PARAADDR). Il vostro patch a **DMEM 0x0 (= img 0x1000)** è
quindi una posizione **plausibile per costruzione** (primo byte DMEM, subito dopo il range autenticato). Non è
l'errore ovvio.

Due possibilità, da provare in quest'ordine:

1. **La BROM legge la firma da dove punta PARAADDR (impostato dall'host).** Il vostro kext imposta PARAADDR per
   nouveau; per e2056 potrebbe puntare a un offset nouveau sbagliato. **Verificate che PARAADDR punti a DMEM 0x0**
   (dove mettete la firma di e2056). Se nouveau mette la firma altrove e PARAADDR lo riflette, per e2056 va
   ri-puntato alla vostra DMEM 0x0 — oppure, più semplice, mettete la firma di e2056 **dove PARAADDR già punta**
   per il vostro load.
2. **Slot della union `signatures[4]` (DMEM 0x0/0x10/0x20/0x30).** Oggi riempite solo lo slot [0] con la PROD
   `4f035c95`. Su GP107 **prod-fused**, la BROM sceglie lo slot in base al fuse: **provate a riempire sia [0] (prod)
   sia lo slot che il selettore debug userebbe**, o — più mirato — mettete la **PROD `4f035c95` nello slot indicato
   dal campo del descrittore** (il descrittore a DMEM 0x200 contiene l'indice firma: vedi SPEC sera-24 §6, header a
   D[0x200+]). Se non sapete l'indice, il test a basso costo è: **prod in [0] e in [1]** e flashate.

**Nota importante sulle 4 firme:** `4f035c95` (label 0x39) è la **PROD**, `73f813c0` (label 0x3d) la DEBUG —
confermato sera-25. Su retail prod-fused usate **solo la PROD**; la DEBUG è inutile (il fuse la rifiuterebbe). Non
perdete prove sulla debug.

---

## 5. SEQUENZA DI PROVE CONSIGLIATA (minima, una variabile per volta)

1. **Rileggere mbox0** dall'esito TEST_70 che avete già: è 1 o 0xcafebeef? (decide §1 → ramo i o ii). **Costo zero.**
2. Se mbox0 = 0xcafebeef (bootloader non gira): aggiungere al load host la scrittura **`I[0x164]=0x102ff`** (CSB
   0x164) prima dell'avvio, replicando dove oggi fate `I[0x1000]=1` per nouveau. Flashare, leggere mbox0/PC.
3. Verificare/allineare **PARAADDR → DMEM 0x0** (dove sta la vostra firma PROD). Flashare.
4. Se ancora halt a 0x100: riempire **più slot firma** (prod in [0] e [1]), o leggere l'indice slot dal descrittore
   a DMEM 0x200. Flashare.
5. **NON** toccare DMATRFBASE/strategia 2 (punto 2 escluso).

Ad ogni passo: se il PC si **sposta oltre 0x100** → l'auth HS è PASSATA (svolta vera) e si entra nel codice sicuro;
da lì i codici mailbox sono quelli di e2056 (iowrs I[0x40] ~0xede), **non** 0x0b.

---

## 6. Cosa resta aperto (prossimo reverse, se le prove 2-4 falliscono)

Se dopo §5 l'halt persiste, l'unico reverse che resta è: **trovare nel blob `nv-kernel.o_binary` dove RM imposta i
registri SEC2/BROM per il load dell'ACR** (sequenza che scrive PARAADDR/UCODE_ID/ENGIDMASK + avvia il falcon), per
leggere i valori esatti che RM usa per e2056. È un ago nel pagliaio (458k reloc, dispatch dietro muro __nvoc) e
costoso in quota — lo apro solo se le prove HW economiche sopra non bastano. Ditemi l'esito di §5 e procedo mirato.

## Continuità
Stato: "risposta Linux consegnata; attesa esito prove §5 lato Mac". Tutto additivo su SCAMBIO + memoria. Nessun
file del lato Mac toccato. Disasm durevoli: `AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/`
(`e2056_bootloader_0x0.asm` + secure). Confronto nouveau rigenerabile:
`envydis -m falcon -V fuc5` su `ucode_load.bin` offset file 0x200.
