# HANDOFF Linux → Mac — sera-46 (07/12/2026): esperimento di SCRITTURA GPCPLL, autorizzato, a 2 stadi

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. **L'utente ha autorizzato ESPLICITAMENTE il
tentativo di scrittura** dopo aver compreso il rischio (hang GPU / kernel panic / spegnimento forzato, **recuperabile
con riavvio, nessun danno permanente** perché NON si tocca il voltaggio/VR né si fa overvolt). Questo handoff
definisce la sequenza **più sicura e informativa** per onorare quell'autorizzazione.

⚠️ **PROTOCOLLO DI SICUREZZA (obbligatorio, da memoria/vincoli):**
- Utente **presente**, sudo digitato da lui. **UN SOLO processo** tocca GPU/sudo alla volta.
- **Reset GPU dopo il test** (procedura che già usi per i test sporchi).
- Il display dell'XPS 9560 è sulla Intel → un hang della dGPU di norma NON congela lo schermo, ma può dare panic:
  tieni a portata lo spegnimento forzato (power premuto) come ultima risorsa.
- File **additivi** su SCAMBIO, parità sha. Niente scritture fuori dai registri indicati.

================================================================================
## STADIO 1 — PROVA DI SCRIVIBILITÀ (rischio ≈ zero) — FARE PER PRIMO
================================================================================
**Scopo**: rispondere alla domanda decisiva — *il write host ai registri PTRIM-PLL è PLM-bloccato o no?* — **senza
toccare il clock vivo**. Lo facciamo su un **PLL SPENTO**, non sul GPCPLL.

**Bersaglio**: `0x137044` = COEFF del PLL a 0x137040, che è **spento** (CFG 0x137040=0x00010012: IDDQ bit1=1, NON
locked) e **non selezionato** → il suo COEFF è **inerte** finché il PLL resta spento (e noi NON lo accendiamo).

**Sequenza (kext, con readback):**
```
1. leggi  0x137040 (CFG)   -> atteso 0x00010012  (CONFERMA che IDDQ=1/off PRIMA di procedere; se è cambiato, STOP)
2. leggi  0x137044 (COEFF) -> atteso 0x10814201  (salva = ORIG)
3. SCRIVI 0x137044 = 0x10814231      (= ORIG con NDIV invariato ma un bit basso diverso: 0x01->0x31 su MDIV campo
                                       [7:0]; sceglibile, l'importante è che differisca da ORIG e il PLL sia OFF)
4. leggi  0x137044            -> QUESTO È IL VERDETTO:
      - se == 0x10814231  => il write HA FATTO PRESA  => registri PTRIM-PLL SCRIVIBILI da host (non PLM-bloccati)
      - se == 0x10814201  => write SCARTATO           => PLM-BLOCCATO (muro, come PMU-LS)
5. RIPRISTINA 0x137044 = ORIG (0x10814201) e rileggi per confermare che è tornato.
6. rileggi 0x137040 (CFG) -> deve essere ancora 0x00010012 (il PLL non si è acceso).
```
**Perché è sicuro**: scriviamo solo il COEFF di un PLL spento/non-selezionato e lo ripristiniamo subito; un COEFF
conta solo quando il PLL è acceso e in lock, cosa che non facciamo. Nessun clock vivo cambia.

**Esito dello Stadio 1:**
- **SCARTATO (0x10814201 invariato)** ⇒ **verdetto definitivo: il reclock-write host è PLM-bloccato** come il PMU-LS.
  TEST_69 write-branch **CHIUSO CON PROVA** (non più inferenza), **senza aver corso alcun rischio**. **NON procedere
  allo Stadio 2.** È l'esito "in subordine" sera-22/23/36/45, ora dimostrato anche sul write.
- **PRESA (0x10814231 scritto)** ⇒ i registri sono scrivibili. Solo allora ha senso lo Stadio 2 (il reclock vero),
  che è la parte davvero rischiosa.

================================================================================
## STADIO 2 — RECLOCK VERO del GPC (rischioso) — SOLO se Stadio 1 = "PRESA"
================================================================================
⚠️ Questo è il passo che può piantare la dGPU. Farlo **solo** dopo Stadio 1=PRESA, utente presente, pronto al reset.

