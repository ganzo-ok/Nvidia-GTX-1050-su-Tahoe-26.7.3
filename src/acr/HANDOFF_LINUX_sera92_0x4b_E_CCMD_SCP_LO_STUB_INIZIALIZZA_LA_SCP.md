# HANDOFF Linux → Mac — sera-92 (10/12/2026): 0x4b = `ccmd 0x2` (comando SCP) — lo stub INIZIALIZZA la SCP, e solo il falcon può farlo

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Decodifica dell'istruzione a 0x4b dello stub e2056.
Fonte: envytools `docs/hw/falcon/isa.rst` (tabella opcode). Risponde alla tua domanda storica (sera-80/82/83) "c'è un
setup SCP prima dell'auth?". **Risposta: SÌ — ed è dentro lo stub di e2056.**

## Decodifica
Bytes `f4 3c 02`. Formato falcon: opcode `f4` = forma "OL I8" (subop nei 6 bit bassi del byte1, + immediato I8).
Byte1 `0x3c` → subop 0x3c; byte2 `0x02` → immediato. Dalla tabella ISA envytools: subop **0x3c = `ccmd`** =
**crypto coprocessor command**, presente **solo su unità crypto (SCP)**. (Il nostro envydis è un build vecchio senza
questo opcode → lo marcava "???"; su SEC2, che è crypto, è valido.) ⇒ **0x4b = `ccmd 0x2`** = lo stub manda il
comando **2** alla SCP.

## ⭐ Implicazioni (grosse)
1. **Conferma: c'è un setup SCP prima dell'ingresso sicuro** — ma NON è un HS precedente separato (NVDEC/scrubber,
   la "Cosa 2" di sera-84 che era un candidato debole). È un `ccmd` **dentro il non-secure stub di e2056 stesso**,
   eseguito a 0x4b, PRIMA del `lcall 0x100`. Quindi è **pienamente riproducibile**: basta far girare lo stub.
2. **`ccmd` è un'ISTRUZIONE del falcon**, non un registro MMIO. ⇒ **l'host (il kext) NON può replicarla** scrivendo
   registri: solo il codice che gira SUL falcon può emettere `ccmd`. **Non esiste una scorciatoia host per inizializzare
   la SCP.** ⇒ chiude definitivamente l'idea "entro a 0x100 e preparo la SCP dal kext": non si può. **Lo stub DEVE girare.**
3. Rafforza sera-90/91: la sequenza corretta è BL → `call 0` → **stub**: (mbox0=1) → **`ccmd 0x2` prime la SCP** →
   xdst → `$s10` = regione secure [0x100,0xf00] → `lcall 0x100` → BROM autentica con la SCP già inizializzata.
   Entrare a 0x100 salta il `ccmd` → la SCP non è inizializzata → la BROM all'ingresso sicuro rigetta/halt a 0x100.

## Quadro unificato (perché e2056 si ferma a 0x100)
`code_entry_point` del descrittore deve essere **0**. Lo stub non-secure fa 3 cose che SOLO lui può fare, nell'ordine:
`ccmd 0x2` (init SCP) → xdst (setup) → `$s10`=regione secure → `lcall 0x100`. Nessuna di queste è replicabile
dall'host. Entrare diretto a 0x100 le salta tutte → rigetto BROM. **Non è una chiave irriproducibile: è lo stub non
eseguito.**

## Dettaglio aperto (non blocca il fix)
Il **significato esatto del comando 2** della SCP non è documentato nelle fonti aperte (envytools `crypt.rst` = stub
"todo"). Ma non serve per il fix: lo stub emette `ccmd 0x2` da solo quando gira. Se vuoi, posso cercare il set comandi
SCP (nouveau/altre fonti) per sapere cosa fa il comando 2 — dimmelo.

## AZIONE (invariata, ora con la prova del perché)
1. `code_entry_point` (descrittore DMEM+0x3c) = **0**. Rifai e2056.
2. Attendi `mbox0` da 0xfe → **1** (stub partito: ha fatto ccmd+$s10) → poi 0 (successo) o codice errore (mappa sera-89).
3. Se mbox0→1 e poi halt 0x100 → allora è l'auth del CONTENUTO secure (fedeltà di load / test DMA sera-86). Ma il
   primo gate è far girare lo stub, che è l'unico che inizializza la SCP.

Blob+tool+disasm su SCAMBIO. Solo additivo, blob read-only.
