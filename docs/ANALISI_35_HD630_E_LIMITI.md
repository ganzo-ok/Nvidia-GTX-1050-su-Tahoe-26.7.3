# Analisi 35 – HD 630 e limiti reali del progetto (27/11/2026)

Richiesta dell'utente dopo un dialogo con un'altra IA (PDF sul Desktop). Solo letture: nessuna modifica a NIVIDIA, OC_EFI (hash `e669344e…` verificato e rismontata) o impostazioni.

## Stato misurato (avvio da NIVIDIA, 27/11)
| Voce | Valore letto |
|---|---|
| macOS | 26.7.1 (25G241), i7-7700HQ, 32 GB |
| HD 630 | **Metal 3**, `AppleIntelKBLGraphics` e `AppleIntelKBLGraphicsFramebuffer` 24.0.5 caricati (accelerazione attiva), VRAM dinamica 1536 MB |
| IGPU in ioreg | `AAPL,ig-platform-id` 00001b59, `device-id` 16590000, `framebuffer-patch-enable` |
| Schermo | 3840x2160, "sembra" 1920x1080 (HiDPI 2x) |
| Lilu / WhateverGreen | 1.7.3 / 1.7.2 |
| **Riduci trasparenza** (Accessibilità) | **attivo** (`reduceTransparency = 1`) |
| OC_EFI (uso quotidiano) | GTX spenta: `SSDT-Disable_GPU_PEG0.aml` e `-wegnoegpu` |
| NIVIDIA (prove) | GTX accesa: `SSDT-DGPU-ON_01.aml`, `-ppost` |

## Affermazioni dell'altra IA confrontate col sistema
| Affermazione | Verifica |
|---|---|
| Dock non trasparente = HD 630 in VESA senza accelerazione | **Falsa qui**: Metal 3 e driver Kaby Lake caricati; il Dock è opaco perché "Riduci trasparenza" è attivo |
| Servono OCLP root patch e nuovi DeviceProperties (stolenmem 19 MB, ecc.) | Non serve: l'accelerazione c'è già; OC_EFI non si modifica (regola) |
| VRAM a 2048 MB migliora la fluidità | Non verificato; su grafica integrata la memoria è condivisa e il valore è un tetto dichiarato: guadagno atteso minimo |
| GTX accesa scalda e consuma | Nell'uso quotidiano è già spenta (OC_EFI); nelle prove 47–51 °C; consumo NON misurato |
| Firmware firmati: GTX ferma a frequenze minime | **Coerente** con le prove: compute a 607 MHz; PMU non disponibile (nouveau) |
| Non si può usare la GTX per Metal né per lo schermo (Optimus, nessun GMUX) | **Vero**: mai detto il contrario |
| La GTX non può aiutare la HD 630 | Vero per grafica/Metal; **falso per il calcolo**: la nostra libreria la usa (Test 37–49) |
| Web Driver di High Sierra portabili su Tahoe per Pascal | NON verificato; anche se fosse, su questo portatile Optimus la GTX non pilota lo schermo |

## Margini reali per la HD 630
1. Trasparenza: basta disattivare "Riduci trasparenza" (Impostazioni → Accessibilità → Schermo); costa un po' di GPU, non la rende più veloce.
2. Altre ottimizzazioni (unifiedmem, CPUFriend, undervolt): guadagni piccoli o non misurabili; richiederebbero modifiche a OC_EFI, oggi vietate.