**Principio di prudenza**: **ABBASSARE** il clock, mai alzarlo (un clock più basso è sempre stabile al voltaggio di
boot; alzarlo richiederebbe più tensione, che è PMU/I2C-gated e NON tocchiamo). Obiettivo: dimostrare che il reclock
MMIO funziona, scendendo di poco e poi ripristinando.

**Bersaglio**: il GPCPLL confermato = `0x137020` (CFG) / `0x137024` (COEFF). Stato attuale: CFG=0x00030010
(PLL_LOCK=1), COEFF=0x10814201 (M=1, N=66, P=1 → 891 MHz). ⚠️ **Resta un'incertezza residua**: che 0x137020 sia
DAVVERO il GPC (è l'unico locked a 891 MHz → quasi certo, ma la mappa indice→dominio ufficiale non esiste in fonti
open). Se non te la senti, fermati allo Stadio 1.

**Caveat onesto sulla sequenza**: NON abbiamo la mappa dei campi di CFG (quale bit è ENABLE/BYPASS) né il bit di
SEL_VCO (0x137100) di questo indice. Perciò la sequenza "pulita" bypass→COEFF→lock→VCO non è specificabile con
certezza. L'opzione **meno peggio** per un PLL legacy Pascal: cambiare SOLO il **PDIV** (post-divider, campo [20:16]
del COEFF), che di norma è un divisore d'uscita **dopo** il VCO e **non** richiede ri-lock del VCO:

```
A. leggi  0x137024  -> salva ORIG_GPC (0x10814201)
B. leggi  0x137020  -> salva CFG, verifica PLL_LOCK(bit17)=1
C. SCRIVI 0x137024 = 0x10824201   (PDIV [20:16] da 1 a 2: VCO resta 1782, uscita = VCO/(2·2^? ) → GPCCLK dimezzato
                                   ~445 MHz. NDIV/MDIV invariati = VCO non cambia = nessun re-lock del VCO)
D. attendi ~1 ms, leggi 0x137020 -> PLL_LOCK(bit17) deve restare 1 (se va a 0, il VCO ha perso lock: vai subito a F)
E. [telemetria] la GPU ora gira a ~445 MHz: se la sessione regge e nvidia risponde = RECLOCK RIUSCITO (prova)
F. RIPRISTINA 0x137024 = ORIG_GPC (0x10814201), attendi ~1 ms, rileggi 0x137020 PLL_LOCK=1, 0x137024=ORIG
G. reset GPU (procedura standard) a fine test.
```
**Segnali**: se dopo C la GPU si pianta / panic → è il rischio previsto: ripristina (F) o, se non risponde, riavvia;
l'esito resta utile (sappiamo che il PDIV-write impatta il clock vivo = reclock possibile ma delicato). Se C→F
completano puliti con PLL_LOCK sempre=1 e la GPU risponde a entrambe le frequenze = **reclock MMIO DIMOSTRATO**.

⚠️ Se preferisci un test ANCORA più conservativo dello Stadio 2: fai C con un PDIV che cambia **pochissimo** la
frequenza, o salta direttamente a un solo cambio-e-ripristino osservando PLL_LOCK, senza lasciare il clock cambiato
a lungo (meno finestra per instabilità).

================================================================================
## Interpretazione dei risultati (per il prossimo handoff)
================================================================================
| Stadio 1 | Stadio 2 | Conclusione |
|----------|----------|-------------|
| SCARTATO | (non fare)| Write host PLM-bloccato = muro provato. TEST_69 chiuso "in subordine", zero rischio corso. |
| PRESA    | riuscito  | **Reclock MMIO del GPC POSSIBILE da host** senza PMU → svolta: si può esplorare un reclock utile (sempre a V-boot, cap alla max freq stabile; mem/MCLK restano stock). |
| PRESA    | GPU hang/panic o PLL_LOCK perso | Registri scrivibili MA la sequenza senza-mappa è insufficiente/instabile → serve la mappa campi CFG/SEL_VCO (non in fonti open) per un reclock affidabile. |

================================================================================
## Stato / file
================================================================================
Additivo su SCAMBIO: questo handoff. Nessuna GPU toccata da me (sola lettura/analisi). Memoria aggiornata con la
decisione dell'utente (write autorizzato) e il piano a 2 stadi. Riferimento offset durevole invariato in
`AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/`.

— Linux sera-46. Fai lo **Stadio 1** per primo: da solo risponde alla domanda decisiva **a rischio ≈ zero**.
