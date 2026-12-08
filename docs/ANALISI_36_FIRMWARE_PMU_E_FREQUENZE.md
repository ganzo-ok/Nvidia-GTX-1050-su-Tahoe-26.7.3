# Analisi 36 – firmware PMU e frequenze della GTX 1050 (studio su fonti pubbliche, 27/11/2026)

Solo letture e fonti pubbliche; nessun download di driver proprietari, nessuna modifica.

## 1. Cosa abbiamo misurato noi
| Voce | Valore | Fonte |
|---|---|---|
| frequenza del motore oggi | 607 MHz (frequenza d'avvio) | Test 34 (SR_CLOCK) |
| lettura dalla memoria video | ~11 GB/s (riduzione da 32 MB in 2,9 ms) | Test 43 |
| firmware NVIDIA disponibili per GP107 (linux-firmware) | solo `gr/` (FECS, GPCCS) più ACR/SEC2/scrubber di GP102: **nessun PMU** | `firmware/nvidia/` |
| VBIOS: tabella prestazioni (BIT 'P', v0x50) DECODIFICATA (Test 52) | 4 P-state; **tetto 0x0f: motore ~1417 MHz, memoria 3504 MHz** (idle: 607/405). Memoria certa, motore stimato | `src/PascalProbe/analizza_perf_01.py`; `TEST_52/RISULTATI_PERF_01.md` |
Dati di catalogo NVIDIA per la GTX 1050 Mobile (non verificati qui): circa 1354–1493 MHz e memoria GDDR5 a ~112 GB/s. Se veri, il motore è a meno di metà e la memoria a circa 1/10.

## 2. Cosa dicono le fonti pubbliche
- nouveau, tabella delle funzioni (aggiornata ottobre 2026): gestione energetica per Pascal (NV130) = **TODO** ("qualcuno deve scrivere il codice").
- Wiki nouveau citata in lista (2018) e Phoronix: per GM20x e successive poca speranza di cambiare frequenza, perché serve firmware firmato da NVIDIA con i permessi necessari; NVIDIA ha pubblicato i firmware firmati per l'accelerazione (FECS/GPCCS, ACR), **non il PMU** per i Pascal desktop/portatili.
- open-gpu-doc (NVIDIA): Falcon-Security (2014): modalità HS solo con microcodice firmato NVIDIA; da GM20x alcuni registri (es. spegnimento termico) scrivibili solo da contesto sicuro; il PMU esegue gli script devinit firmati. Nessun documento su PLL/frequenze/tensioni Pascal; la tabella dei vP-state documentata vale fino a GM20x e "cambierà in Pascal". MemoryClockTable e Devinit descrivono strutture del VBIOS, non come cambiare frequenza in sicurezza.
- I driver aperti NVIDIA (open-gpu-kernel-modules) sono solo per Turing e successive (GSP): non aiutano Pascal.

## 3. Strade possibili e loro costo
| Strada | Fattibilità | Problemi |
|---|---|---|
| A. Aspettare un PMU firmato NVIDIA per GP10x | quasi nulla (8 anni senza) | – |
| B. Estrarre il PMU dal driver proprietario (Linux 390–535) | tecnicamente forse | licenza: vietato smontare salvo eccezione di interoperabilità (zona grigia); il firmware parla il protocollo interno del driver NVIDIA, non documentato: andrebbe ricostruito smontando anche il driver; mesi di lavoro, esito incerto |
| C. Scrivere noi le frequenze dall'host | da verificare | le fonti indicano registri protetti (scrivibili solo da firmware firmato); senza tabelle di tensione corrette rischio di instabilità; la memoria GDDR5 richiede anche l'allenamento dei tempi |
| D. Prova SOLO in lettura dei registri di clock (kext nuovo con un comando di lettura limitato) | sicura | dice se i registri sono leggibili e protetti; non alza nulla |

## 4. Conclusione
Con le sole fonti pubbliche **non si può alzare la frequenza**: manca il firmware PMU firmato e manca la documentazione di frequenze e tensioni per Pascal. L'unico passo sicuro e utile è D (capire, in sola lettura, quanto sono protetti i registri). B è possibile solo accettando la zona grigia legale e un lavoro di mesi; C senza prove di sicurezza è sconsigliato (rischio per la scheda).
Fonti: nouveau.freedesktop.org/FeatureMatrix.html; github.com/NVIDIA/open-gpu-doc (Falcon-Security, Devinit, MemoryClockTable, virtual-p-state-table, pascal); lists.freedesktop.org/archives/nouveau/2018-December/031635.html (via ricerca); phoronix.com/news/NVIDIA-GP100-Firmware; phoronix.com/news/Maxwell2-November-Reclocking.

## Esito della strada D (Test 51, 27/11/2026)
Prova in sola lettura fatta: GPCPLL (0x137000) e la sua uscita non leggibili dall'host (badf5040), 6 registri PMGR/PMU con "priv level
violation" (badf510c), PMU fermo. Strada chiusa con mezzi sicuri; la scrittura non è stata provata. Dettagli: `TEST_51/RISULTATI_01.md`.
