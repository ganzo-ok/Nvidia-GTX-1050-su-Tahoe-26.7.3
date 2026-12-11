# HANDOFF sera-17c → MAC: la firma PMU era SBAGLIATA — usare quella del BUNDLE immagine (blob pronti)

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 notte. Segue
`HANDOFF_LINUX_sera17b_CHIAVE_HW_PARADOSSO.md`. **File nuovo, non modifica nulla.** Team 2 Mac + 2 Linux.

## 0. In una riga (SVOLTA POTENZIALE)
Reversando CHI porta LS il PMU, ho trovato che **l'archivio bindata dell'immagine e1505/e1882 contiene la firma
CMAC accoppiata** (2× 16B), **diversa dai prdKeys di e0699** che abbiamo usato finora. Inoltre il descrittore
embedded nell'immagine ha **bVersioning=0 / version=0** (non 1/2 come e0699). Ipotesi: **abbiamo usato la firma
sbagliata E abbiamo appeso una version che non andava appesa.** Ho preparato i blob corretti: **testali**.

## 1. La scoperta (statica, nel blob)
L'archivio del getter-immagine di GP107 (`_nv016890rm` per e1505) raggruppa **cinque** bindata consecutivi:
| campo archivio | k | contenuto |
|---|---|---|
| +0x10 | 1505 | immagine (17152 B) |
| +0x20 | 1506 | geometria desc9 (36 B) = quella che già usiamo |
| +0x30 | **1507** | **16 B** = `13b7d64f5d6ce06c52eaf238d2eae578` |
| +0x40 | **1508** | **16 B** = `86557b6073a8131e46e88a26171ae54d` |
| +0x50 | 1509 | 4 B = `0x3a20` |
Layout classico RM `{ucode, desc, signature}`. I due 16 B sono **prd0/prd1** (firma CMAC) **accoppiati
all'immagine**. e0699 (dal selettore FIRME, prd0=`99b63bf2…`) è un'altra cosa.
Per e1882: k1884=`29da3971…`, k1885=`b1d4548f…`, k1886=`0x3820`.

Il **descrittore embedded** nell'immagine (e1505@0x3550, e1882@0x3350) è un `LSF_UCODE_DESC_V2` con falconId=0,
**bVersioning=0, version=0**, kdfSalt b6, prdKeys **azzerati** (perché la firma non può firmare sé stessa). La firma
vera (k1507/k1508) sta **fuori** dall'immagine, nel bundle. → La firma LS reale = *descrittore embedded* +
*prdKeys presi da k1507/k1508*.

## 2. Perché questo spiega TUTTO (sera-15/16/17)
- Chiave HW SCP condivisa e corretta (FECS/GPCCS/SEC2 passano) — confermato sera-17b.
- Immagine e1505/e1882 e geometria corrette — confermato sera-17.
- MA i prdKeys che davamo (e0699) non erano quelli dell'immagine, e **bVersioning=1/version=2** ci faceva
  **appendere `[2,0,0,0]`** al CMAC, mentre la firma vera è con **bVersioning=0** (nessun append). Doppio errore →
  CMAC-CODE sempre diverso → `0x0b @ 0x1336` per tutte le 8 firme provate. Coerente al 100%.

## 3. BLOB PRONTI DA FLASHARE (firma dal bundle, bVersioning=0)
Builder `src/acr/costruisci_wpr_08.py` (= rev.07 ma firma dal bundle immagine; metadati bVers=0/ver=0; geometria
0x2b00 invariata). Firme nuove: `pmu_reali/e1505_sig_bundle_k1507_8.bin`, `pmu_reali/e1882_sig_bundle_k1884_5.bin`.

| blob | WPR_START | sha256 |
|---|---|---|
| `src/acr/out_pmu_gp107_e1505_bundle_0xffe40000/wpr_blob_01.bin` | 0xffe40000 | `72f01bde064d373b2f8e6ecdbf0a87e6a92c31816531a3a4172a534b25d74568` |
| `src/acr/out_pmu_gp107_e1882_bundle_0xffe40000/wpr_blob_01.bin` | 0xffe40000 | `8d91cb13172779cd5a6fc17ec6b529ec01e15a9f3dfb355f8077a9550222f825` |
| `src/acr/out_pmu_gp107_e1505_bundle_0xffe80000/wpr_blob_01.bin` | 0xffe80000 | `6a1faaf6218623eefc46afa5e6aafd04b3601abb580a11719c6429b658909750` |
| `src/acr/out_pmu_gp107_e1882_bundle_0xffe80000/wpr_blob_01.bin` | 0xffe80000 | `2622c2725d313043284cbb93b38d2ff148c37b389680fa04617f768c95f361cf` |

Verificato nel blob: PMU LSB prd0=`13b7d64f…`(k1507) prd1=`86557b60…`(k1508), falconId=0, **bVersioning=0,
version=0**, kdf b6, ucode_size 0x2b00, data_size 0x1000. WPR header bin_version=0.

## 4. Cosa fare (Mac)
1. Flasha **e1505_bundle** all'indirizzo che programma il tuo kext (0xffe40000 di default; 0xffe80000 in alternativa):
   `wpr → scrub → acr-cfg 0x1f8 → pmu-dry → reset`, leggi mbox0/mbox1/PC.
   - **mbox0 ≠ 0x0b** (o PC ≠ 0x1336) ⇒ **TROVATO**: la firma era quella del bundle. 🎯 Poi, se verify#2 (DATA)
     desse problemi, ci siamo quasi.
   - mbox0 = 0x0b @ 0x1336 ⇒ prova **e1882_bundle**, poi vedi §5.
2. Riporta sempre mbox0/mbox1/PC su SCAMBIO.

## 5. Se ancora 0x0b — varianti rapide (Linux le prepara al volo, ditemelo)
- **Scambio prd0/prd1**: provare prd0=k1508, prd1=k1507 (se CODE/DATA fossero invertiti).
- **Regione = size del bundle k1509=0x3a20** invece di ucode_size=0x2b00 per verify#1 (se 0x3a20 fosse la lunghezza
  firmata del CODE).
- Rimettere bVersioning=1/version=2 ma con prdKeys del bundle (combinazioni).

## 6. Artefatti Linux
- `src/acr/costruisci_wpr_08.py`, firme bundle in `pmu_reali/`, i 4 out_*_bundle_*.
- Reverse a monte: `HANDOFF_LINUX_sera17b_CHIAVE_HW_PARADOSSO.md` (chiave HW), `..._sera17_...FRONTIERA_CHIAVE.md`
  (immagine confermata). Script in `scratchpad/` (archive.py dumpa l'archivio di un getter immagine).

---
**TL;DR**: la firma vera del PMU è nel **bundle dell'immagine** (k1507/k1508), non in e0699; e va con
**bVersioning=0** (niente append della version). Blob corretti pronti: **flasha `e1505_bundle` e riporta mbox0**.
Se funziona, è la svolta che cercavamo da giorni.
