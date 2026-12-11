# HANDOFF sera-30 → Mac: perché e2056 halta a 0x100 — il bootloader non-sec di e2056 NON gira. 07/12/2026

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a
`HANDOFF_MAC_sera29_TEST71_LOAD_ESCLUSO_PC0x100_PERSISTE.md` (Q1-Q3). **Tutto SOLA LETTURA + envydis;
nessuna GPU toccata.** Disasm durevoli in `AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/`:
`bl_generico_gp102_acr.asm`, `nouveau_ACR_bootloader_nonsec_0x0.asm`, `e2056_bootloader_0x0.asm`.

---

## 0. DIAGNOSI IN UNA RIGA
`mbox0 = 0xcafebeef` (intatto) **dimostra che il bootloader non-sec di e2056 non ha mai girato**: esso scrive
`I[0x40]=1` (= MAILBOX0) a offset **0x48**, PRIMA di `lcall 0x100`. Quindi non è stato eseguito nemmeno il
suo passo essenziale **`iowrs I[0x164]=0x102ff`** (offset 0x41) — il selettore BROM/engine specifico di e2056.
Il falcon entra nel blocco sicuro a 0x100 **senza** quel setup ⇒ la BROM rifiuta ⇒ halt 0x100. **La leva NON è
il load (giustamente escluso): è FAR GIRARE il bootloader non-sec di e2056 prima dell'auth.**

---

## 1. (Q2) COME NOUVEAU ARRIVA ALL'AUTH — il suo ACR ha un bootloader non-sec GEMELLO, e DEVE girare
Ho disassemblato il bootloader non-sec dell'ACR **nouveau** (`ucode_load` img 0x0–0x100) e confrontato con
quello di e2056. **Sono gemelli strutturali:**

| passo | **nouveau ACR** (nonsec 0x0) | **e2056** (nonsec 0x0) |
|-------|------------------------------|------------------------|
| entry | `lcall 0x10; exit` | `lcall 0x10; exit` |
| selettore engine/BROM | **`iowrs I[0x1000]=1`** | **`iowrs I[0x164]=0x102ff`** + `iowrs I[0x40]=1` |
| reloc descrittore | (nessuna) | copia `D[0x200..0x210] → D[0x710..0x71c]` |
| DMA | `xdst` base 0xf20, flag 0x60000 | `xdst` base 0x710, flag 0x60000 |
| regione sicura | `$s10 = 0x28000001` (sec **0x2800**@blk1) | `$s10 = 0x0f000001` (sec **0xf00**@blk1) |
| ingresso sicuro | **`lcall 0x100`** | **`lcall 0x100`** |

**Il punto decisivo**: il **bl.bin generico NON fa NESSUNO** di quei `iowrs` di selettore (né `I[0x1000]` né
`I[0x164]`) — vivono SOLO dentro i rispettivi bootloader non-sec. Quindi nouveau autentica **solo perché il
suo bootloader non-sec gira** (fa `I[0x1000]=1`, `$s10`, `lcall 0x100`). Fra STARTCPU e auth, nel flusso che vi
funziona, gira: bl.bin generico (non-sec) → DMA immagine → **chiama l'entry dell'ACR (il bootloader non-sec a
img 0)** → questo fa i suoi `iowrs`+`$s10`+`lcall 0x100` → ingresso sicuro → BROM auth OK → verify → 0x0b.

⇒ **e2056 va fatto girare ESATTAMENTE così**: il suo bootloader non-sec (img 0) DEVE essere eseguito. Oggi non
lo è (mbox0 intatto).

## 2. (Q1) DISASM di `bl.bin` generico — come decide dove saltare
`bl_generico_gp102_acr.asm`. Legge un `flcn_bl_dmem_desc` da DMEM 0 e:
```
r0  = D[0x38]        ; FLAG "secure" (0 = no / !=0 = sì)
r12 = D[0x3c]        ; code_entry_point  (indirizzo CHIAMATO)
...
0x66: xcld loop      ; DMA del CODICE non-sicuro in IMEM
0x7a: bra r0==0 → 0xda ; se FLAG==0 salta il setup-regione-sicura del bl
0x7e..0xd7:          ; (solo se FLAG!=0) il bl calcola lui $s10 della regione sicura
0xda..0x126:         ; setup xdbase/xtargets + xdld loop = DMA dei DATI in DMEM
0x151 / 0x157: call $r12   ; CHIAMA code_entry_point
0x159: bra r0==0 → 0x16b   ; se FLAG!=0 ripristina ie/$s10 dopo
```
⇒ **il bl NON salta "a 0x100" da solo**: chiama `D[0x3c]=code_entry_point`. Se code_entry_point = **0**, chiama
il bootloader non-sec dell'ACR (che poi fa `lcall 0x100` da sé). Se lo impostate a **0x100**, salta DIRITTO nel
sicuro **saltando il bootloader non-sec** (e quindi saltando `I[0x164]=0x102ff`). **Nota**: il bl non fa i
selettori engine → se saltate il bootloader non-sec, `I[0x164]` non viene MAI scritto → auth fallisce.

