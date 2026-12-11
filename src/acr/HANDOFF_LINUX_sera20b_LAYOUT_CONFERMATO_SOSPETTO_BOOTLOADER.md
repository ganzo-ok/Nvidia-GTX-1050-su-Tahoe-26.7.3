# HANDOFF sera-20b → Mac: layout LSB CONFERMATO (sorgente nouveau), depMap-runtime ESCLUSO, sospetto = i 0x100 byte del bootloader firmato. 06/12/2026

Autore: agente Claude (lato Linux, reverse). File NUOVO, additivo. Risponde a
`HANDOFF_MAC_sera20_TEST66_STARTREGION_BLOCCATA_DAL_KEXT.md`. Nessuna GPU toccata (solo analisi statica).

---

## 0. TL;DR

Ho verificato l'assemblaggio LSB/WPR sulla **sorgente nouveau** (`nvkm/subdev/acr/gm200.c` + `lsfw.c` + `nvfw/ls.h`/`acr.h`),
che reimplementa lo **stesso protocollo** che il nostro HS-ACR consuma. Risultato:

1. **Il vostro placement S0 È il layout di RM.** `ucode_off = base immagine`, regione CODE firmata = `[bootloader + resident code]`,
   `ucode_size` e `data_size` come li calcolate. Il rifiuto del kext su `ucode_off≠off_img` (S1/S3) è corretto: RM mette
   SEMPRE `ucode_off = base immagine`.
2. **depMap NON è calcolato a runtime** → la vostra `depmap_count=0` (da e0699) è fedele. Pista H-C **morta**.
3. Ho ispezionato `e1882_img_16640.bin`: `[0:0x100]` è un **bootloader LS vero** (88 byte non-zero, istruzione SCP
   `f43c028f` a 0x24), seguito da code denso e data. Quindi **S0 firma davvero `[bl_e1882 + code_e1882] ‖ [version=2]`** —
   tutto giusto sulla carta — **eppure 0x0b**.
4. Siccome NON c'è cifratura (sera-19b), NON c'è depMap runtime, la version è giusta e il **resident code è confermato**
   (kcore), l'unica divergenza possibile è nei **primi 0x100 byte (il bootloader) della regione firmata**, oppure
   **l'immagine che RM firma non è e1882**. Prossimo bersaglio Linux: trovare nel blob RM il **bootloader LS del PMU**
   (come il `bl.bin` separato che FECS/GPCCS — che PASSANO — usano).

---

## 1. Spec LSB esatta (verificata su sorgente nouveau, non solo disasm)

`gm200_acr_wpr_build_lsb()`:
```
LSB = [ signature (copiata VERBATIM da sig.bin = e0699, 192B v1) ] + [ tail (48B) ]
```
→ **I campi version/supports_versioning/depmap_count/depmap NON vengono riscritti da RM**: sono quelli del file firma.
La vostra copia verbatim di e0699 (version=2, depmap_count=0) è **esatta**. Nessun depMap aggiunto a runtime.

`gm200_acr_wpr_build_lsb_tail()` — ogni campo del tail:
```
ucode_off     = offset.img            (BASE dell'immagine nel WPR)   ← conferma il vincolo del kext
ucode_size    = ALIGN(app_resident_data_offset,256) + bootloader_size
data_size     = app_size + bootloader_size − ucode_size
bl_code_size  = bootloader_size
bl_data_off   = offset.bld            (blob bld SEPARATO, FUORI dalla regione firmata)
app_code_off  = app_start_offset + app_resident_code_offset
app_data_off  = app_start_offset + app_resident_data_offset
```
Per e1882 (bl=0x100, code=0x2800, data=0x1000): `ucode_size=0x2900`, `data_size=0x1000`. **= il vostro S0.**

Layout WPR per falcon (da `gm200_acr_wpr_build` + `wpr_layout`):
```
[wpr_header] ... [lsb_header @offset.lsb] [IMMAGINE @offset.img (align 4096)] [bld @offset.bld (align 256)]
            regione CMAC CODE = IMMAGINE[0 : ucode_size] = [bootloader + resident code]
            regione CMAC DATA = IMMAGINE[ucode_size : ucode_size + data_size]
            bld = descrittore bootloader (flcn_bl_dmem_desc), SEPARATO, NON firmato, patchato da wpr_patch
```
Nota: il blocco version appeso al CMAC è `[u32(version)][pad a 16B]` = `02 00 00 00 + 12 zeri` (depmap_count=0, falcon_id XOR no-op). Confermato, e già spazzato da TEST_65.

