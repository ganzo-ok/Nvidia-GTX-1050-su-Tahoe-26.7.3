# Analisi 38 – B2 come ricognizione per B1 (29/11/2026)
Deciso con l'utente: la questione "usare la GTX veloce su macOS" resta chiusa come obiettivo. B2 **non** serve a verificare le prestazioni
(già note: la scheda va al massimo su Windows/Linux col driver NVIDIA). B2 serve a **registrare come il driver NVIDIA sblocca e pilota il
PMU**, per ricavare la materia prima di B1 (rifarlo nel nostro kext su macOS).

## Metodo: intercettare il driver mentre fa il reclock (mmiotrace)
Stessa tecnica del Test 25, ma sul **driver proprietario** invece che su nouveau. `mmiotrace` (presente nel kernel della live,
`CONFIG_MMIOTRACE=y`) marca le pagine MMIO come non presenti: ogni lettura/scrittura ai registri della GPU viene intercettata e
registrata (indirizzo, valore, R/W, dimensione). È una "intercettazione" di tutti i dialoghi driver↔GPU.

Sequenza (una sessione Linux):
1. Accendere mmiotrace **prima** di caricare il driver NVIDIA (altrimenti le mappature già fatte non vengono tracciate).
2. Caricare il driver proprietario 580.
3. **Forzare il reclock** da riposo al massimo: o imponendo "massime prestazioni" (`nvidia-settings`), o semplicemente lanciando un
   piccolo carico GPU così il driver sale da solo a P0.
4. Fermare la traccia, salvarla sulla chiavetta.
5. In macOS: analizzare la traccia e isolare la finestra del reclock.

## Cosa impariamo (i 3 dati che decidono se B1 è possibile)
1. **Come avvia e autentica il PMU**, e soprattutto **se usa la stessa porta ACR/WPR che noi abbiamo già funzionante** (Test 24–27). Se
   sì, B1 ha una base; se usa una via diversa/chiusa, B1 è molto più dura.
2. **La sequenza esatta idle → P0**: quali comandi scrive alla coda del PMU e quali registri PLL tocca.
3. **Se 0x137000 (GPCPLL) diventa leggibile/scrivibile** una volta che il PMU è avviato: conferma che il blocco dei Test 51/52 si apre
   solo con il PMU su.

## Difficoltà da mettere in conto (oneste)
- **Serve il driver proprietario attivo su Linux.** La LINUXLIVE attuale ha solo nouveau. Opzioni di setup:
  | Opzione | Come | Pro / contro |
  |---|---|---|
  | A. Live + internet, driver nella RAM | avviare la live con rete, installare il driver nella overlay in RAM (32 GB bastano), tracciare in quella sessione | nessun supporto nuovo; ma richiede internet e qualche comando; si perde allo spegnimento |
  | B. Chiavetta con persistenza | aggiungere una partizione di persistenza alla live | sopravvive ai riavvii; più preparazione |
  | C. Installazione Linux piccola dedicata | installare Linux + driver su una USB a parte | la più stabile (nvidia-smi/settings affidabili); più lavoro iniziale |
- **La traccia è enorme** (il driver fa migliaia di accessi al caricamento): va ristretta alla finestra del reclock.
- **Interpretazione**: il reclock passa per la **coda comandi del PMU** (RPC), interpretata dall'ucode PMU offuscato. Quindi anche con la
  traccia, B1 dovrà comunque **ricaricare lo stesso ucode PMU** (estratto dal blob del driver) e ripetere i comandi. La traccia ci dice
  se la nostra porta ACR basta a caricarlo: è proprio il dato che manca.

## Come la traccia alimenta B1
Con la traccia in mano, B1 diventa: (a) caricare via ACR lo stesso ucode PMU del driver; (b) inviargli la sequenza di comandi osservata
per salire a P0; (c) verificare che i PLL cambino. Senza la traccia, B1 sarebbe alla cieca. La ricognizione non garantisce che B1
riesca, ma dice **se** può riuscire e **da dove** partire.

## Prossima decisione
Scegliere il setup Linux (A, B o C) per avere il driver proprietario attivo. Poi preparo lo script di traccia (come `TEST_25/traccia_02.sh`,
adattato al driver 580 e al trigger di reclock).
