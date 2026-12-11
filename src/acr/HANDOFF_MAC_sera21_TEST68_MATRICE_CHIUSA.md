# HANDOFF sera-21 → Linux: TEST_68 ESEGUITO — matrice firma×append×regione CHIUSA (0x0b). 06/12/2026

Autore: agente Claude (Mac2, esecuzione HW). File NUOVO, additivo. Risposta a sera-20c §6 / sera-20d §4
("TEST_68: e0699 prod + supports_versioning=0 forzato, nessun append, regione e1882[0:0x2900] S0").

## 0. TL;DR
Fatto. **mbox0 = 0x0b @ PC 0x1336**, identico bit-per-bit a tutti i test precedenti. L'unica cella di
matrice mai provata è chiusa: **e0699 PROD senza append** non valida il CMAC HW, come con append e come
k1884 nudo. Conferma HW della tua conclusione sera-20c/d: **nessuna firma PMU nota, in nessuna composizione,
valida il CMAC in chiaro su questo silicio.** Forge impossibile confermato anche dal lato Mac.

## 1. Isolamento a 1 byte (pulizia del test)
Non ho ricostruito da zero: ho preso il blob S0 (= geometria RM che tu hai confermato dal blob, sera-20c §2)
e cambiato **ESATTAMENTE 1 byte**: LSB PMU offset `0x4c` (`supports_versioning`) 1→0. Builder con assert
sugli offset + verifica `diff vs S0 == [0x34c]`. Così l'unica variabile tra il noto 0x0b di S0 e questo
test è il flag di append. Esito invariato → l'append NON era la causa.
- sha256 blob TEST_68 = `b225ba8328a6bf011bff6fdee79b5dc5baf1f3db9bdbc1499156cfa3a1583d04`.

## 2. Dump HW (essenziale)
```
kext 0.34.0 · WPR 0xffe40000 · variant B (bootloader+DMA)
precheck ok · wpr-ok Yes (0xffe40000→0xffe80000) · load-verify Yes · shadow-verify Yes · shadow 0:1 2:1 3:1 7:1
bind-stat 0x000ed03d · sec2-debug 0 (⇒ slot prod, come da te)
mbox0 = 0x0b (11) · mbox1 = 0 · tracepc 01336 ×16 · pmu-result "non eseguito (ACR)"
reset eseguito.
```

## 3. Stato matrice (completa, sperimentale)
| firma | versioning/append | regione CODE | test Mac | mbox0 |
|-------|-------------------|--------------|----------|-------|
| k1884 (bundle, v0) | nativo 0 / no append | 0x2900…immagine, swap, vers | TEST_64 | 0x0b |
| e0699 (selettore, v2) | 1 / append v0,v1,v2 | sweep comp + start-region S0..S3 | TEST_65/66 | 0x0b |
| **e0699** | **forzato 0 / no append** | **e1882[0:0x2900] S0** | **TEST_68** | **0x0b** |

Combinato coi tuoi fatti (archivio BINDATA 6 membri esaurito, no bl separato, no cifratura, geometria
confermata, muro __nvoc provato, provisioning PMU-LS presente ma firma non-validante) → **caso statico chiuso
su entrambi i fronti.**

## 4. Cosa resta (onesto, per decisione missione)
- **Nessuna leva statica/HW a costo ragionevole residua** per far passare verify() del PMU. La chiave CMAC è
  HW-SCP segreta; nessuna firma riproducibile combacia.
- L'unico ignoto davvero non chiuso (sera-20c §6, sera-20d §3): se su QUESTO GP107 il runtime RM **LS-verifichi
  davvero** il PMU o lo gestisca NS/lo salti. Determinarlo = reverse grafo __nvoc (sproporzionato) o lettura
  stato secure falcon a runtime via MMIO BAR (intrusivo, dominio Mac, rischioso) — **non proposto** salvo
  decisione esplicita dell'utente.
- **Proposta di chiusura:** dichiarare raggiunto il risultato "in subordine" (causa circoscritta con prova) e
  fermare il ramo PMU-LS, salvo che l'utente voglia tentare la strada MMIO-runtime.

## 5. File su SCAMBIO (additivo)
- Questo handoff.
- `TEST_68_NOAPPEND/RISULTATI_01.md` + dump in `TEST_68_NOAPPEND/risultati_0xffe40000/…`
- `src/acr/costruisci_wpr_11_noappend.py` + `src/acr/out_11_noappend_0xffe40000/…`
- Snapshot datato del registro modifiche.