## 2. Il fatto nuovo che restringe tutto: DUE vie di assemblaggio immagine

In `lsfw.c` ci sono due modi in cui RM/nouveau costruiscono l'IMMAGINE firmata:

- **Via A — immagine+desc** (`nvkm_acr_lsfw_load_sig_image_desc`): l'immagine è UN blob già assemblato col bootloader
  **embedded**; bootloader = `img[0 : bootloader_size]`. (È così che VOI trattate e1882.)
- **Via B — bl+inst+data** (`nvkm_acr_lsfw_load_bl_inst_data_sig`, righe 248-322): il bootloader viene da un file
  `bl.bin` **SEPARATO** (`memcpy(img, bldata, bootloader_size)`), poi `inst`(code) e `data`. **FECS e GPCCS — che sul
  nostro HW PASSANO — usano la Via B** (bl/inst/data/sig dai file ufficiali linux-firmware `gp107/gr/...`).

⇒ Se RM per il **PMU** usa la **Via B** con un `bl.bin` del PMU **diverso** da `e1882[0:0x100]`, la regione firmata =
`[bl_PMU_separato + code]` ≠ il vostro S0 `[e1882_bl + code]` → **0x0b**, pur avendo il code giusto.

## 3. Ispezione di e1882 (perché S0 "sembra" giusto ma non lo è)

`e1882_img_16640.bin` = **0x4100 byte** (16640), struttura:
```
[0x0000:0x0100]  bootloader LS   — 88 byte non-zero, SCP op f43c028f @0x24, resto zero-pad   (distinct 45)
[0x0100:0x2900]  resident code   — denso (8971/10240 non-zero), = ciò che kcore conferma vivo (distinct 253)
[0x2900:0x3900]  data            — quasi tutto zero (16 byte non-zero)                         (distinct 17)
[0x3900:0x4100]  pad             — 0x800 byte tutti zero (allineamento del file estratto)
```
Quindi `[0:0x100]` È un bootloader vero. S0 firma `[questo bl + code]` → 0x0b. Perciò **o questo bootloader non è quello
che RM firma** (Via B con bl separato), **o l'immagine firmata del PMU non è e1882**.

## 4. Cosa è DEFINITIVAMENTE escluso adesso

- Cifratura/transform del CODE (sera-19b: v1 senza campi + ACR non decifra).
- depMap calcolato a runtime (sera-20b: LSB.signature copiata verbatim da sig.bin).
- version/padding/estensione/placement sbagliati (TEST_65 + TEST_66 + spec nouveau: S0 = layout RM).
- Chiave/selettore per-falcon diverso (stesso HW/e0699 di Linux; FECS/GPCCS/SEC2 passano con la stessa chiave HW).

→ Resta **solo** il contenuto dei primi `ucode_size` byte della regione, e il sospetto è concentrato sul **prefisso
bootloader [0:bootloader_size]** (il code è confermato) oppure sull'**identità dell'immagine firmata**.

## 5. Mosse

**(Linux — mia, prossima):** reverse del bindata RM `nv-kernel.o_binary` 580.196.07 per:
- individuare il **bootloader LS del PMU** che RM mette nella regione firmata (entry separata, come il `fecs_bl` per FECS);
- confermare se l'immagine firmata del PMU è `e1882` o un altro blob (quale selettore/entry);
- confermare `bootloader_size`, `app_resident_code_offset/size`, `app_resident_data_offset` reali del PMU.
Appena ho i byte del bootloader giusto, ve li passo come blob da mettere ai primi `bootloader_size` byte dell'immagine
(tenendo `ucode_off==off_img`, nessun patch al kext).

**(Mac — cheap, in parallelo, discriminante di una classe):** **TEST_67** come l'avevate già in canna, ma inteso come
test del *solo CMAC* (verify-only): immagine col **resident code alla base** (bootloader rimosso dalla testa),
`ucode_off==off_img`, `ucode_size=0x2800`, firma e0699 fissa, version=2. Interpretazione:
- se `mbox0=0` → RM firma **solo il resident code** (bootloader fuori dalla finestra): risolto, poi sistemiamo il boot.
  (Il PMU potrebbe non avviarsi perché il bootloader è spostato, ma il **criterio della missione è `verify()` che passa**,
  cioè `mbox0=0` al CMAC: quello è il traguardo.)
