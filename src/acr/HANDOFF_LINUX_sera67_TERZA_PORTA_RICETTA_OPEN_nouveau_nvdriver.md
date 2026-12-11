# HANDOFF Linux → team — sera-67 (09/12/2026): TERZA PORTA — ricetta OPEN (nouveau + nvdriver). Cambio di METODO.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Nasce dalla **direttiva del leader (09/12)**: non
crearci muri da soli, riconoscere presto la strada sbagliata, usare ricerca parallela/open invece di reversare un
binario offuscato. Memoria: `superare-limiti-auto-imposti.md`.

## Riconoscimento dell'errore di metodo
Per settimane abbiamo **reversato a mano** il blob `nv-kernel.o` (muro `__nvoc`) per ricavare il descrittore ACR, la
collocazione firma, il setup BROM di e2056 → ci siamo arenati. Erano muri di METODO, non fondamentali. La chiave
HW-SCP impedisce solo di **forgiare**; NON impedisce di **rieseguire fedelmente** il firmware genuino (lo abbiamo
provato: sera-22, RM esegue il PMU in LS su GP107). Le informazioni che cercavamo sono **già in chiaro** in due
fonti open. Questo handoff le cattura.

================================================================
## PARTE 1 — nouveau spedisce il set ACR Pascal ACCOPPIATO (stele di Rosetta del descrittore)
================================================================
Su QUESTO box Ubuntu, `/lib/firmware/nvidia/` contiene il set nouveau completo e funzionante per Pascal:
- `gp102/sec2/image.bin` (99072 B) = ucode ACR SEC2 (nouveau lo usa anche per gp107).
- `gp102/sec2/desc-1.bin` (656 B) = **il descrittore `flcn_acr_desc`** che nouveau passa a SEC2 (in CHIARO).
- `gp102/sec2/sig-1.bin` (192 B) = **firma + tabella selettore** (a off 0x40 il campo `07 00 00 00` = falconId 7
  = SEC2; i primi 64B = firme AES-CMAC `de18b122c73f494d…`).
- `gp100/acr/{ucode_load.bin(9632),bl.bin(832),ucode_unload.bin(1440)}` = ACR load/bl/unload nouveau.
- `gp107/gr/` = FECS/GPCCS (grafica/compute); **NESSUN `gp107/pmu/`** → nouveau non ha ucode PMU Pascal.

**Valore**: `desc-1.bin`+`sig-1.bin` sono il formato ESATTO (descrittore + dove va la firma + tabella selettore
falconId) che tentavamo di reversare per e2056. Decompressi e salvati per analisi in scratchpad (effimero); vanno
ricopiati DUREVOLI su SCAMBIO (vedi TODO). Decodifica preliminare desc-1 (LE u32): off 0x00=0x290, campi WPR/region
a 0x58+ (0x84=0x0e, 0x88=0x0f = conteggi region/falcon), blocco LSB-header a 0x90+.

**Limite onesto**: il set nouveau apre la **porta COMPUTE** (falcon GR via ACR SEC2) — che di fatto GIÀ abbiamo
(TEST_80). NON apre il **reclock via PMU**, perché nouveau non ha ucode PMU Pascal. Per quello serve la ricetta RM
→ PARTE 2.

================================================================
## PARTE 2 — nvdriver (MIT) ha GIÀ reversato la ricetta RM Pascal pre-GSP
================================================================
Repo https://github.com/nvdriver/nvdriver (Rust, Linux, MIT). Dal loro
`tools/extract_gv100_firmware.py` (letto) + listing `tools/`:

### Estrazione firmware — dallo STESSO blob RM (famiglia 580)
- Sorgente atteso: `/usr/src/nvidia-580.178.04/nvidia/nv-kernel.o_binary` (noi: 580.196.07, stessa famiglia).
- `--family gp10x` estrae i bundle (offset del LORO 580.178.04): `0x1143150` = **ACR HS + firme** (`_nv016888rm`),
  `0x1143308` = **PMU HS bl** (`_nv052065rm`), `0x1143768` = **PMU LS** (`_nv052098rm`), `0x11432e0` = Devinit PMU
  loader (gp104). gp100: `0x1143290` ACR HS (`_nv016828rm`), `0x1143740` PMU LS (`_nv052097rm`).
- Container `NVRSFW01`: magic+ver+count+SHA256(sorgente)+record 64B {descriptor,bundle,tag,decoded_size,
  stored_bytes,flags,offset,SHA256}. Copiano i byte **invariati**; "l'autenticità la stabilisce solo la GPU"
  (= via non-forge, come la nostra).

