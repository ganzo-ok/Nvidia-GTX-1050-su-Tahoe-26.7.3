# HANDOFF Linux → Mac — sera-69 (09/12/2026): e2056, i NUMERI ESATTI GP107 delle 3 correzioni + sintesi reclock

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Chiude sera-67/68 con i valori ESATTI estratti
dal NOSTRO blob 580.196.07, mappati sui tag di nvdriver. Quota piena (settimanale 3%, 5h 22%) → spinta.

## Archivio e2056 (prod) completo — dal nostro blob (acr_archive.py), mappato ai tag nvdriver
`_nv016888rm` = archivio k2056..2061, 6 membri (identici in struttura all'archivio debug e2062 k2062..2067):

| k | tag | significato (nvdriver) | size | valore |
|---|-----|------------------------|------|--------|
| 2056 | **0x23** | image HS | 0x1800 | `d0004000…` (= hs_e2056.bin) |
| 2057 | **0x18** | geometria/load_header | 36 | `[0, 0x100, 0x1000, 0x800, 1, 0x100, 0xf00, 0x100, 0]` |
| 2058 | **0x3d** | **firma PRODUCTION** | 16 | **`73f813c0de327d0f5ab964f3b40c44f2`** |
| 2059 | **0x39** | firma development | 16 | `4f035c95b77c6059dcfb5a1c904ec115` |
| 2060 | **0x3b** | **patch_loc (offset firma nell'immagine)** | 4 | **`0x00001710`** |
| 2061 | **0x3a** | patch slot/index | 4 | `0x00000000` |

(e2062 debug: 0x3d=`cca3f3cb…`, 0x39=`e643e0bf…`, stesso patch_loc 0x1710. Per GP107 prod-fused si usa e2056.)

================================================================
## LE 3 CORREZIONI, CON I NUMERI ESATTI (pronte da cablare)
================================================================

### ① Descrittore = `RM_FLCN_BL_DMEM_DESC` (84 B) a **DMEM offset 0**
NON il `flcn_acr_desc` a DMEM 0x200/0x210 che montavamo. Il bootloader HS legge il suo descrittore BL a DMEM 0.
(Il `flcn_acr_desc` 0x78B — sig[4]@0, wprRegionID@0x10, wprOffset@0x14, mmuRange@0x18, noRegions@0x1c,
regionProps@0x20/0x3c, ucodeBlobSize@0x58, Base@0x60, vpr@0x68 — sta NELLA sezione dati dell'immagine, non in DMEM.)

### ② Firma patchata DENTRO l'immagine a **offset 0x1710** (slot 0), NON a DMEM 0x0
patch_loc = tag 0x3b = **0x1710** ; slot = tag 0x3a = **0**. L'immagine è 0x1800; il blocco dati è [0x1000,0x1800];
0x1710 cade nei dati (fuori dal range CODE autenticato [0x100,0x1000) → coerente col vincolo sera-27). La firma
(16 B) va scritta a **image[0x1710:0x1720]**.
⚠️ CORREZIONE a un NOSTRO errore: in SPEC sera-24 `0x1710` era segnato come "ucode_size" → **sbagliato**: 0x1710 è
il **patch_loc**. Le dimensioni vere sono nella geometria (tag 0x18): non-sec 0x100, CODE 0x1000@0x100, DATA
0x800@0x1000.

### ③ ⭐ Firma PRODUCTION = **`73f813c0de327d0f5ab964f3b40c44f2`** (tag 0x3d) — NON `4f035c95`
A sera-25 avevamo concluso 0x39 (`4f035c95`) = prod: **ERRORE**. nvdriver (`gp106/acr_firmware.py`, step `_nv016965rm`)
etichetta **tag 0x3d = production, 0x39 = development**. Incrociato col nostro archivio: prod = `73f813c0` (0x3d).
Su GP107 **prod-fused** la BROM pretende la firma PRODUCTION → se finora patchavamo `4f035c95` (dev), **la BROM
rifiutava**. ⇒ **CANDIDATO CAUSA RADICE del muro e2056.** Prova minima: patchare `73f813c0` a image[0x1710].

================================================================
## SEQUENZA DI LANCIO (da sera-68; base SEC2 Pascal = 0x840000; offset falcon-relative)
================================================================
ENGINE_RESET(0x3c0) ×3 + PMC bit14 clear/set + reg(+0x084)=0x140000a1 + IRQMCLR=0xffffffff → instance-bind
(+0x054)=0x407fdf78 → DMEMC(0x1c0)=0x1000000 + desc 84B → IMEMC(0x180) codice loader a IMEM-top
`((hwcfg&511)-size//256)*256` → MAILBOX0(0x40)=0xfe → BOOTVEC(0x104)=entry<<8 → CPUCTL(0x100)=2 (start).
Offset: MAILBOX0 0x40, ITFEN 0x48, CPUCTL 0x100, BOOTVEC 0x104, DMATRFBASE 0x110, IMEMC/D/T 0x180/4/8,
DMEMC/D 0x1c0/4, ENGINE_RESET 0x3c0. L'HS ACR poi avvia il PMU LS (CPUCTL 0x50 → BOOTVEC 0x5e00 → CPUCTL 0x52,
args 48B @ DMEM 0xffd0).

================================================================
## SINTESI RECLOCK — i due muri sono COLLEGATI (ipotesi forte, motivata)
================================================================
Da `nvdriver/src/nvidia/kernel/pmu_bringup.rs` + clock:
- **Il cambio clock/NDIV è MMIO DIRETTO** (BAR0, `boost_*_p0`), NON un comando al PMU. Solo il **voltaggio** passa
  per RPC al PMU (RM_PMU_UNIT_VOLT).
- NDIV cap "172 (1290 MHz)" **senza voltage scaling** = conferma: oltre il punto VF serve voltaggio (PMU).
- Gli **offset NDIV li abbiamo già** (sera-53, da nouveau gk20a/gm20b): `NDIV_SLOWDOWN 0x13703c` (bit31=EN_DYNRAMP
  trigger), COEFF 0x137024, `GPC2CLK_OUT 0x137250`, `SEL_VCO 0x137100`.
- **MA a TEST_78/79 quei registri erano priv-gated (`0xbadf5040`) all'host.** IPOTESI che ne esce: erano gated
  **perché il secure-boot ACR/PMU non era mai completato**; nvdriver fa MMIO diretto PERCHÉ ha finito il bring-up e
  i registri clock sono aperti. ⇒ **Riparare il boot e2056 (3 correzioni sopra) dovrebbe ALZARE il PLM e riaprire i
  registri clock → il reclock MMIO diretto (la via nvdriver) diventa percorribile.** I due muri (ACR e reclock)
  sono lo stesso muro: il secure-boot incompleto.
- Limite onesto: up-clock oltre il VF resta legato al voltaggio (PMU RPC, più duro). Ma **down-clock e reclock a
  voltaggio di boot via MMIO diretto** dovrebbero aprirsi una volta bootato e2056.

## DA FARE lato Mac (ordine; prova diagnostica netta)
1. **e2056**: patchare firma **PROD `73f813c0` a image[0x1710]** (③+②), descrittore **BL 84B a DMEM 0** (①),
   sequenza di lancio sopra. Flashare, leggere mbox0/PC. **Successo = PC avanza oltre 0x100 / mbox0 ≠ 0xcafebeef.**
2. Se e2056 autentica e il PMU parte: **ri-sondare i registri clock** (0x13703c, 0x137250, 0x137024): se ora NON
   sono più `0xbadf5040` → il PLM si è aperto → provare reclock MMIO diretto (NDIV + trigger EN_DYNRAMP bit31).

## File durevoli (SCAMBIO)
Membri archivio e2056/e2062 taggati: `AMBIENTE_LINUX/strada_acr_rm/catture_acr/archivio_e2056_tagged/` + sha.
Set nouveau Pascal: `.../set_nouveau_pascal/`. Handoff precedenti: sera-67 (porte open), sera-68 (ricetta boot).

## Nota
Nessun file cancellato/sovrascritto. Letture open via raw (no login). La via NON forgia: riusa il firmware genuino
con firma/descrittore/patch_loc corretti. Reclock-code Pascal esatto (register NDIV) è nel crate `nv_rs_core` di
nvdriver (non nel listing del repo pubblico); ma gli offset nouveau che già abbiamo bastano per la prova 2.
