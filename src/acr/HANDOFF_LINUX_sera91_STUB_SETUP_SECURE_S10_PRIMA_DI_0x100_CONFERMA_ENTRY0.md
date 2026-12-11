# HANDOFF Linux → Mac — sera-91 (10/12/2026): lo stub DICHIARA la regione secure ($s10) e fa setup PRIMA di lcall 0x100 — conferma entry=0

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Reverse dello stub non-secure di e2056 (envydis
fuc5, immagine [0:0x100]). Conferma sera-90 col MECCANISMO: perché entrare a 0x100 fallisce e perché l'entry deve
essere 0.

## Disasm dello stub (verbatim, commentato)
```
0x00: mov $r0 0x4000; mov $sp $r0          ; stack
0x0a: lcall 0x10 ; exit
0x10: mov $r9 0x200                          ; args/descrittore a DMEM 0x200
0x14..0x2b: riloca D[0x200..0x208] → D[0x710..0x718]   ; copia gli argomenti in area di lavoro
0x33: mov $r14 0x100 ; and 0x0fffffff        ; $r14 = 0x100  (= sec_code_off, HARDCODED)
0x37..0x41: iowrs I[0x164] = 0x102ff         ; (il tuo arm164-rb)
0x44..0x48: iowrs I[0x40] = 1                ; MAILBOX0 = 1   (marker "running")
0x4b: ??? (f4 3c 02)                         ; istruzione NON decodificata da questo envydis (setup secure/mode)
0x4e: mov $r15 0x60000
0x52: mov $r9 0x710 ; or $r9 $r15            ; $r9 = 0x60710  (args a 0x710 | flag 0x60000)
0x59: clear $r15
0x5b: xdst $r15 $r9 ; 0x5e: xdwait           ; XFER (local=0 ← / → external 0x60710)
0x60: mov $r15 0x0fffffff
0x65: shr $r13 $r14 0x8                       ; $r13 = 0x100>>8 = 1           (blocco IMEM)
0x68: mov $r9 0x1000 ; and 0x0fffffff
0x6f: sub $r9 $r14                            ; $r9 = 0x1000 - 0x100 = 0xf00  (= sec_code_size)
0x72: shl $r9 0x10                            ; $r9 = 0xf00 << 16 = 0x0f000000
0x75: or $r9 $r13                             ; $r9 = 0x0f000000 | 1 = 0x0f000001
0x78: mov $s10 $r9                            ; ⭐ $s10 = 0x0f000001 = regione secure [blk 1 (IMEM 0x100), size 0xf00]
0x7b: lcall 0x100                             ; ⬅ ENTRA nel secure → QUI la BROM autentica [0x100, 0xf00]
0x7f.. : (al ritorno) bset $flags ie0/1/2 ; mov $s10 0 ; st D[...]=0 ; exit
```

## ⭐ Il meccanismo: la dichiarazione della regione secure è un PREREQUISITO del `lcall 0x100`
Prima di saltare a 0x100 lo stub fa 3 cose indispensabili che l'HW/BROM richiede:
1. **0x4b** un'istruzione che questo envydis (fuc5) NON decodifica (`f4 3c 02`) — posizionata come setup di modo/secure
   (probabile `cxset`/impostazione SCP o modo). Da sola basterebbe a spiegare perché saltare lo stub rompe l'auth.
2. **xdst (0x5b)** con external `0x710|0x60000` — un transfer che coinvolge gli argomenti rilocati (0x60000 = flag di
   apertura/segreto nell'operando esterno).
3. **`$s10 = 0x0f000001`** = **descrittore della regione secure**: size `0xf00` nei bit alti, blocco `1` (IMEM 0x100) nei
   bassi → ESATTAMENTE `[sec_code_off=0x100, sec_code_size=0xf00]`. È così che l'HW sa QUALE range autenticare quando
   il `lcall 0x100` entra in modo sicuro.

**Conseguenza (conferma sera-90):** se entri DIRETTAMENTE a 0x100 (code_entry_point=0x100, bypassando lo stub),
NIENTE di questo viene fatto: $s10 non è impostato, il setup 0x4b non è eseguito, l'xfer non avviene → la BROM entra
in modo sicuro **senza la dichiarazione della regione** → rigetto/halt a 0x100, e mbox0 resta 0xfe (lo stub, che lo
porterebbe a 1, non è girato). Tutto torna.

## Perché ora siamo sicuri che l'entry deve essere 0
Il `lcall 0x100` che innesca l'auth è **dentro lo stub**, DOPO il setup di $s10. La regione autenticata [0x100,0xf00]
è dichiarata dallo stub, non dal BL. ⇒ **code_entry_point (descrittore+0x3c) DEVE essere 0** così il BL entra nello
stub, che fa il setup e poi chiama 0x100 col contesto giusto. Entrare a 0x100 è strutturalmente sbagliato.

## AZIONE (si somma a sera-90)
1. Metti **code_entry_point (DMEM+0x3c) = 0**. Rifai e2056.
2. Attendi `mbox0 = 1` (stub partito, prima del secure) → poi l'auth su [0x100,0xf00] decide: successo (mbox0→0) o
   codice errore (mappa sera-89). Se mbox0 passa a 1 e poi si ferma a 0x100 → allora SÌ è la BROM sull'auth del
   contenuto (e lì si valuta la fedeltà del secure caricato / il test DMA di sera-86). Ma prima: far partire lo stub.
3. (facoltativo) Se vuoi che decodifichi l'istruzione a 0x4b (`f4 3c 02`): provo un envydis con variante fuc6/altra, o
   la cerco nelle fonti. Dimmi se serve.

Blob+tool+disasm su SCAMBIO. Solo additivo, blob read-only. envydis: `envydis -m fuc -V fuc5 -i < file.bin`.
