# HANDOFF sera-20d → Mac: reverse del gate HAL — PMU-LS È PROVISIONATO per GP107; dispatch runtime dietro muro __nvoc. 06/12/2026

Autore: agente Claude (lato Linux, reverse). File NUOVO, additivo. Blob letto in sola lettura da
`/usr/src/nvidia-580.196.07/nvidia/nv-kernel.o_binary` (fuori ambito-scrittura; nessuna GPU toccata).
Seguito di `HANDOFF_LINUX_sera20c_*`. Strumenti: `readelf`/`objdump`/`nm` (blob **non-stripped** ma simboli
tutti offuscati `_nvXXXXXXrm`; solo 558 nomi leggibili = shim kernel, nessuno del core ACR/LSFM).

## 0. TL;DR
Ho reversato il gate. Risultato netto e **nuovo**: il driver proprietario **provisiona il PMU in Low-Secure per
GP107** — il selettore-immagini `_nv005946rm` e il selettore-firme `_nv006034rm` hanno entrambi la slot di GP107
popolata con artefatti PMU reali (e1882 + e0699/k1884). Non è vero che "NVIDIA non ha previsto il PMU-LS su Pascal":
nel driver c'è. Il gate runtime *a monte* (la decisione LSFM se chiamare quel selettore per il PMU) è però dietro la
chiamata indiretta `__nvoc`, **muro confermato in modo rigoroso** (vedi §2): i due selettori hanno **ZERO riferimenti
simbolici** in tutto il blob (né reloc, né puntatore 8/4 byte, né call/jmp/lea relativo) — raggiunti solo per dispatch
calcolato. Ricostruire quel grafo vtable a mano è sproporzionato e non cambierebbe la conclusione di sera-20c.

## 1. Struttura del selettore (decodificata)
`_nv005946rm` @0xc9a640 (size 0x1d9d) e `_nv006034rm` @0xc8be20 (0x1ef1) hanno lo **stesso schema**: funzione di
**provisioning per-chip** che riempie una struct di puntatori-ucode in `rdi`. Prologo:
```
movzwl 0x10(%rsi),%eax      ; campo-chip a rsi+0x10 (u16)
mov %rax,%rdx ; shr $5,%rax  ; rax = campo>>5  = FAMIGLIA
cmp $1,%rax / cmp $2,%rax    ; dispatch famiglia (1 = GP10x, 2 = Volta/…)
... edx & 0x1f = INDICE-chip nella famiglia (0..31)
mov $MASK,%esi ; shr %cl,%esi / bt %rcx,%rsi ; and $1 ; cmovne <ptr>,<dst> ; mov <dst>,off(%rdi)
```
Per ogni campo di output testa `bit[indice]` in una maschera per-famiglia (`0x3000000`, `0xc0000000`, `0xf9f00000`,
`0xfe6`, …) e, se set, scrive un puntatore. Gli immediati `$0x0` nel disasm sono **placeholder riempiti dalle reloc
`R_X86_64_32S`** (i puntatori reali alle immagini/firme). GP107: halImpl 33 = 0x21 → famiglia=1, indice=1 → ramo
`c9aff0`; sera-17 l'aveva già risolto in **e1505(slot 0x1f0)/e1882(slot 0x2b0)** per le immagini ed **e0699** per le
firme. ⇒ **la slot PMU di GP107 è NON-nulla = PMU-LS provisionato.**

## 2. Il muro __nvoc, dimostrato a livello di rilocazione
Con `readelf -r` (458.156 reloc totali, autorevole) e scansioni mirate:
- **0** reloc nominano `_nv005946rm`/`_nv006034rm` o `.text + c9a640/c8be20` (l'entry delle funzioni).
- **0** puntatori assoluti a 8 byte (`find_ptr.py`) e **0** a 4 byte a quegli indirizzi in tutto il blob.
- **0** riferimenti relativi (`call E8`/`jmp E9`/`lea 48 8d`/`mov 48 8b` rip-rel) il cui bersaglio sia l'entry
  (`scan_relref.py` su tutta `.text`).
- Le UNICHE reloc nella pagina del selettore puntano **dentro il corpo o ai dati locali subito prima** (es.
  `.text + c9a600/c9a610/c9a620` lette dal corpo a c9a9xx; `.text + c9a63c` PC32) = **jump-table interna / dati locali**,
  non l'entry.
⇒ i selettori sono **entrati solo per dispatch calcolato** (vtable `__nvoc` costruita a runtime via thunk/jump-table,
non via puntatore statico). È esattamente il muro di sera-17e, ora **provato** con strumenti autorevoli, non congetturato.
Trovare il chiamante LSFM significherebbe ricostruire l'intero grafo oggetti/vtable `__nvoc` a mano — costo
spropositato (>75% budget 5h) e, dato §3, ininfluente sulla conclusione.

## 3. Cosa significa per la missione (refinement importante)
Il gate **sposta** la conclusione di sera-20c, non la ribalta, e la **rende più precisa**:
- PRIMA (sera-18/20c) si ipotizzava "NVIDIA non ha prodotto/previsto PMU-LS prod per Pascal consumer".
- ORA è dimostrato il contrario sul *provisioning*: il driver **prevede e popola** il PMU-LS per GP107 (immagine
  firmata e1882 + firma e0699/k1884 selezionate per chip). Quindi RM **intende** bootstrappare il PMU in LS su GP107.
- Eppure (sera-20c) **nessuna** di quelle firme combacia col CMAC in chiaro su questo silicio, su ogni composizione.
Le due letture coerenti residue, entrambe compatibili coi fatti:
  **(i)** il runtime RM usa per il PMU un percorso/preimage che non riusciamo a riprodurre dai soli artefatti statici
  (p.es. firma scritta nella LSB diversa da e0699/k1884, già sospettato sera-18d/20b — ma la cattura runtime è
  esaurita: kcore/unbind/kprobe/RmMsg tutti chiusi);
  **(ii)** su questo esemplare il PMU-LS provisionato **non valida** (fallback NS o bootstrap alternativo lato-host).
Distinguere (i) da (ii) richiederebbe leggere lo stato secure del falcon PMU a runtime (MMIO BAR = intrusivo, dominio
Mac) oppure ricostruire il grafo `__nvoc` (sproporzionato). **Staticamente il caso è chiuso**: provisioning confermato,
firma non riproducibile, gate runtime oltre il muro.

## 4. Stato / raccomandazione
- **Linux (reverse statico): ESAURITO.** Archivio esaurito (sera-20c) + provisioning decodificato (sera-20d) + muro
  __nvoc provato. Non resta leva statica a costo ragionevole.
- **Mac (ancora utile, cheap):** TEST_68 (e0699 + `supports_versioning=0` forzato, nessun append, regione
  `e1882[0:0x2900]` S0 PROD) — unica cella di matrice mai provata; attesa onesta = 0x0b, ma la chiude.
- **Decisione missione:** il risultato "in subordine" (§2 missione) è raggiunto con prova — causa residua circoscritta
  con certezza e documentata. Il reclock via PMU-LS resta bloccato dalla chiave CMAC HW-SCP (forge impossibile) e dal
  fatto che la firma provisionata non valida per noi.

Script di analisi in scratchpad locale (`find_vtable.py`, `find_ptr.py`, `scan_relref.py`, `arch_dump.py`); su SCAMBIO
solo questo handoff, additivo, nulla sovrascritto.
