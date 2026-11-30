# Analisi 27 – Contesto GR golden (PascalPost 0.20.0, `test golden`)

25/11/2026 · Solo lettura: traccia `TEST_25`, sorgenti nouveau v7.0 in `AUDIT_SRC_02` (`gf100.c`, `ctxgf100.c`, `ctxgp107.c` identici a quelli Ubuntu di `AUDIT_SRC_01`). Nessun comando GPU. Niente runlist, PBDMA, metodi utente.

## 1. Idea
Nouveau costruisce il golden chiedendolo a FECS: il codice non usa la runlist. Nella traccia però il canale (chid 2) era già attivato e inserito nella runlist 0 (eventi 524470–524484): che si possa fare senza non è ancora provato. Tutti gli indirizzi nei registri sono **virtuali**: usando gli **stessi indirizzi virtuali** della traccia si possono ripetere le stesse scritture senza sostituzioni, e confrontare il risultato con quello di nouveau.

## 2. Memoria (VA dalla traccia; dimensioni verificate)

| Buffer | VA | Dimensione | PTE |
|---|---|---|---|
| Bundle | `0x16000` | `0x3000` | VRAM, privilegiata (`0x21`) |
| Pagepool | `0x230000` | `0x20000` | VRAM, privilegiata |
| Attrib | `0x250000` | **`0x126F00`** | VRAM, privilegiata |
| Contesto | `0x377000` (immagine a `+0x80000` = `0x3F7000`) | `0xE2400` | VRAM, normale (`0x01`) |

Attrib: formula `gp102` con 5 TPC, 2 GPC, 1 PPC: `(0xC00*5 + 2*0xE94*3)*0x20 = 0x126F00`, uguale a quanto scritto in `0x419B04` (`0x24DE` blocchi da 128 byte).
VRAM fisica: zona libera da scegliere sotto i 256 MB di BAR1 (proposta `0x03000000`–`0x03400000`, da controllare contro le costanti del kext). Azzerata prima. Blocco istanza a 4 KiB con PDB come per l'ACR (`0x200` PDB con bit 10-11, `0x208`, `0x20C`), `0x210` = `0x3F7004`, `0x214` = 0. VMM: tre tabelle da 4 KiB (VA 0–6 MiB). TLB invalidata come `chStart`.

## 3. Sequenza (dopo `test fecs` riuscito, nello stesso comando)
1. `0x404170 = 0x12`, attesa bit 4 = 0; reset FECS (`0x409614` = `0x70`, 10 us, `|0x700`, 10 us, lettura); `0x404170 = 0x10`, attesa bit 4 = 0; `0x40802C = 1`.
2. FECS metodo 3 (bind): `0x409800 &= ~0x30`; `0x409500 = 0x80000000 | istanza>>12`; `0x409504 = 3`; attesa bit 4 (bit 5 = errore).
3. Nel buffer contesto (offset 0): `0x1C = 1`, `0x20`, `0x28`, `0x2C` = 0.
4. Le scritture della traccia tra 645049 e 649602 (sw_ctx, buffer globali, floorsweep, icmd, metodi). Attese dove le fa nouveau:
   - `0x400700`/`0x40060C`/`0x002640` = GR libero (controllo a 3 letture) nei 7 punti della traccia;
   - dopo ogni `0x400200`: `0x400700` bit 2 = 0 (massimo 2 s).
   I registri letti e riscritti da nouveau si riscrivono con il valore della traccia.
5. FECS metodo 9 (WFI + salva): `0x409800 &= ~3`; `0x409500`; `0x409504 = 9`; attesa bit 0 (bit 1 = errore); poi `0x409B00 &= ~0x80000000`.
6. Lettura dei `0x62400` byte a `contesto + 0x80000`, confronto col riferimento, SHA-256. Immagine tenuta in memoria per il canale GR.
7. Azzerare `0x210`/`0x214` dell'istanza.

## 4. Verifiche già fatte sui dati (offline)
| Controllo | Esito |
|---|---|
| `sw_bundle_init.bin`: 960 voci | stesso ordine di indirizzi della traccia |
| `sw_ctx.bin`: 500 voci da 12 byte (indirizzo, indice, valore) | identico alle prime 500 scritture, nello stesso ordine |
| `sw_method_init.bin`: 1536 voci | identico, nello stesso ordine (1774 scritture con i cambi di valore) |
| Immagine golden di nouveau | ricostruita: `TEST_25/log/golden_nouveau_01.bin`, `0x62400` byte, sha256 `dcd57e22…` , 5363 parole non zero |

Il golden conterrà valori dipendenti da stato (timer o contatori): **non è garantito** che sia identico byte per byte. Criteri: FECS metodi 3 e 9 senza errore; prime parole `0, 0x31D00, 2, …, 0x50400 (0x24), 0x1D00 (0x30), 2 (0x34)`; numero di parole diverse dal riferimento pubblicato, con le prime 16.

## 5. Uscita e rischi
Ogni fase pubblica `PS-golden-*` e si ferma al primo errore; poi solo `reset`. Nessuna scrittura permanente. Rischio: GR bloccato o fault MMU; si legge `0x400100`/`0x400108`, `0x100C80` e i registri di fault. La HD 630 non dipende dalla GTX. Nessun calcolo, rendering, Metal.

## 6. Non verificato
- FECS potrebbe richiedere RAMFC nel blocco istanza (nouveau ce l'ha). Se il metodo 3 fallisce, riprovare con le costanti della traccia (`0xFACE` ecc.).
- Se la zona VRAM proposta è libera in ogni caso.
- Le fault MMU possono non essere visibili senza interrupt: si controllano i registri a mano.

## 7. Passi
Script che genera `gr_golden_01.h` dalla traccia con controllo contro i `sw_*`, kext 0.20.0 (`test golden`, id 11), pascalctl 0.8, Test 28. Solo dopo: canale GR su runlist 0.