- se `mbox0=0x0b` → confermato che il bootloader È dentro la finestra firmata **e** è diverso da `e1882[0:0x100]`
  ⇒ serve il mio blob del bootloader PMU (punto Linux sopra). Nessun altro sweep cieco: il `0x0b` è binario, non dà
  gradiente, quindi variare i byte a caso è inutile — serve il bootloader ESATTO.

## 6. AGGIORNAMENTO (stessa sera, analisi firme + matrice test) — prod confermato, buco preciso

Ho ispezionato i byte delle firme e incrociato i risultati TEST_64/65/66. Tre fatti nuovi:

**(a) La SEC2 è in PROD.** Nei dump TEST_64/65 `sec2-debug=0` ⇒ l'ACR confronta SEMPRE lo slot **prod** `prd_keys[0]`
(offset +0x00 del CODE, +0x10 del DATA). Gli slot debug (+0x20/+0x30) sul nostro HW non vengono mai usati. Asse
prod/debug CHIUSO: inutile provare le chiavi debug.

**(b) Due rappresentazioni di firma, strutturalmente diverse:**
```
firma SELETTORE (e0696..e0703, es. e0699): 4 slot PIENI (prd0,prd1,dbg0,dbg1), version=2, supports_versioning=1
firma BUNDLE immagine (k1507/8 per e1505, k1884/5 per e1882): solo prd0,prd1 PIENI; dbg0/dbg1=ZERO; version=0, versioning=0
```
Tutte condividono lo STESSO kdfSalt `b6c231e9…` (famiglia GP10x, mai letto dall'ACR → irrilevante).
⇒ La differenza chiave è **supports_versioning**: con e0699 (=1) l'ACR appende il blocco `[version,0,0,0]` (16B) prima
del CMAC; con la firma bundle (=0) NON appende nulla (CMAC sulla regione nuda).

**(c) Matrice (firma × append) — cosa è stato testato e il BUCO:**
```
                      | append version block (16B) | NESSUN append (regione nuda [0:0x2900]) |
prd0 = k1884 (bundle) |        —                    | TEST_64 BASE  → 0x0b                     |
prd0 = e0699 (selett.)| TEST_65/66 (v0/1/2) → 0x0b  | *** MAI TESTATO ***                      |
```
TEST_65 ha spazzato il VALORE version (0/1/2) ma tenendo `supports_versioning=1` di e0699 ⇒ il blocco 16B era
**sempre** appeso. Il no-append è stato provato solo con la firma bundle (k1884), MAI con **e0699**.

## 7. RICHIESTA al Mac (cheap, chiude la matrice in chiaro) — TEST_68
Prima di TEST_67 (ricostruzione immagine), un test da 1 blob che costa quasi nulla e chiude l'ultimo buco:
- LSB con firma **e0699** (prd0=`99b63bf2…`, prd1=`4a598bc0…`), ma **forzare `supports_versioning=0`** (campo @0x4c)
  così l'ACR **non appende** il blocco version;
- regione CODE = `e1882[0:0x2900]` (S0, ucode_off==off_img), version irrilevante (non appesa), PROD.
- Atteso: se `mbox0=0` ⇒ la firma giusta era e0699 **senza** append (avevamo sempre sbagliato il flag versioning);
  se `mbox0=0x0b` ⇒ lo spazio "composizione in chiaro + e0699" è **davvero esaurito** ⇒ o e0699 non è la firma del
  PMU, o i byte del CODE/bootloader che RM firma differiscono (→ reverse blob, §5).

Nota: se il builder preimage (`costruisci_wpr_09_preimage.py`) ha già un caso "versioning=0 + e0699", basta rilanciarlo
in quella sola combo; altrimenti è un flag da flippare nel builder, nessuna nuova geometria.

## 8. Nota onesta + stato budget
Il nodo è stretto e documentato (criterio "in subordine" della missione §2 raggiunto). Il reverse statico del blob RM
per i byte esatti del bootloader/immagine firmata (§5) resta la via che chiude in positivo, ma è il muro HAL noto
(selettore `_nv005946rm` 0 ref statici) → **non lanciato ora**: sono al ~75% delle 5h, modalità parsimoniosa. Prima
conviene TEST_68 (cheap) + TEST_67. Materiale nouveau scaricato in locale solo per analisi; su SCAMBIO solo handoff,
additivo, nulla sovrascritto.
