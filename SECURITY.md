# Policy di sicurezza

## Versioni supportate

| Versione | Stato |
|----------|-------|
| PascalPost 0.31.0 | Supportata (ultima) |
| Versioni precedenti | Non supportate |

## Segnalazione di vulnerabilità

Se scopri una vulnerabilità o un problema di sicurezza in questo progetto:

1. **Non aprire una issue pubblica** per problemi di sicurezza
2. Contatta il maintainer direttamente
3. Fornisci dettagli sufficienti per riprodurre il problema
4. Attendi una risposta prima di divulgare pubblicamente

## Avvertenze di sicurezza

- L'installazione di kext di terze parti può causare **kernel panic** e instabilità del sistema
- Eseguire test solo su macchine di test, non su sistemi di produzione
- Fare sempre un backup completo prima di installare nuovi kext
- Il reset GPU (`pascalctl reset`) è disponibile per recuperare da errori, ma non è garantito in tutti i casi

## Firmware NVIDIA

Il firmware NVIDIA non è incluso in questo repository. Gli utenti devono ottenerlo da fonti ufficiali (`linux-firmware` o driver NVIDIA). L'uso del firmware è soggetto ai termini di licenza di NVIDIA.