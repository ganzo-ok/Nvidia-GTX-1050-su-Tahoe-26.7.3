# Analisi USB 01 – Mappa delle porte USB dell'XPS 15 9560

22/11/2026 · Solo analisi e metodo: **nessun file EFI modificato**. Dati: IORegistry di questo avvio, `UTBMap.kext` e `config.plist` (identici su OC_EFI, chiavetta funzionante e NIVIDIA, hash `e1121c12…`), SSDT Intel `xh_rvp11` (`ACPI_9560/SSDT0003.bin`), log del kernel.

## 1. Il problema osservato
- All'avvio di oggi la chiavetta NIVIDIA sulla porta USB-A destra non è stata riconosciuta da macOS: `AppleUSB20XHCIPort@14100000: enumeration failed`. Scollegata e ricollegata, la porta ha continuato a segnare `port-status = 0`. Sull'hub USB-C (controller Thunderbolt) invece è comparsa subito.
- Sul controller USB del portatile (`XHC`, Intel `8086:a12f`) macOS crea **15 porte USB 2.0 generiche** (`AppleUSB20XHCIPort@141` … `@14f`) e **nessuna porta USB 3**. Le chiavette USB 3 sulle porte USB-A lavorano quindi solo in USB 2, e la porta 15 è l'ultima che macOS accetta (limite di 15 porte per controller).

## 2. La causa: la mappa non viene applicata
- In OpenCore sono attivi insieme `USBToolBox.kext`, **`UTBDefault.kext`** e `UTBMap.kext`.
- `UTBMap` (la mappa) e `UTBDefault` hanno lo **stesso `IOMatchCategory` ("USBToolBox")** e si contendono lo stesso controller. `UTBDefault` è la configurazione di ripiego, senza porte: si usa solo mentre si crea la mappa e va tolta dopo. Su un controller vince una sola delle due.
- Prova che la mappa non è applicata: sul dispositivo PCI `XHC@14` non ci sono le proprietà `ports`/`port-count` che `UTBMap` dovrebbe aggiungere, le porte non hanno i nomi della mappa (`HS01`, `SS01`…), le porte `SS01`/`SS02` non esistono e compaiono porte (`@14d`, `@14e`, `@14f`) che la mappa non elenca. Senza mappa macOS prende le prime 15 porte del controller, che sono tutte USB 2.0.
- Ipotesi forte, da confermare con il test del punto 5.

## 3. Cosa dichiara il BIOS Dell (`_UPC` / `_PLD` in SSDT0003)
| Porta | Indirizzo | Collegabile | Visibile | Cosa c'è (IORegistry di oggi) |
|---|---|---|---|---|
| **HS01** | 1 | sì | **sì** (gruppo 1) | USB-A: la porta della chiavetta (destra) |
| **HS02** | 2 | sì | **sì** (gruppo 2) | USB-A: ricevitore del mouse 2.4G |
| HS04 | 4 | sì | no | Bluetooth Intel (`8087:0032`) |
| HS07 | 7 | sì | no | niente collegato (probabilmente il lettore di impronte, se presente) |
| HS09 | 9 | sì | no | touchscreen (`04f3:24a0`) |
| HS12 | 12 | sì | no | webcam (`0c45:6713`) |
| **SS01** | 17 (`0x11`) | sì | **sì** (gruppo 1) | parte USB 3 di HS01 |
| **SS02** | 18 (`0x12`) | sì | **sì** (gruppo 2) | parte USB 3 di HS02 |
| HS03, 05, 06, 08, 10, 11, 13, 14, USR1/2, SS03–SS10 | — | **no** | — | non collegate |

La USB-C/Thunderbolt sta su un altro controller (Alpine Ridge, `AppleUSBXHCIPCI`) e non riguarda questa mappa: lì il disco di backup e l'hub funzionano.

La mappa attuale (`UTBMap` 1.1) ha 15 porte: HS01–HS13 più SS01/SS02. Contiene sette porte che il BIOS dichiara non collegate e segna HS01/HS02/SS01/SS02 come USB 3 tipo A (connettore 3), il resto come interne (255). Non è sbagliata in modo grave, ma non è una mappa ragionata.

## 4. La mappa corretta proposta (8 porte)
| Porta | `port` | `UsbConnector` |
|---|---|---|
| HS01 | `01000000` | 3 (USB 3 tipo A) |
| HS02 | `02000000` | 3 |
| SS01 | `11000000` | 3 |
| SS02 | `12000000` | 3 |
| HS04 | `04000000` | 255 (interna: Bluetooth) |
| HS07 | `07000000` | 255 (interna: da verificare) |
| HS09 | `09000000` | 255 (interna: touchscreen) |
| HS12 | `0c000000` | 255 (interna: webcam) |

`port-count` = `12000000` (la porta più alta, 0x12). Ben sotto il limite di 15, quindi `XhciPortLimit` resta disattivato.

## 5. Metodo (solo sulla chiavetta NIVIDIA, un passo alla volta, separato dai test GPU)
Ogni passo: cartella `TEST_USB_N/` con backup e hash, snapshot `EFI_test_NN`, config sempre XML con `plutil -lint`, OC_EFI controllata prima e dopo. Da fare **dopo il Test 10**, per non mescolare le variabili con la GPU.

**Passo 1 – conferma della causa.** Solo `UTBDefault.kext` → `Enabled = false` in `Kernel > Add`. Nessun'altra modifica.
- Atteso: porte con i nomi della mappa, `SS01`/`SS02` presenti, `XHC@14` con `ports`/`port-count`, chiavetta USB 3 sulla porta destra a 5 Gb/s.
- Se succede: la causa è confermata.

**Passo 2 – mappa pulita.** Nuovo `UTBMap` (versione salvata nel progetto, es. `src/USBMap/UTBMap_02.kext`) con le 8 porte della tabella sopra, `UTBDefault` sempre disattivato.

**Passo 3 – verifica completa**, da fare con la mappa del passo 2:
- per **ogni** porta USB-A: una chiavetta USB 2 e una USB 3, controllando porta e velocità in `ioreg -p IOUSB` (480 Mb/s su HSxx, 5 Gb/s su SSxx);
- avvio da entrambe le porte USB-A (la chiavetta NIVIDIA deve funzionare in tutte e due);
- webcam, Bluetooth, touchscreen funzionanti; mouse 2.4G funzionante;
- stop e risveglio con una chiavetta collegata: la chiavetta deve restare montata;
- HS07: capire cosa c'è (impronte o niente) e decidere se tenerla.

**Passo 4 – decisione tua.** Solo con tutto verificato, eventualmente portare la stessa modifica (disattivare UTBDefault + nuova UTBMap) sulla EFI interna e sulla chiavetta funzionante. Lo decidi tu e lo fai tu, dopo il backup Time Machine, come da regole del progetto: io non tocco OC_EFI né la chiavetta funzionante.

## 6. Note
- Se al passo 1 la mappa vecchia si applica ma qualche porta interna sparisce (per esempio Bluetooth), è un'informazione utile: vuol dire che la mappa vecchia è diversa da quella del BIOS su quella porta.
- Il problema della porta destra di oggi potrebbe essere stato causato dalla mancanza della porta USB 3: una chiavetta USB 3 che trova solo il lato USB 2 a volte fallisce il riconoscimento. Con SS01 mappata dovrebbe sparire.