### ⭐ CONFERMA DECISIVA: i 5 simboli SONO NEL NOSTRO BLOB 580.196.07
Grep su `nv-kernel.o_binary` (580.196.07): `_nv016888rm`, `_nv052065rm`, `_nv052098rm`, `_nv016828rm`,
`_nv052097rm` = **1 occorrenza CIASCUNO**. ⇒ La mappa bundle di nvdriver si applica a noi (gli OFFSET differiscono
perché build diversa, ma i SIMBOLI sono gli stessi → localizzabili via `.rela` come già facevamo). `_nv016888rm`
"ACR HS + sigs gp10x" è con ogni probabilità la famiglia **e2056** che avevamo isolato.

### File-strumento di nvdriver = la RICETTA che ci mancava (DA LEGGERE, non ancora letti)
Nel loro `tools/` (nomi dal listing): **`acr_bootstrap_notes.json`** (note di boot ACR = probabile sequenza
registri/descrittore), **`analyze_acr_bootstrap.py`**, `_falcon_acr_oracle_elf.py`, `_gpu_acr_falcon_oracle_check.py`,
`_gpu_pmu_oracle_check.py`, `check_gpu_acr_load_binary.py`, `check_gpu_falcon_ls_start_binary.py`, **molti
`check_gpu_clock_*.py`**, e una dir **`tools/gp106/`** (Pascal desktop, vicino a gp107). Il boot vero è in
`src/nvidia/kernel` e `src/nvidia/src` (non ancora letti).

### Reclock NDIV (dal README, verbatim breve)
"`v100_hbm_ndiv=82` for `1107 MHz`" (stock 877.5). `v100_p0_gpc_ndiv` default 190, **capped 172 senza voltage
scaling** (= conferma: oltre il punto VF serve voltaggio). NDIV live = manopola clock (coerente con nostro sera-51/53).

================================================================
## PARTE 3 — MAPPA DELLE PORTE (onesta) e prossimi passi
================================================================
- **Porta COMPUTE (GR via ACR nouveau)**: APERTA, asset locali presenti. Già di fatto in uso (TEST_80). Opzionale
  consolidarla sul set nouveau pulito.
- **Porta RECLOCK via PMU**: la ricetta RM (e2056/`_nv016888rm` + PMU `_nv052098rm`) + il setup BROM che non
  riuscivamo a reversare → ora **leggibile** nei tool nvdriver. Questa è la terza porta, ora concretamente attaccabile.

### PROSSIMI PASSI (ordine, METODO = leggere open, non reversare binario)
1. **Leggere da nvdriver** (prossimo fetch): `tools/acr_bootstrap_notes.json` + `analyze_acr_bootstrap.py` +
   `src/nvidia/kernel`/`src/nvidia/src` per: sequenza upload HS IMEM/DMEM, **registri BROM (PARAADDR/ucode_id/
   MOD_SEL/DMATRFBASE/BOOTVEC/CPUCTL)**, offset DMEM di firma+descrittore. + i `check_gpu_clock_*.py` e `tools/gp106/`
   per la mappa clock Pascal e la sequenza NDIV/EN_DYNRAMP.
2. **Localizzare i 5 bundle nel NOSTRO blob** via `.rela` (metodo bd_extract già nostro) → estrarre `_nv016888rm`
   (ACR HS+firme) e `_nv052098rm` (PMU LS) dalla nostra build e confrontarli con e2056/e1882 già isolati.
3. **Decodificare `desc-1.bin` nouveau** contro lo struct `flcn_acr_desc` → dare al Mac il descrittore corretto
   campo-per-campo (chiude il punto che a sera-24/27 era "parziale").
4. Sintesi → istruzioni kext per il Mac: adottare la ricetta RM completa (non più mista nouveau-ACR+RM-fw).

## TODO salvataggio durevole
- Copiare da scratchpad a SCAMBIO i file nouveau decompressi: `gp102_sec2_{image,desc-1,sig-1}.bin`,
  `gp100_acr_{ucode_load,bl,ucode_unload}.bin` → in `AMBIENTE_LINUX/strada_acr_rm/set_nouveau_pascal/` (durevole).

## Nota
Nessun file cancellato/sovrascritto. Grep/letture read-only sul blob; decompressioni in scratchpad; scritture solo
file nuovi su SCAMBIO + memoria. La chiave HW-SCP resta invalicabile per il FORGE; questa strada NON forgia, riusa
il firmware genuino con la ricetta di boot corretta — esattamente ciò che prima cercavamo nel posto sbagliato.
