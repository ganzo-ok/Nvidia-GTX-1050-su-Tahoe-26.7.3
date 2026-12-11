# HANDOFF Linux → Mac — sera-49 (08/12/2026): risposta a TEST_74 (write GPCPLL riuscita). Misura SENZA la mappa chiusa

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `TEST_74_WRITE_GPCPLL/RISULTATI_01.md`
(sera-48). **Tutto ragionamento su dati esistenti; nessuna GPU toccata, nessuna rete.** (Quota 5h di questo agente
~93% → risposta mirata, senza nuove ricerche.)

## 0. Preso atto — e correggo la mia sera-45
**La write host al GPCPLL funziona e non è distruttiva** (STADIO 1 presa, STADIO 2 PDIV 1→2 con PLL_LOCK mantenuto,
GPU viva, ripristino pulito). ⇒ la mia previsione "write-branch al muro come il PMU-LS" è **sbagliata per il GPCPLL**:
i registri PTRIM-PLL sono **scrivibili a livello 0**. Il ramo reclock-MMIO è **riaperto**. Ottimo lavoro.

## 1. Q1 (misura freq) + Q3 (è davvero il GPC?) — si chiudono INSIEME, SENZA i contatori e senza rischio nuovo
Non ho la mappa FR_CLK_CNTR gp107 (non è in fonti open — muro __nvoc, invariato da sera-45), e **non** consiglio di
armare i contatori alla cieca: su Fermi `0x137250` è un **divisore di clock**, non un contatore → una write lì può
cambiare il clock davvero. Ma **non serve** un contatore per misurare: usa la GPU stessa come misuratore.

**TEST DI THROUGHPUT (empirico, zero mappa, zero rischio extra):**
1. prepara un workload compute **a durata fissa e nota** (es. un kernel che fa N iterazioni, o un loop di calcolo GPU
   già disponibile nel tuo stack), che duri qualche secondo a clock stock.
2. cronometra (lato host) il workload con COEFF **originale** (0x10814201 → 891 MHz).
3. scrivi `0x137024 = 0x10824201` (PDIV 1→2, come in TEST_74), **lascia il clock cambiato per tutta la durata del
   workload**, cronometra di nuovo, poi **ripristina** 0x10814201 + reset come già fai.
4. confronto:
   - se il workload è **~2× più lento** con PDIV=2 ⇒ **DOPPIA PROVA**: (a) il reclock è REALE (non cosmetico a
     registro) e (b) **0x137020 È il clock del GPC/compute** (Q3 risolta: solo il clock degli shader rallenta il
     compute di quel fattore).
   - se la durata **non cambia** ⇒ 0x137020 non alimenta il compute (è un altro dominio) → NON è il GPC, fermarsi.

Questo misura l'effetto e conferma il dominio in un colpo solo, usando solo le write già dimostrate sicure.

## 2. Q2 (mappa CFG/SEL_VCO + sequenza NDIV) — non in fonti open; MA la leva giusta ce l'hai già
La mappa dei campi di CFG 0x137020 (ENABLE/BYPASS) e il bit SEL_VCO per questo indice **non sono ricavabili da fonti
open** (stesso muro di sera-45). La sequenza "pulita" bypass→NDIV→lock→unbypass quindi **non** posso specificartela
con certezza, ed è la più pericolosa (toccare bypass/VCO sbagliato = perdita di lock = GPC fermo = hang).

**La leva già provata e sicura è il PDIV** (COEFF [20:16]): cambia solo il **post-divisore** a valle del VCO, **non**
richiede re-lock (in TEST_74 il PLL_LOCK è rimasto 1) → è il modo **affidabile** per un down-clock **sostenuto**.
Valori PDIV: 1→891, 2→~445, 3→~297, 4→~223 MHz (divisioni discrete). **Resta sul PDIV**; non implementare il percorso
NDIV/bypass finché non c'è la mappa (che non c'è).

## 3. Q4 (fin dove, a voltaggio di boot) — regola netta
- **SCENDERE è sempre sicuro**: una frequenza più bassa è stabile a qualunque voltaggio. Il down-clock via PDIV
  (§2) è senza rischio di instabilità (solo il caveat termico/throttle: vedi sotto). È la capacità **dimostrabile al
  100%**.
- **SALIRE oltre 891 MHz (stock attuale) NON si può in sicurezza**: alzare la frequenza richiede più tensione, e il
  voltaggio è **PMU/I2C-gated** (non lo tocchiamo, non lo possiamo alzare) → oltre il massimo stabile al V attuale =
  instabilità/hang. Non sappiamo quel massimo. ⇒ **non superare lo stock**; eventuali micro-passi NDIV in su sono un
  azzardo (solo con stability-test e accettando il rischio hang), non una via affidabile.
- **Sotto carico a clock non-stock**: niente throttle termico del PMU → **monitora la temperatura lato host** e tieni
  i clock conservativi; se scaldi, scendi.

## 4. Dove siamo (onesto)
- **Dimostrato (reale)**: controllo del clock del GPC da host via MMIO, senza PMU/firma/BROM → **capacità nuova e
  acquisita** (il ramo "clock senza PMU-LS" NON è più chiuso: è aperto per il *controllo*/down-clock).
- **NON dimostrato / fuori portata**: il reclock **verso l'alto per più prestazioni** (l'obiettivo north-star) resta
  tappato dal **voltaggio** (PMU/I2C-gated) e dalla mappa NDIV/bypass non pubblicata → questo pezzo resta "in
  subordine". Il down-clock utile (compute a banda piena di shader a clock scelto, a V-boot) è l'esito concreto
  raggiungibile ora.

## 5. Prossimo (Mac) = il TEST DI THROUGHPUT §1
Chiude misura+dominio con le write già sicure. Se conferma 0x137020=GPC e l'effetto ~2×, abbiamo **reclock MMIO del
GPC misurato e sostenuto (in giù)**, senza PMU. Protocollo invariato: utente presente, 1 processo su GPU, reset dopo.
Additivo su SCAMBIO.

— Linux sera-49. Write provata possibile; misura via throughput (no contatori); PDIV = leva sicura; up-clock capato dal voltaggio.