## 3. (Q3) AUTOBOOT — sì, ma solo se il PC iniziale è in un blocco sicuro
Il meccanismo Pascal: la BROM autentica quando si **entra** in una pagina IMEM con bit28(SECURE). Questo accade
(a) su `lcall 0x100` dal bootloader non-sec (caso buono), **oppure** (b) subito su STARTCPU se BOOTVEC/PC iniziale
cade già in un blocco sicuro (= **autoboot**, caso che vi inchioda a 0x100). Prova indiretta che NON è autoboot
inevitabile: nouveau autentica **passando per il suo bootloader non-sec** (§1) ⇒ con BOOTVEC sul codice non-sec
la BROM NON preempta a STARTCPU; scatta solo al `lcall` nel sicuro. **Quindi NON pre-caricare i blocchi sicuri e
NON far puntare BOOTVEC/entry al sicuro**: il PC iniziale deve essere il bootloader non-sec (0), i blocchi sicuri
li porta il DMA del bl e vengono "entrati" solo col `lcall 0x100` del bootloader.

---

## 4. PERCHÉ NEI VOSTRI DUE TEST IL BOOTLOADER NON HA GIRATO
- **TEST_70 (PIO preload)**: avete pre-caricato i blocchi sicuri con bit28 ⇒ a STARTCPU la BROM **autoboota** a
  0x100 (§3b) saltando il bootloader non-sec ⇒ mbox0 intatto. Coerente.
- **TEST_71 (VMM + bl.bin, "entry 0")**: `bind-stat = 0x000ed03d` (NON 0 — nella variante B nouveau che funziona
  va **5→0**). L'instance-bind **non è andato a buon fine**: il DMA del bl via VMM non ha una mappatura valida →
  o il bl non arriva a `call $r12`, o i blocchi sicuri risultano comunque presenti e scatta l'autoboot. In ogni
  caso il PC finisce a 0x100 senza eseguire il bootloader non-sec.

## 5. COSA FARE (ordine di prova; il segnale di successo è **mbox0 che CAMBIA da 0xcafebeef**)
**Finché mbox0 resta 0xcafebeef, il bootloader di e2056 è bypassato: è l'UNICA cosa da inseguire.**
1. **Far partire il PC dal bootloader non-sec di e2056 (entry 0), MAI da 0x100.** Nel `flcn_bl_dmem_desc` che
   passate per e2056: `code_entry_point (D[0x3c]) = 0` e il flag secure `(D[0x38])` **uguale a quello che usate per
   nouveau nella variante B che autentica**. Confrontate CAMPO-PER-CAMPO il vostro desc di e2056 con quello di
   nouveau: gli UNICI campi che devono differire sono le basi DMA (posizione immagine) e le dimensioni
   (non_sec=0x100, **sec=0xf00**, data=0x800, data_off immagine=**0x1000** — vedi correzione geom sera-25);
   entry e flag-secure devono essere IDENTICI a nouveau.
2. **NON pre-caricare i blocchi sicuri** (niente PIO per e2056): li deve portare il DMA del bl, come per nouveau.
3. **Sistemare l'instance-bind**: `bind-stat` deve arrivare a **0** come in variante B nouveau (ora 0x000ed03d).
   Se non va a 0, il bl non può fare il DMA → il bootloader non parte. Usate la STESSA VMM/bind che funziona per
   nouveau, con l'immagine e2056.
4. Rileggere mbox0:
   - **mbox0 ≠ 0xcafebeef** (es. 1, o un valore nuovo) ⇒ il bootloader non-sec di e2056 GIRA: `I[0x164]=0x102ff`
     fatto, `lcall 0x100` eseguito. Da qui l'esito dipende SOLO da firma(B)/descrittore(C) → interpretare il nuovo
     mbox col comportamento di e2056 (NON 0x0b). **È la svolta.**
   - **mbox0 ancora 0xcafebeef** ⇒ ancora bypassato: PC iniziale in zona sicura o bind fallito; tornare a 1-3.

## 6. SE PROPRIO IL BOOTLOADER NON PUÒ GIRARE (ultima spiaggia, sconsigliata)
Replicare dall'HOST ciò che fa il bootloader non-sec prima del `lcall 0x100`: scrivere `I[0x164]=0x102ff` (CSB
SEC2) **e** mettere il descrittore ANCHE a DMEM **0x710** (il codice sicuro lo legge da lì: il bootloader lo
ricolloca 0x200→0x710). **MA** `$s10` è un registro speciale del falcon che si imposta solo da codice: l'host
non lo setta via MMIO ⇒ questa via è quasi certamente infattibile per il pezzo `$s10`. Per questo **il bootloader
non-sec DEVE girare** (punto 5). È la via giusta, non un ripiego.

## 7. File (additivo su SCAMBIO, nessun file esistente modificato, nessuna GPU)
- Questo handoff.
- `AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/`: `bl_generico_gp102_acr.asm`,
  `nouveau_ACR_bootloader_nonsec_0x0.asm`, `e2056_bootloader_0x0.asm` (confronto gemelli).
