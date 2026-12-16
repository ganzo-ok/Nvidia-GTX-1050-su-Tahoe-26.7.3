# Contribuire a PascalPost

Questo è un progetto personale e non commerciale. I contributi sono benvenuti ma devono rispettare le seguenti regole.

---

## 1. Linguaggio

La documentazione principale è in **italiano**. Le issue e le pull request possono essere in italiano o inglese.

---

## 2. Convenzioni di denominazione

- Ogni revisione di un file salva come nuovo file con suffisso progressivo: `PascalPost_01.cpp`, `PascalPost_02.cpp`, ecc.
- Non sovrascrivere mai i sorgenti storici.
- I bundle compilati vanno in cartelle separate: `out_01/`, `out_02/`, ecc.

---

## 3. Regole operative per i test

- Test solo sull'XPS 15 9560 con GTX 1050 Mobile (GP107).
- Usare solo la chiavetta USB di test dedicata (`NIVIDIA`).
- Non modificare la EFI interna del disco (`OC_EFI`).
- Non toccare la chiavetta di sistema ("Chiavetta funzionante Touchscreen").
- Prima di modificare la chiavetta USB: backup, hash e snapshot.
- Config `config.plist` sempre in formato XML, validato con `plutil -lint`.
- Kext nuovo: primo avvio con il solo boot-arg `-ppost`, poi comandi uno alla volta con `sudo pascalctl`.

---

## 4. Cosa NON inviare

- Firmware NVIDIA (proprietario, non ridistribuibile)
- Driver proprietari NVIDIA per Linux
- Binari compilati dei kext
- EFI complete
- Clone di NullMoth (link al repository originale invece)

---

## 5. Come proporre una modifica

1. Aprire una issue per descrivere la modifica proposta
2. Creare un branch dalla versione master
3. Aprire una pull request con descrizione dettagliata
4. Includere hash e risultati dei test, se applicabile

---

## 6. Licenza

Il codice originale è sotto **MIT License**. Il firmware NVIDIA e i driver proprietari restano di proprietà di NVIDIA.