# HAND-OFF — WPR con PMU REALE pronto per il test hardware (ACR-1 / ANALISI_43)

Data: 03/12/2026 (sera-9, lato Linux). Prosecuzione di ANALISI_43 passo "immagine PMU reale".

## Cosa è stato fatto
Dalla strada B (reverse del blob proprietario `nv-kernel.o_binary`, driver 580.196.07) è stato
isolato l'ucode **PMU** del chip Pascal `impl==10` (candidato GP107) e costruito il WPR reale.

- Candidato PMU = **k2203** (archivio bindata, slot HAL `0x370`). Terzetto in
  `firmware/nvidia/gp107/pmu_k2203/` (image-1.bin 124160, desc-1.bin 656, sig-1.bin 192).
  - desc in formato classico v1 (identico a nouveau SEC2), `image_size == file` esatto,
    `lsf_signature` **version=1**, firma **reale** (non il segnaposto 0xAA).
- L'altro falcon legacy a impl==10, **k2200** (slot `0x378`), è stato **ESCLUSO**: il suo desc
  non è in formato v1 (date 2026, tools 4, geometria incoerente) → la build fallisce. Non è il PMU
  per l'ACR nouveau di GP107.

## WPR da usare
    src/acr/out_pmu_k2203/wpr_blob_01.bin
    sha256 = e3ad2600349bcd0009bcfffdef1cb1087130b5dd3b55dcd1ac67ce803d88ca8a
    size   = 285952 byte (0x45d00)
Rapporto completo: `src/acr/out_pmu_k2203/wpr_rapporto_01.txt` (verifiche: tutte superate, 4 falcon).

Ricostruibile con:
    cd src/acr
    python3 -I costruisci_wpr_03.py <repo>/firmware/nvidia <repo>/firmware/SHA256_PMU_01.txt \
            <repo>/src/acr/out_pmu_k2203 0xffe40000 gp107/pmu_k2203/
(`SHA256_PMU_01.txt` = SHA256_01.txt + le 6 righe dei terzetti PMU k2203/k2200.)

## ATTENZIONE — la geometria WPR è CAMBIATA rispetto al segnaposto
Con l'immagine PMU reale (grande) l'allocazione è cresciuta (ANALISI_43 lo prevedeva):

| | segnaposto (out_03) | PMU reale k2203 (out_pmu_k2203) |
|---|---|---|
| WPR_START | 0xffe40000 | 0xffe40000 (invariato) |
| allocazione (ombra+WPR) | 0x80000 | **0x100000 (1 MiB)** |
| ombra (shadow) base | 0xffe00000 | **0xffdc0000** |
| wpr_size | 0x28d00 | **0x45d00** |

→ Il **kext** deve riservare/puntare la regione WPR con **base ombra 0xffdc0000** e **dimensione 0x100000**
  (non più 0x80000). La metà alta (WPR vero) parte a 0xffe40000 e il contenuto occupa 0x45d00.

## Lato kext (0.31.0) — DA SCRIVERE (macOS/Xcode, come da ANALISI_43 §2)
Sorgente: `src/PascalPost/PascalPost_30.cpp` (`wprLoad` ~2071, `sec2Bootstrap` ~2544).
1. Togliere il gate che blocca il PMU (permettere LSF id 0); controlli solo STRUTTURALI sulla voce PMU.
2. Caricare questo `wpr_blob_01.bin` con la nuova geometria (ombra 0xffdc0000, size 0x100000).
3. Aggiungere selettore **`test pmu-dry`**: bring-up normale (fw → wpr v03 → scrub → acr-cfg 0x1f8 →
   bootstrap FECS/GPCCS) e poi `sec2Bootstrap(0, "pmu-boot")`, registrando le 4 parole in `pmu-boot-msg`.

## Lettura dell'esito (chiave `pmu-boot-msg` = "w0 w1 w2 w3")
- immagine reale, **w2==0 e w3==0** → **JACKPOT**: l'ACR ha ACCETTATO l'ucode PMU reale di GP107.
  → sia il PMU (k2203) sia l'ipotesi `impl==10 == GP107` sono confermati.
- **errore di firma** → due possibilità: (a) il PMU non è di GP107 (cioè `impl==10` ≠ GP107 — gap
  ancora aperto in sera-9), oppure (b) ucode giusto ma firma/versione non compatibili.
  In tal caso: tornare al reverse per fissare `impl→chip` (disassemblare la rilevazione PMC_BOOT_42→halImpl),
  oppure provare gli altri gruppi SEC2/PMU.

## Sicurezza
Nessun clock toccato; sole scritture ai registri falcon/SEC2 già in uso (come Test 24–27).
L'immagine PMU resta confinata su questa macchina (progetto personale di interoperabilità).
