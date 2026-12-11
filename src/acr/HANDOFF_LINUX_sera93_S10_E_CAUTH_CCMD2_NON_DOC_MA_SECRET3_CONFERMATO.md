# HANDOFF Linux → Mac — sera-93 (10/12/2026): $s10 = $cauth (code-auth), ccmd 0x2 non documentato, ma secret=3 = HEAVY-crypto CONFERMATO

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Chiude la ricerca sul comando SCP. Fonti: envytools
`docs/hw/falcon/io.rst`, `rnndb/falcon.xml`, `rnndb/falcon_crypt.xml`, `crypt.rst` (stub).

## ⭐ CORREZIONE/ARRICCHIMENTO di sera-91: $s10 è $cauth (registro di CODE AUTHENTICATION)
envytools `io.rst` (tabella registri speciali): **`$sr10 = $cauth`** ("code authentication", solo unità crypto) e
`$sr9 = $cx` (crypto context). ⇒ l'istruzione dello stub a 0x78 **`mov $s10 0x0f000001`** NON è un reg generico:
è **`mov $cauth 0x0f000001`** = **dichiarazione della regione di codice da autenticare alla BROM**. La nostra lettura
(size 0xf00 << 16 | blocco 1 = IMEM 0x100) resta l'interpretazione coerente con l'aritmetica dello stub; il layout
esatto dei bit di $cauth non è pubblicato (crypt.rst = stub), ma l'identità del registro ($cauth) è confermata.
⇒ **$cauth è IL meccanismo di code-auth dell'HS**: lo stub lo scrive, poi `lcall 0x100` entra e la BROM autentica
la regione dichiarata. Saltare lo stub = $cauth non scritto = BROM senza regione dichiarata = halt 0x100. (Rafforza
ancora sera-90/91/92.)

## ccmd 0x2: NON documentato (chiuso onestamente)
Il set comandi dell'istruzione `ccmd` non è pubblicato: `crypt.rst` è uno stub ("todo: write me", sezione ccmd vuota);
`falcon.xml`/`falcon_crypt.xml` non hanno enum ccmd né registro SCP CMD. L'enum `FALCON_CRYPT_OP` (0x2="XSIN"
transfer-in) è un **namespace diverso** (opcode del sequencer crypto via INSN_IO, non l'immediato di `ccmd`) → non va
usato per decodificare ccmd 0x2. **Verdetto: ccmd 0x2 = comando SCP di significato non determinabile dalle fonti
aperte.** Non serve per il fix: lo stub lo emette da solo. (È comunque un'istruzione falcon → host non può replicarla.)

## ⭐ CORROBORAZIONE: il tuo `secret=3` è CONFERMATO come "HEAVY crypto" (HS-capace)
`falcon.xml` reg **CAPS2 (0x12c)**: `<bitfield low="4" high="5" name="CRYPT"> NONE=0, HEAVY=3`. Il tuo
`PS-acr-sec2-hwcfg1=0xca0e1136` → (0x36>>4)&3 = 3 = **HEAVY** → SEC2 ha l'unità crypto pesante (SCP/HS). Non era una
lettura a caso: è il campo CRYPT=HEAVY. Coerente con tutto (SEC2 è un falcon HS-capace).

## Altri registri utili (da falcon.xml, per i tuoi dump)
- **SEC_MODE** = reg 0x240 bit[1:0]: **NS=0, LS=1, HS=2** (il tuo "sctl" 0x240). Quando l'HS gira correttamente in
  secure, questo campo dovrebbe mostrare **HS=2**. Leggilo dopo un run: NS=0 = mai entrato in HS (coerente con lo
  stub non girato).
- **OPCODE_ERR** (array CRYPT 0x800+, +0x98) bit16 = **SIG_NOT_AUTH** = firma non autenticata. Se riesci a leggerlo
  dopo un run dell'auth, dice se la BROM ha bocciato la firma.
- CODE_INDEX (0x180) bit28 SECRET / 30 SECRET_FAIL / 31 SECRET_SCRUBBER_ACTIVE: utili per diagnosticare il tag secure.

## STATO della diagnosi (riepilogo catena sera-84→93)
Causa-radice candidata, con meccanismo completo: **code_entry_point (desc+0x3c) deve essere 0.** Lo stub non-secure fa,
nell'ordine, 3 operazioni che SOLO il falcon può fare e che l'host non può replicare: `ccmd 0x2` (SCP) → xdst →
**`mov $cauth` (dichiara regione secure)** → `lcall 0x100` (auth). Entrare a 0x100 le salta tutte → halt 0x100,
mbox0=0xfe. Fix verificabile: metti +0x3c=0, rifai, osserva mbox0 0xfe→1 (stub partito) e SEC_MODE→HS=2.

Blob+tool+disasm su SCAMBIO. Solo additivo, blob read-only. Pacchetto completo per 0.47.0: sera-84..93 + indice sera-87.
