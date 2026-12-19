// PascalPost 0.4.0: POST GP107, poi confronto BAR1 / finestra PRAMIN in sola lettura della VRAM.
//
// PRIMO KEXT CHE SCRIVE SULLA GPU. Si attiva solo con il boot-arg -ppost: senza, probe() rifiuta il
// dispositivo e lo prende PascalProbe (punteggio più basso). Tutto quello che scrive è volatile
// (registri e memoria interna del PMU): la flash della scheda non viene toccata.
//
// Sequenza copiata da nouveau (Linux, MIT): subdev/devinit/gm200.c (gm200_devinit_post, pmu_load,
// pmu_code, pmu_data, pmu_args, pmu_exec), falcon/gm200.c e falcon/gp102.c (reset del falcon PMU),
// subdev/bios/pmu.c (descrittori delle app PMU). Analisi in ANALISI_04_POST_GP107.md.
//
//   1. legge la VBIOS dal metodo ACPI PEGP._ROM (come PascalProbe 0.3.0);
//   2. se il POST è già fatto (0x02240c bit 1) non fa niente;
//   3. reset del falcon PMU, carica l'app DEVINIT (tipo 0x04) e le tabelle di init (BIT 'I'), la esegue
//      e aspetta la fine (0x10a040 bit 0x2000, massimo 2 s);
//   4. carica ed esegue l'app PRE_OS (tipo 0x01), come nouveau;
//   5. rilegge lo stato e la VRAM;
//   6. dopo il POST legge e pubblica i registri di bind delle BAR (0x1700, 0x1704, 0x1710, 0x1714) e
//      lo stato VPR (0x100cd0), tutti in sola lettura;
//   7. per sei offset legge 64 byte da BAR1 e 64 byte dallo stesso indirizzo fisico tramite la finestra
//      PRAMIN (BAR0 + 0x700000, base in 0x1700) e pubblica se coincidono. L'unica scrittura è il
//      registro della finestra 0x1700, rimesso al valore originale alla fine. La VRAM non viene scritta.
//      Analisi in ANALISI_05_BAR1_VRAM.md.
//   8. (novità 0.5.0) SOLO con il boot-arg -ppostwr: primo test di scrittura nella VRAM, progettato in
//      ANALISI_06_PROGETTO_SCRITTURA_VRAM.md. Una pagina da 4 KiB all'indirizzo fisico 0x01000000:
//      controlli preliminari, salvataggio, motivo A via BAR1, motivo ~A via PRAMIN, ripristino
//      dell'originale, controllo delle pagine vicine. Pubblica solo gli esiti ("PS-wr-*").
//      Senza -ppostwr la 0.5.0 si comporta come la 0.4.0.
//   9. (novità 0.6.0) dopo il POST, SOLO LETTURE: tabella dei dispositivi PTOP (0x022700-0x0227fc) e
//      stato della FIFO (PBDMA, runlist, USERD, interrupt, PCCSR dei primi 16 canali), pubblicati come
//      "PS-ptop" e "PS-fifo-regs" (dati grezzi, decodificati a parte). Serve a scegliere runlist e
//      PBDMA per il primo comando alla GPU (ANALISI_07_PRIMO_COMANDO_GPU.md).
//  10. (novità 0.7.0) SOLO con il boot-arg -ppostcmd: primo comando alla GPU, progettato in
//      ANALISI_08_PROGETTO_TEST12_COMANDO.md. Canale 0 in un TSG sulla runlist 5 (copy engine LCE2,
//      PBDMA 2), tabelle delle pagine Pascal con mappatura identica di 11 pagine a 16 MiB, un solo
//      GPFIFO con un semaphore release dell'host (nessun firmware). Interrupt della GPU lasciati spenti:
//      tutto in polling. Smontaggio e ripristino della VRAM comunque vada. Esiti in "PS-cmd-*".
//      (0.8.0, dopo il Test 12) accende il copy engine LCE2 in PMC_ENABLE (bit 21 = indice di reset
//      PTOP, come nvkm_mc_enable) e lo rimette com'era alla fine; corregge l'attesa TLB (nouveau aspetta
//      0x100c80 & 0x00ff0000 DIVERSO da zero); controlla che la runlist 5 non sia bloccata (0x002630).
//  11. (novità 0.9.0) SOLO con il boot-arg -ppostce: prima copia di VRAM fatta dal copy engine LCE2,
//      progettata in ANALISI_09_PROGETTO_TEST14_COPY_ENGINE.md. Stesso canale del Test 13 con 13 pagine
//      mappate; SET_OBJECT PASCAL_DMA_COPY_B (0xC1B5) sul sottocanale 4, copia di 4 KiB da 0x0100B000 a
//      0x0100C000 con LAUNCH_DMA 0x38E e semaphore del motore. Esiti in "PS-ce-*". cmdTest invariato.
//  12. (novità 0.10.0, ANALISI_10) SOLO con -ppostq: coda di 5 voci GPFIFO con kick in due tempi e 4 copie
//      da 512 KiB in VRAM, con timestamp dei semaphore (velocità). Esiti in "PS-q-*".
//  13. (novità 0.10.0, ANALISI_10) SOLO con -ppostsys: copia di 512 KiB dalla RAM del Mac alla VRAM e
//      ritorno (buffer contiguo, indirizzo da IODMACommand, PTE di sistema coerente). Esiti in "PS-sys-*".
//      cmdTest e ceTest invariati.
//  14. (novità 0.11.0, ANALISI_12) SOLO con -ppostgr: ricognizione di SEC2 e GR senza firmware. Accende per un
//      momento GR e SEC2 in PMC_ENABLE, legge firma prod/debug, stato dei falcon, topologia GPC/TPC, VPR/WPR,
//      poi li rimette in reset. Esiti in "PS-gr-*". I test precedenti sono invariati.
//  15. (novità 0.12.0, ANALISI_13) SOLO con -ppostscrub: esegue lo scrubber VPR firmato NVIDIA
//      (linux-firmware nvidia/gp102/nvdec/scrubber.bin, incorporato da build_12.sh) sul falcon NVDEC con la
//      firma di produzione, come gp102_fb_vpr_scrub di nouveau. Esiti in "PS-scrub-*".
//  16. (novità 0.13.0, ANALISI_14 fase 1) user client per pascalctl: le prove 8 e 10-15 si possono lanciare
//      dopo il login con "sudo pascalctl test <nome>" (solo root, un client, una prova per volta), senza
//      riavviare. All'avvio il comportamento è quello della 0.12.0. Esiti in "PS-ctl-*" e nelle "PS-*" di ogni prova.
//  17. (novità 0.14.0, ANALISI_15 fase 2) pascalctl fw: firmware NVIDIA caricati dal programma, accettati solo se
//      dimensione e SHA-256 coincidono con firmware/SHA256_01.txt (tabella incorporata). pascalctl reset: GPU spenta
//      e riaccesa con DGPU._OFF/_ON (SSDT di test), stato PCI salvato/ripristinato, nuovo POST. Esiti in "PS-reset-*".
//      La VBIOS resta in memoria dopo l'avvio (serve al reset).
//  18. (novità 0.15.0, ANALISI_16) pascalctl wpr: pacchetto WPR (src/acr/costruisci_wpr_01.py), accettato solo con le
//      firme dei file *_sig caricati. pascalctl test acr (o -ppostacr): ombra a 0x02000000, ACR HS (acr/ucode_load,
//      firma di produzione) caricato via PIO su SEC2, WPR a 0x02040000, poi avvio dell'RTOS di SEC2 e lettura del
//      messaggio di init. SEC2 resta acceso: si torna allo stato iniziale con pascalctl reset. Esiti in "PS-acr-*".
//  19. (novità 0.16.0, TEST_21/RISULTATI_01) test acr = variante B come nouveau: bootloader acr/bl in cima alla IMEM,
//      descrittore flcn_bl_dmem_desc_v1, immagine dell'ACR in VRAM (0x02110000) letta via DMA attraverso blocco istanza
//      e VMM nostri legati a SEC2 (gm200_flcn_bind_inst). La variante A (PIO, 0.15.0) resta come test acr-pio.
//  20. (novità 0.17.0, TEST_22/RISULTATI_01) pascalctl acr-cfg <flag>: descrittore e ambiente dell'ACR configurabili
//      (bit 0 descrittore come nvgpu gp106; bit 1 blob nel descrittore nouveau; bit 2 init FB come gm200_fb_init).
//      Dopo l'ACR legge i TRACEPC del falcon (gm200_flcn_tracepc) e i registri FB/MMU.
//  21. (novità 0.18.0, TEST_25/RISULTATI_01) altri flag di acr-cfg, dalle differenze con la traccia di nouveau:
//      bit 3 tutti i motori accesi (PMC 0xffffffff, poi reset di SEC2 via PMC); bit 4 init FB corretta (pagine da
//      128 KiB, 0x100cc4 = 0x40000, 0x100c80 |= 0x1800); bit 5 LTC (ZBC azzerate); bit 6 ombra/WPR in cima alla VRAM
//      (0xFFE00000/0xFFE40000, via PRAMIN); bit 7 immagine dell'ACR in RAM a VA 0; bit 8 0x087014 = 0xffffffff.
//      TRACEPC corretti (indice = sp).
//  22. (novità 0.19.0, ANALISI_18) pascalctl test fecs (o -ppostfecs): ACR, reset e init di GR dalla traccia di nouveau
//      (gr_init_01.h), BOOTSTRAP_FALCON di FECS e GPCCS a SEC2, avvio e domande a FECS. Esiti in "PS-fecs-*".
//      (novità 0.80.0 TEST 100, Linux sera-164) acr-cfg bit 0x200 (run 0x703f8 = 0x701f8 | 0x200): col Ramo B (i) che
//      mette FECS+GPCCS in LS (bit 0x40000), prosegue DIRETTAMENTE in COMPUTE senza re-bootstrap ne' reset GR:
//      §4 letture clock/floorsweep + FASE A init PGRAPH + FASE B falcon_start + metodi FECS discover. Esiti in "PS-t100-*".
//  23. (novità 0.20.0, ANALISI_27) pascalctl test golden (o -ppostgolden): dopo test fecs genera il contesto golden con
//      gli stessi indirizzi virtuali della traccia (gr_golden_01.h) e lo confronta con quello di nouveau. "PS-golden-*".
//  24. (novità 0.21.0, ANALISI_28) pascalctl test grch (o -ppostgrch): dopo il golden, canale sulla runlist 0 e semaforo
//      scritto dalla classe compute 0xC1C0. "PS-grch-*". Il golden elenca fino a 40 parole diverse.
//  25. (novità 0.22.0, ANALISI_29) pascalctl test cp (o -ppostcp): sullo stesso canale lancia il primo programma compute
//      (gr_compute_01.h), che scrive un valore in VRAM. "PS-cp-*".
//  26. (novità 0.23.0, ANALISI_30) pascalctl test mt (o -ppostmt): 16384 thread compute, R[i] = A[i]*B[i] + 1 (gr_mt_01.h),
//      confronto di ogni risultato. "PS-mt-*".
//  27. (novità 0.24.0, ANALISI_31) sessione di calcolo: pascalctl cp-apri / cp-lancia / cp-stato / cp-chiudi. Il canale
//      resta attivo e i lavori (.pjob) si lanciano uno dopo l'altro; QMD costruito dal kext, limiti, tabelle isolate
//      (solo VRAM, niente RAM del Mac). "PS-job-*".
//  28. (novità 0.25.0, ANALISI_32 A) parametri dei lavori nel buffer costante 0 (fino a 4 KiB, sola lettura), temperatura
//      della GPU in sola lettura (0x020460, gp100_temp_get) con limite 85/80 gradi per i nuovi lavori.
//  29. (novità 0.26.0, ANALISI_32 B) copia veloce con LCE2 su un canale e una VMM separati (chid 1, runlist 5): i dati dei
//      lavori passano da un buffer di RAM di 4 MiB; dati fino a 64 MiB (.pjob versione 2, VA 0x1000000); fault letti
//      durante l'attesa. La VMM dei programmi compute continua a non contenere pagine di RAM.
//
// Boot-arg:
//   -ppost         abilita il kext (altrimenti non fa niente)
//   -ppostnopreos  salta il passo 4
//   -ppostwr       abilita il passo 8 (scrittura e ripristino di una pagina VRAM)
//   -ppostcmd      abilita il passo 10 (primo comando alla GPU)
//   -ppostce       abilita il passo 11 (copia di VRAM con il copy engine)
//   -ppostq        abilita il passo 12 (coda di comandi, Test 15)
//   -ppostsys      abilita il passo 13 (copie RAM <-> VRAM, Test 16)
//   -ppostgr       abilita il passo 14 (ricognizione SEC2/GR, Test 17)
//   -ppostscrub    abilita il passo 15 (scrubber della VPR, Test 18)

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOUserClient.h>
#include <kern/clock.h>
#include <libkern/version.h>
#include <pexpert/pexpert.h>
#include <mach/kmod.h>

#define PSLOG(fmt, ...) IOLog("PascalPost: " fmt "\n", ##__VA_ARGS__)

extern "C" kern_return_t _start(kmod_info_t *ki, void *d);
extern "C" kern_return_t _stop(kmod_info_t *ki, void *d);
// 0.27.0: lavori .pjob versione 3 = versione 2 con la firma SHA-256 su intestazione (campo firma a zero), codice e parametri;
// i dati NON sono firmati. Firma verificata prima di copiare i dati. Versioni 1 e 2 invariate. Tempi interni PS-job-*-us.
// 0.28.0 (ANALISI_33): lavori versione 4 = versione 3 + IOFF (byte 104) e FLAGS (byte 108, deve essere 1 = conserva):
// la zona dati della sessione NON si azzera tra un lavoro e l'altro; si scrivono solo INIT byte a IOFF (multipli di 4 KiB);
// OLEN puo' essere 0. cp-apri azzera una volta tutti i 64 MiB. Nuovi tempi PS-job-map/setup/wait/total-us.
// 0.29.0 (Test 41: la mappa della BAR1 costava ~5 ms a lavoro): BAR1 mappata una volta all'apertura della sessione
// (fJobMap), usata dai lavori e rilasciata da cp-chiudi, reset e stop. Senza mappa (non riuscita) si torna a quella per lavoro.
// 0.30.0 (ANALISI_36 strada D, Test 51): comando reg-leggi (selettore 10) in SOLA LETTURA: legge fino a 1024 registri BAR0
// consecutivi, solo dentro le zone di PMC, PTIMER, GPIO/PMGR, PTHERM, PMU (senza le porte IMEM/DMEM), anello PRIV e PTRIM
// (PLL e contatori delle frequenze). Nessuna scrittura: serve solo a vedere se i registri delle frequenze sono leggibili.
// 0.39.0 (Linux sera-40): RegZone di SOLA LETTURA 0x122000-0x122200 (stato errore priv-ring SYS).
// 0.40.0 (TEST_74, write GPCPLL AUTORIZZATO dall'utente in chat): comando reg-scrivi (selettore 11), scrittura MIRATA
// di UN registro con readback, allow-list RIGIDA nel kext a SOLI {0x137044 (COEFF PLL spento, Stadio 1), 0x137024
// (COEFF GPCPLL, Stadio 2 reclock via PDIV)}. Nessun altro registro scrivibile; CFG/SEL_VCO restano non scrivibili.
extern "C" { KMOD_EXPLICIT_DECL(it.xps9560.PascalPost, "0.30.0", _start, _stop) }
extern "C" kern_return_t _start(kmod_info_t *, void *) { return KERN_SUCCESS; }
extern "C" kern_return_t _stop(kmod_info_t *, void *)  { return KERN_SUCCESS; }

// --- registri BAR0 (nouveau) ---
static constexpr uint32_t NV_PMC_BOOT_0     = 0x000000;
static constexpr uint32_t NV_PMC_ENABLE     = 0x000200;
static constexpr uint32_t NV_PTIMER_TIME_0  = 0x009400;
static constexpr uint32_t NV_DEVINIT_STATUS = 0x02240c; // bit 1 = POST eseguito
static constexpr uint32_t NV_TOP_FBPA_COUNT = 0x02243c;
static constexpr uint32_t NV_PFB_MMU_LOCAL_MEMORY_RANGE = 0x100ce0;
static constexpr uint32_t NV_PFBPA_AMOUNT   = 0x90020c; // MB per FBPA, passo 0x4000
static constexpr uint32_t NV_PFBPA_STRIDE   = 0x4000;

// --- falcon PMU, base 0x10a000 (falcon/gm200.c, falcon/gp102.c, devinit/gm200.c) ---
static constexpr uint32_t PMU = 0x10a000;
static constexpr uint32_t FLCN_IRQMCLR  = PMU + 0x014;
static constexpr uint32_t FLCN_MAILBOX  = PMU + 0x040;  // devinit: 0x5000 prima dell'avvio, bit 0x2000 = finito
static constexpr uint32_t FLCN_IRQDEST  = PMU + 0x048;
static constexpr uint32_t FLCN_HWCFG_ID = PMU + 0x084;  // nouveau ci scrive PMC_BOOT_0
static constexpr uint32_t FLCN_CPUCTL   = PMU + 0x100;
static constexpr uint32_t FLCN_BOOTVEC  = PMU + 0x104;
static constexpr uint32_t FLCN_DMACTL   = PMU + 0x10c;  // bit 1-2: scrubbing della memoria in corso
static constexpr uint32_t FLCN_IMEMC    = PMU + 0x180;
static constexpr uint32_t FLCN_IMEMD    = PMU + 0x184;
static constexpr uint32_t FLCN_IMEMT    = PMU + 0x188;
static constexpr uint32_t FLCN_DMEMC    = PMU + 0x1c0;
static constexpr uint32_t FLCN_DMEMD    = PMU + 0x1c4;
static constexpr uint32_t FLCN_ENGCTL   = PMU + 0x3c0;  // bit 0: reset del motore (gp102_flcn_reset_eng)

// --- bind delle BAR e finestra PRAMIN (header NVIDIA gm107/dev_bus.h, nouveau bar/gf100.c, instmem/nv50.c) ---
static constexpr uint32_t NV_PBUS_BAR0_WINDOW = 0x001700; // BASE 23:0 = indirizzo fisico >> 16, TARGET 25:24 (0 = VRAM)
static constexpr uint32_t NV_PBUS_BAR1_BLOCK  = 0x001704; // MODE bit 31: 0 = fisico (reset), 1 = virtuale
static constexpr uint32_t NV_PBUS_BIND_STATUS = 0x001710;
static constexpr uint32_t NV_PBUS_BAR2_BLOCK  = 0x001714;
static constexpr uint32_t NV_PFB_VPR_STATUS   = 0x100cd0; // nouveau gp102_fb_vpr_scrub_required: bit 0x10 = VPR bloccata
static constexpr uint32_t NV_PRAMIN           = 0x700000; // finestra da 1 MiB in BAR0
static constexpr uint32_t kPraminSize         = 0x100000;

// --- test di scrittura (novità 0.5.0, ANALISI_06) ---
static constexpr uint32_t kWrTarget = 0x01000000;   // 16 MiB: dentro BAR1, contenuto non deterministico tra Test 8 e 9
static constexpr uint32_t kWrPage   = 0x1000;
static constexpr uint32_t kWrWords  = kWrPage / 4;
static constexpr uint32_t kNoError  = 0xFFFFFFFFu;

// --- primo comando alla GPU (novità 0.7.0, ANALISI_08 §2-§3) ---
// 11 pagine a 16 MiB, indirizzo virtuale GPU = indirizzo fisico = offset in BAR1 (modo fisico)
static constexpr uint32_t kCmdBase   = 0x01000000;
static constexpr uint32_t kCmdPages  = 11;
static constexpr uint32_t kCmdSize   = kCmdPages * 0x1000;
static constexpr uint32_t kCmdInst   = kCmdBase + 0x0000;   // blocco istanza con RAMFC
static constexpr uint32_t kCmdPd3    = kCmdBase + 0x1000;
static constexpr uint32_t kCmdPd2    = kCmdBase + 0x2000;
static constexpr uint32_t kCmdPd1    = kCmdBase + 0x3000;
static constexpr uint32_t kCmdPd0    = kCmdBase + 0x4000;
static constexpr uint32_t kCmdPt     = kCmdBase + 0x5000;
static constexpr uint32_t kCmdUserd  = kCmdBase + 0x6000;
static constexpr uint32_t kCmdGpfifo = kCmdBase + 0x7000;   // 512 voci da 8 byte
static constexpr uint32_t kCmdPb     = kCmdBase + 0x8000;
static constexpr uint32_t kCmdRl     = kCmdBase + 0x9000;
static constexpr uint32_t kCmdSem    = kCmdBase + 0xA000;
static constexpr uint32_t kCmdChid   = 0, kCmdTsg = 0;
static constexpr uint32_t kCmdRunl   = 5, kCmdPbdma = 2, kCmdEngn = 5;   // LCE2 (Test 11)
static constexpr uint32_t kCmdPayload = 0xCAFE1234u;

static constexpr uint32_t NV_PFIFO_INTR      = 0x002100;
static constexpr uint32_t NV_PFIFO_USERD_BAR1 = 0x002254;   // nouveau: 0x10000000 | indirizzo BAR1 >> 12
static constexpr uint32_t NV_PFIFO_RL_BASE   = 0x002270;
static constexpr uint32_t NV_PFIFO_RL_SUBMIT = 0x002274;
static constexpr uint32_t NV_PFIFO_RL_INFO   = 0x002284;   // + runlist * 8, bit 20 = aggiornamento in corso
static constexpr uint32_t NV_PFIFO_RUNQ_MAP  = 0x002390;   // + pbdma * 4, maschera delle runlist servite
static constexpr uint32_t NV_PFIFO_PREEMPT   = 0x002634;
static constexpr uint32_t NV_PFIFO_ENGN_STAT = 0x002640;   // + motore * 8
static constexpr uint32_t NV_PFIFO_RUNQ_STAT = 0x003080;   // + pbdma * 4, 0xe000 = occupata
static constexpr uint32_t NV_PPBDMA_INTR     = 0x040108;   // + pbdma * 0x2000
static constexpr uint32_t NV_PPBDMA_13C      = 0x04013c;   // + pbdma * 0x2000
static constexpr uint32_t NV_PCCSR_INST      = 0x800000;   // + chid * 8
static constexpr uint32_t NV_PCCSR_CTRL      = 0x800004;   // + chid * 8: 0x400 start, 0x800 stop
static constexpr uint32_t NV_MMU_CTRL        = 0x100c80;
static constexpr uint32_t NV_MMU_INV_PDB     = 0x100cb8;
static constexpr uint32_t NV_MMU_INV_TRIGGER = 0x100cbc;
static constexpr uint32_t NV_MMU_INV_PDB_HI  = 0x100cec;
static constexpr uint32_t NV_PFIFO_RL_BLOCK  = 0x002630;   // BIT(runlist) = runlist bloccata (gk104_runl_block)
static constexpr uint32_t kCmdEngnPmc        = 1u << 21;   // PTOP: LCE2 reset 21 -> nvkm_top_reset = BIT(21)

static constexpr uint32_t gp100Pde(uint32_t table) { return (table >> 4) | (1u << 1); }   // aperture VRAM
static constexpr uint32_t gp100Pte(uint32_t page)  { return (page >> 4) | 1u; }           // VALID, aperture VRAM 0

// --- copia di VRAM con il copy engine LCE2 (novità 0.9.0, ANALISI_09) ---
// Stesse strutture del Test 13 nelle prime 11 pagine, più sorgente e destinazione.
static constexpr uint32_t kCePages   = 13;
static constexpr uint32_t kCeSize    = kCePages * 0x1000;
static constexpr uint32_t kCeSemHost = kCmdBase + 0xA000;   // semaphore dell'host (come il Test 13)
static constexpr uint32_t kCeSemCe   = kCmdBase + 0xA010;   // semaphore rilasciato dal copy engine
static constexpr uint32_t kCeSrc     = kCmdBase + 0xB000;
static constexpr uint32_t kCeDst     = kCmdBase + 0xC000;
static constexpr uint32_t kCeWords   = 0x1000 / 4;
static constexpr uint32_t kCeClass   = 0xC1B5;              // PASCAL_DMA_COPY_B (nouveau gp102_ce)
static constexpr uint32_t kCeSubc    = 4;                   // nouveau: NvSubCopy
static constexpr uint32_t kCePayload = 0xC1B5600Du;
static constexpr uint32_t kCeDstFill = 0xDEADBEEFu;
// LAUNCH_DMA (clc1b5.h): NON_PIPELINED 2 | FLUSH 1<<2 | SEMAPHORE ONE_WORD 1<<3 | SRC PITCH 1<<7 |
// DST PITCH 1<<8 | MULTI_LINE 1<<9; interrupt nessuno, indirizzi virtuali. nouveau usa 0x386 senza semaphore.
static constexpr uint32_t kCeLaunch  = 0x2u | (1u << 2) | (1u << 3) | (1u << 7) | (1u << 8) | (1u << 9);
static_assert(kCeLaunch == 0x38E, "LAUNCH_DMA");
static constexpr uint32_t kCeRegBase      = 2 * 0x80;       // gp100_ce_intr: base = istanza * 0x80, LCE2
static constexpr uint32_t NV_CE_INTR_MASK = 0x10440c;       // + kCeRegBase
static constexpr uint32_t NV_CE_INTR      = 0x104410;       // + kCeRegBase: 1 blockpipe, 2 nonblockpipe, 4 launcherr
static constexpr uint32_t NV_CE_LAUNCHERR = 0x104418;       // + kCeRegBase: codice 3:0
static constexpr uint32_t NV_PFIFO_MMU_FAULT_ID = 0x00259c; // gf100_fifo_intr_mmu_fault: un bit per unità
static constexpr uint32_t NV_PFIFO_FAULT_INFO   = 0x002800; // + unità * 0x10 (gp100_fifo_intr_mmu_fault_unit)
static constexpr uint32_t kCeFaultUnit = 27;                // PTOP (Test 11): fault id di LCE2
static constexpr uint32_t kEngnCount   = 9;                 // stato motori 0..8 (punto aperto: indice di 0x002640)
static constexpr uint32_t pbHdr(uint32_t subc, uint32_t mthd, uint32_t n) {   // metodo incrementale
    return 0x20000000u | (n << 16) | (subc << 13) | (mthd >> 2);
}
static_assert(pbHdr(0, 0x10, 4) == 0x20040004 && pbHdr(4, 0x000, 1) == 0x20018000 &&
              pbHdr(4, 0x240, 3) == 0x20038090 && pbHdr(4, 0x400, 8) == 0x20088100 &&
              pbHdr(4, 0x300, 1) == 0x200180C0, "intestazioni del pushbuffer (ANALISI_09 §3)");

// --- coda di comandi e copie RAM <-> VRAM (novità 0.10.0, ANALISI_10) ---
static constexpr uint32_t kChPages = 15;                    // strutture: le 13 pagine del Test 14 + PT2 + PT3
static constexpr uint32_t kChSize  = kChPages * 0x1000;
static constexpr uint32_t kChPt2   = kCmdBase + 0xD000;     // PD0[9]:  VA 0x01200000-0x013FFFFF
static constexpr uint32_t kChPt3   = kCmdBase + 0xE000;     // PD0[10]: VA 0x01400000-0x015FFFFF
static constexpr uint32_t kChSlots = 5;                     // semaphore a 16 byte: kCmdSem + k * 0x10
static constexpr uint32_t kHostPayload = 0x51500000u;       // slot 0, semaphore dell'host (T0)
// LAUNCH_DMA come nouveau (0x386) con SEMAPHORE_TYPE = RELEASE_FOUR_WORD (2 << 3): valore + timestamp
static constexpr uint32_t kChLaunch4 = 0x2u | (1u << 2) | (2u << 3) | (1u << 7) | (1u << 8) | (1u << 9);
static_assert(kChLaunch4 == 0x396, "LAUNCH_DMA a quattro parole");
static constexpr uint32_t kQSrc = 0x01200000, kQDst = 0x01400000;   // Test 15: 2 MiB ciascuna (PT2, PT3)
static constexpr uint32_t kQBytes = 0x200000, kQChunk = 0x80000, kQCopies = 4;
static constexpr uint32_t kSysBuf = 0x100000, kSysHalf = 0x80000;   // Test 16: buffer di 1 MiB nella RAM
static constexpr uint32_t kSysVaH0 = 0x01100000, kSysVaH1 = 0x01180000;   // PT voci 256-511
static constexpr uint32_t kSysV = 0x01200000;               // 512 KiB di VRAM (PT2 voci 0-127)
static constexpr uint32_t kPteSys = 0xD;                    // VALID | APERTURE 2 (sistema coerente) | VOL
static constexpr uint32_t kFill = 0xDEADBEEFu;
static constexpr uint32_t semSlot(uint32_t k) { return kCmdSem + k * 0x10; }
static constexpr uint32_t slotPayload(uint32_t k) { return k ? (0xC1B50000u | k) : kHostPayload; }
static constexpr uint32_t qPat(uint32_t j) { return j * 0x9E3779B1u + 0x1C8D0000u; }
static_assert(((kSysVaH0 >> 12) & 0x1ff) == 256 && ((kSysV >> 21) & 0xff) == 9 && ((kQDst >> 21) & 0xff) == 10,
              "indici delle tabelle (ANALISI_10 §2)");

static constexpr uint32_t kRomChunk = 0x1000, kRomMax = 0x30000;
static constexpr uint8_t  kAppPreOs = 0x01, kAppDevinit = 0x04;

// descrittore di un'app PMU della VBIOS (nouveau nvbios_pmuR)
struct VSave { uint32_t base, size; uint32_t *buf; };      // area di VRAM salvata prima di un test
struct ChDiag { uint32_t pfifo, fault, ceIntr, launchErr; };

struct PmuApp {
    uint32_t init_addr_pmu, args_addr_pmu;
    uint32_t boot_addr, boot_addr_pmu, boot_size;
    uint32_t code_addr, code_addr_pmu, code_size;
    uint32_t data_addr, data_addr_pmu, data_size;
};

class PascalPost : public IOService {
    OSDeclareDefaultStructors(PascalPost)

    IOPCIDevice *fPci  = nullptr;
    IOMemoryMap *fBar0 = nullptr;
    IOMemoryMap *fBar1 = nullptr;
    IOMemoryMap *fJobMap = nullptr;                         // 0.29.0: BAR1 per i lavori, finché la sessione è aperta
    volatile uint8_t *fMmio = nullptr;
    uint32_t fBar0Len = 0;
    OSData *fRom = nullptr;

    uint32_t rd32(uint32_t off) const {
        if (!fMmio || off + 4 > fBar0Len) return 0xFFFFFFFFu;
        return *(volatile uint32_t *)(fMmio + off);
    }
    void wr32(uint32_t off, uint32_t v) {
        if (!fMmio || off + 4 > fBar0Len) return;
        *(volatile uint32_t *)(fMmio + off) = v;
    }
    void mask32(uint32_t off, uint32_t m, uint32_t v) { wr32(off, (rd32(off) & ~m) | v); }
    void put32(const char *key, uint32_t v) { setProperty(key, v, 32); }

    // lettura dalla VBIOS: oltre la fine restituisce zeri (nouveau legge parole intere anche a fine tabella)
    uint32_t romLen() const { return fRom ? fRom->getLength() : 0; }
    uint8_t rom8(uint32_t o) const { return o < romLen() ? ((const uint8_t *)fRom->getBytesNoCopy())[o] : 0; }
    uint16_t rom16(uint32_t o) const { return (uint16_t)(rom8(o) | (rom8(o + 1) << 8)); }
    uint32_t rom32(uint32_t o) const { return (uint32_t)rom16(o) | ((uint32_t)rom16(o + 2) << 16); }

    bool readVbios();
    bool findBitToken(char id, uint8_t *ver, uint16_t *size, uint16_t *ptr) const;
    bool findPmuApp(uint8_t type, PmuApp *app) const;
    bool resetPmu();
    void pmuCode(uint32_t pmu, uint32_t img, uint32_t len, bool sec);
    void pmuData(uint32_t pmu, uint32_t img, uint32_t len);
    uint32_t pmuArgs(uint32_t argp, uint32_t argi);
    void pmuExec(uint32_t init_addr);
    bool loadApp(const PmuApp &app);
    bool runDevinit();
    void runPreOs();
    void report(const char *prefix);
    void probeBar1();
    void reportBarBinds();
    void compareSample(uint32_t index, uint32_t offset, volatile const uint8_t *bar1);
    void praminWindow(uint32_t phys) {
        wr32(NV_PBUS_BAR0_WINDOW, (phys & ~(kPraminSize - 1)) >> 16);   // TARGET 0 = VRAM
        (void)rd32(NV_PBUS_BAR0_WINDOW);
    }
    uint32_t praminRd(uint32_t phys) const { return rd32(NV_PRAMIN + (phys & (kPraminSize - 1))); }
    void praminWr(uint32_t phys, uint32_t v) { wr32(NV_PRAMIN + (phys & (kPraminSize - 1)), v); }
    void writeTest(volatile uint8_t *bar1, bool cmpOk);
    void reportFifo();
    bool waitReg(uint32_t reg, uint32_t mask, bool wantSet, uint32_t timeoutUs);
    void cmdTest(volatile uint8_t *bar1, bool cmpOk);
    void ceTest(volatile uint8_t *bar1, bool cmpOk);
    void engnStatus(const char *key);
    // 0.10.0 (ANALISI_10)
    volatile uint32_t *fV = nullptr;                        // BAR1 in modo fisico: offset = indirizzo VRAM
    void vW(uint32_t a, uint32_t v) { fV[a / 4] = v; }
    uint32_t vR(uint32_t a) const { return fV[a / 4]; }
    void putK(const char *p, const char *n, uint32_t v);
    void strK(const char *p, const char *n, const char *s);
    bool vSave(VSave &s);
    bool vRestore(VSave &s);
    const char *chPrecheck(bool cmpOk);
    void ptSet(uint32_t pt, uint32_t idx, uint64_t addr, uint32_t flags);
    void chBuild();
    uint32_t pbSeg0(uint32_t at);
    uint32_t pbCopy(uint32_t at, uint32_t slot, uint32_t src, uint32_t dst, uint32_t lines);
    void gpEntry(uint32_t i, uint32_t seg, uint32_t words);
    bool chTablesOk();
    bool chStart(const char *p, bool *tlbOk);
    bool chKick(uint32_t put, uint32_t first, uint32_t last, uint32_t *waitedUs);
    uint64_t semTs(uint32_t k);
    void putSpan(const char *p, const char *name, uint32_t a, uint32_t b, uint32_t bytes);
    void chDiag(const char *p, bool started, ChDiag *d);
    bool chStop(const char *p, uint32_t savedPmc, uint32_t savedUserd);
    void qTest(volatile uint8_t *bar1, bool cmpOk);
    void sysTest(volatile uint8_t *bar1, bool cmpOk);
    void grRecon();   // 0.11.0 (ANALISI_12)
    void scrubTest(); // 0.12.0 (ANALISI_13)
    // 0.13.0 (ANALISI_14): comandi da pascalctl
    const char *fCmdFlag = nullptr;     // prova richiesta dal comando in corso
    uint32_t fCmdSeq = 0;
    IOLock *fCmdLock = nullptr;
    volatile UInt32 fClientOpen = 0;
    bool testEnabled(const char *flag) const;
public:
    IOReturn runCommand(uint32_t id, uint64_t *seqOut);
    void status(uint64_t out[5]);
    bool claimClient();
    void releaseClient();
    // 0.14.0 (ANALISI_15)
    IOReturn fwLoad(const uint8_t *data, uint32_t len, uint64_t *slotOut);
    uint64_t fwMask() const;
    IOReturn resetGpu();
    void status7(uint64_t out[7]);
    // 0.15.0 (ANALISI_16)
    IOReturn wprLoad(const uint8_t *data, uint32_t len);
    IOReturn cpOpen(uint64_t out[2]);
    IOReturn cpRun(const uint8_t *inl, IOMemoryDescriptor *imd, uint64_t len, uint8_t *outInl, IOMemoryDescriptor *omd, uint64_t resLen, uint64_t out[4]);
    IOReturn cpClose(uint64_t out[1]);
    void cpStatus(uint64_t out[4]);
    IOReturn regRead(uint32_t off, uint32_t n, uint32_t *out);   // 0.30.0: sola lettura, zone ammesse
    IOReturn regWrite(uint32_t off, uint32_t val, uint32_t *rb); // 0.40.0: scrittura MIRATA, allow-list rigida, con readback (TEST_74)
    IOReturn i2cRd16(uint32_t busreg_off, uint32_t addr7, uint32_t reg, uint32_t *out); // 0.42.0: sonda I2C INA3221 (Linux sera-63), bit-bang gf119 su registro-bus PMGR
    void setAcrCfg(uint32_t f) { fAcrCfg = f; put32("PS-acr-cfg", f); }
private:
    OSData *fWpr = nullptr;
    uint32_t fAcrCfg = 0;                                   // bit 0 nvgpu, 1 blob, 2 FB 0.17, 3 PMC, 4 FB, 5 LTC, 6 WPR in cima, 7 RAM, 8 intr
    uint32_t fAcrBase = 0x02000000;                         // 0.18.0: ombra in uso; WPR = ombra + kAcrHalf
    uint32_t fBindFinal = 0;                                 // 0.46.0: bind-stat (reg 0x0dc) FINALE dopo il poll a stato 0
    IOBufferMemoryDescriptor *fAcrRam = nullptr;            // 0.18.0: immagine dell'ACR in RAM (bit 7)
    void sW(uint32_t a, uint32_t v) { if (fAcrCfg & 0x40) praminWr(a, v); else vW(a, v); }   // finestra già su fAcrBase
    uint32_t sR(uint32_t a) const { return (fAcrCfg & 0x40) ? praminRd(a) : vR(a); }
    void acrLtcInit();
    void cpMem();                                           // 0.22.0 (ANALISI_29)
    bool cpMemOk();
    void cpReport(const char *fail, const char *stage, bool launched);
    bool fMt = false;                                       // 0.23.0 (ANALISI_30): programma a molti thread
    void mtReport(const char *fail, bool launched);
    // 0.24.0 (ANALISI_31): sessione di calcolo
    bool fOpening = false;                                  // apertura in corso (grchTest lascia il canale attivo)
    uint32_t fSession = 0;                                  // 0 chiusa, 1 aperta, 2 bloccata (serve reset)
    uint32_t fJobPut = 0, fJobSeq = 0, fJobDone = 0, fSavedUserd = 0;
    void jobMem();
    bool fHot = false;                                      // 0.25.0: sopra il limite di temperatura
    // 0.26.0 (ANALISI_32 B): canale di copia
    IOBufferMemoryDescriptor *fCxBuf = nullptr;
    IODMACommand *fCxDma = nullptr;
    uint32_t fCxPut = 0, fCxSeq = 0;
    bool fCxOn = false;
    const char *cxOpen();
    bool cxStop();
    bool cxCopy(uint32_t src, uint32_t dst, uint32_t bytes);
    int gpuTemp();                                          // gradi, -1 se il sensore non è valido
    bool jobErrors(char *t, uint32_t n);
    bool chanStop();
    void grchTest(bool cp);                                        // 0.21.0 (ANALISI_28)
    bool goldenTest();                                      // 0.20.0 (ANALISI_27)
    bool grWaitIdle();
    bool goldenMem();
    bool fecsWait(uint32_t okBit, uint32_t errBit, const char *name);
    bool fecsTest(bool acrOk);                              // 0.19.0 (ANALISI_18)
    void grUpRamoB();                                       // 0.80.0 TEST 100 (Linux sera-164): continua dal Ramo B (i) LS
    void clockGateDiag();                                   // 0.81.0 (Linux sera-166) Q-clock/Q-floorsweep: dump PRIV ring + ppc mask (SOLE LETTURE)
    const char *grInitTrace();
    const char *sec2Bootstrap(uint32_t id, const char *name, const char *domain = "fecs");  // 0.31.0: dominio chiavi
    const char *sec2BootstrapB(uint32_t id, const char *name, const char *domain,           // 0.76.0 TEST 97: code rilocate dall'INIT
                               uint32_t cmdBase, uint32_t cmdSize, uint32_t msgBase, uint32_t msgSize);
    uint32_t fecsAsk(uint32_t data, uint32_t mthd, uint32_t timeoutUs);
    IOBufferMemoryDescriptor *fFlushPage = nullptr;         // 0.17.0: pagina di flush in RAM (0x100c10)
    void acrFbInit(bool full);
    void acrDiag(const char *p);
    int fwSlot(const char *name) const;
    void wprRange(uint32_t *start, uint32_t *limit);
    void acrTest(volatile uint8_t *bar1, bool cmpOk);
    bool acrVmmBuild(const uint8_t *img, uint32_t imgLen);
    const char *acrLoadB(const uint8_t *bl, uint32_t *bindStat);
    const char *acrLoadRm(const uint8_t *bl, uint32_t *bindStat);   // 0.36.0: e2056 col modello variante-B
    void acrMicroDma(const char *p);                                // 0.50.0: TEST-beta micro-ucode (Linux sera-95)
    OSData *fFw[32] = {};
    uint32_t fResetCount = 0;
    bool fGone = false;
    void vprInfo(const char *key);
    bool vprScrubRequired();
    // 0.42.0 (Linux sera-63): I2C bit-bang in-kernel su registro-bus PMGR gf119, per la sonda INA3221 (selettore 12).
    void i2cMask(uint32_t bus, uint32_t mask, uint32_t val);
    void i2cDriveScl(uint32_t bus, int state);
    void i2cDriveSda(uint32_t bus, int state);
    int  i2cSenseScl(uint32_t bus);
    int  i2cSenseSda(uint32_t bus);
    void i2cInit(uint32_t bus);
    bool i2cRaiseScl(uint32_t bus);
    int  i2cStart(uint32_t bus);
    void i2cStop(uint32_t bus);
    int  i2cOutBit(uint32_t bus, int sda);
    int  i2cInBit(uint32_t bus);
    int  i2cPutByte(uint32_t bus, uint8_t byte);
    int  i2cGetByte(uint32_t bus, uint8_t *out, bool last);

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
};

OSDefineMetaClassAndStructors(PascalPost, IOService)

static bool bootFlag(const char *name) { int dummy = 0; return PE_parse_boot_argn(name, &dummy, sizeof dummy); }

bool PascalPost::readVbios() {
    IOACPIPlatformDevice *acpi = OSDynamicCast(IOACPIPlatformDevice, fPci->getProperty("acpi-device"));
    if (!acpi || acpi->validateObject("_ROM") != kIOReturnSuccess) { PSLOG("VBIOS: _ROM non disponibile"); return false; }
    fRom = OSData::withCapacity(kRomMax);
    if (!fRom) return false;
    for (uint32_t off = 0; off < kRomMax; off += kRomChunk) {
        OSNumber *a0 = OSNumber::withNumber(off, 32), *a1 = OSNumber::withNumber(kRomChunk, 32);
        OSObject *params[2] = { a0, a1 };
        OSObject *res = nullptr;
        IOReturn err = (a0 && a1) ? acpi->evaluateObject("_ROM", &res, params, 2) : kIOReturnNoMemory;
        OSSafeReleaseNULL(a0); OSSafeReleaseNULL(a1);
        OSData *chunk = OSDynamicCast(OSData, res);
        bool good = err == kIOReturnSuccess && chunk && chunk->getLength() == kRomChunk;
        if (good) fRom->appendBytes(chunk);
        OSSafeReleaseNULL(res);
        if (!good) { PSLOG("VBIOS: _ROM(0x%x) fallito (0x%x)", off, err); break; }
    }
    bool ok = romLen() >= 0x1000 && rom8(0) == 0x55 && rom8(1) == 0xAA;
    PSLOG("VBIOS: %u KB, firma %s", romLen() >> 10, ok ? "ok" : "assente");
    return ok;
}

bool PascalPost::findBitToken(char id, uint8_t *ver, uint16_t *size, uint16_t *ptr) const {
    const uint8_t *p = (const uint8_t *)fRom->getBytesNoCopy();
    uint32_t len = romLen();
    for (uint32_t bit = 0; bit + 12 <= len; bit++) {
        if (p[bit] != 0xFF || p[bit + 1] != 0xB8 || p[bit + 2] != 'B' || p[bit + 3] != 'I' || p[bit + 4] != 'T') continue;
        uint8_t hdr = rom8(bit + 8), tsz = rom8(bit + 9), cnt = rom8(bit + 10);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t t = bit + hdr + i * tsz;
            if (rom8(t) == (uint8_t)id) { *ver = rom8(t + 1); *size = rom16(t + 2); *ptr = rom16(t + 4); return true; }
        }
        return false;
    }
    return false;
}

// nouveau nvbios_pmuTe / pmuEe / pmuEp / pmuRm
bool PascalPost::findPmuApp(uint8_t type, PmuApp *a) const {
    uint8_t ver; uint16_t size, ptr;
    if (!findBitToken('p', &ver, &size, &ptr) || ver != 2 || size < 4) return false;
    uint32_t tab = rom32(ptr);
    if (!tab || tab + 4 > romLen()) return false;
    uint8_t hdr = rom8(tab + 1), elen = rom8(tab + 2), cnt = rom8(tab + 3);
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t e = tab + hdr + i * elen;
        if (rom8(e) != type) continue;
        uint32_t d = rom32(e + 2);
        if (d + 0x30 > romLen()) return false;
        a->init_addr_pmu = rom32(d + 0x08);
        a->args_addr_pmu = rom32(d + 0x0c);
        a->boot_addr     = d + 0x30;
        a->boot_addr_pmu = rom32(d + 0x10) + rom32(d + 0x18);
        a->boot_size     = rom32(d + 0x1c) - rom32(d + 0x18);
        a->code_addr     = a->boot_addr + a->boot_size;
        a->code_addr_pmu = a->boot_addr_pmu + a->boot_size;
        a->code_size     = rom32(d + 0x20);
        a->data_addr     = d + 0x30 + rom32(d + 0x24);
        a->data_addr_pmu = rom32(d + 0x28);
        a->data_size     = rom32(d + 0x2c);
        // controlli che nouveau non fa: niente dimensioni assurde, tutto dentro la ROM
        bool sane = a->boot_size <= 0x10000 && a->code_size <= 0x10000 && a->data_size <= 0x10000 &&
                    a->code_addr + a->code_size <= romLen() && a->data_addr + a->data_size <= romLen();
        PSLOG("app PMU 0x%02x: boot 0x%x->0x%x (%u) code 0x%x->0x%x (%u) data 0x%x->0x%x (%u) init 0x%x args 0x%x%s",
              type, a->boot_addr, a->boot_addr_pmu, a->boot_size, a->code_addr, a->code_addr_pmu, a->code_size,
              a->data_addr, a->data_addr_pmu, a->data_size, a->init_addr_pmu, a->args_addr_pmu, sane ? "" : " NON VALIDA");
        return sane;
    }
    return false;
}

// nvkm_falcon_reset per gp102_pmu_flcn: gm200_flcn_disable, poi gm200_flcn_enable
bool PascalPost::resetPmu() {
    auto resetEng = [this]() -> bool {          // gp102_flcn_reset_eng + gm200_flcn_reset_wait_mem_scrubbing
        mask32(FLCN_ENGCTL, 1, 1);
        IODelay(10);
        mask32(FLCN_ENGCTL, 1, 0);
        for (int i = 0; i < 100; i++) {         // 10 ms
            if (!(rd32(FLCN_DMACTL) & 0x6)) return true;
            IODelay(100);
        }
        PSLOG("reset PMU: scrubbing della memoria non finito (DMACTL 0x%08x)", rd32(FLCN_DMACTL));
        return false;
    };
    // disable
    mask32(FLCN_IRQDEST, 0x3, 0);
    wr32(FLCN_IRQMCLR, 0xffffffff);
    if (!resetEng()) return false;
    // enable
    if (!resetEng()) return false;
    wr32(FLCN_HWCFG_ID, rd32(NV_PMC_BOOT_0));
    return true;
}

void PascalPost::pmuCode(uint32_t pmu, uint32_t img, uint32_t len, bool sec) {
    wr32(FLCN_IMEMC, 0x01000000 | (sec ? 0x10000000 : 0) | pmu);
    uint32_t i;
    for (i = 0; i < len; i += 4) {
        if ((i & 0xff) == 0) wr32(FLCN_IMEMT, (pmu + i) >> 8);
        wr32(FLCN_IMEMD, rom32(img + i));
    }
    while (i & 0xff) { wr32(FLCN_IMEMD, 0); i += 4; }
}

void PascalPost::pmuData(uint32_t pmu, uint32_t img, uint32_t len) {
    wr32(FLCN_DMEMC, 0x01000000 | pmu);
    for (uint32_t i = 0; i < len; i += 4) wr32(FLCN_DMEMD, rom32(img + i));
}

uint32_t PascalPost::pmuArgs(uint32_t argp, uint32_t argi) {
    wr32(FLCN_DMEMC, argp);
    wr32(FLCN_DMEMC, rd32(FLCN_DMEMD) + argi);
    return rd32(FLCN_DMEMD);
}

void PascalPost::pmuExec(uint32_t init_addr) {
    wr32(FLCN_BOOTVEC, init_addr);
    wr32(FLCN_DMACTL, 0);
    wr32(FLCN_CPUCTL, 0x2);
}

bool PascalPost::loadApp(const PmuApp &a) {
    if (!resetPmu()) return false;
    pmuCode(a.boot_addr_pmu, a.boot_addr, a.boot_size, false);
    pmuCode(a.code_addr_pmu, a.code_addr, a.code_size, true);
    pmuData(a.data_addr_pmu, a.data_addr, a.data_size);
    return true;
}

// gm200_devinit_post
bool PascalPost::runDevinit() {
    uint8_t ver; uint16_t size, I;
    if (!findBitToken('I', &ver, &size, &I) || ver != 1 || size < 0x1c) {
        PSLOG("token BIT 'I' assente o non valido"); setProperty("PS-result", "BIT I non valido"); return false;
    }
    PmuApp app;
    if (!findPmuApp(kAppDevinit, &app)) { setProperty("PS-result", "app DEVINIT non trovata"); return false; }
    if (!loadApp(app)) { setProperty("PS-result", "reset PMU fallito"); return false; }

    uint32_t t1 = rom16(I + 0x14), l1 = rom16(I + 0x16), t2 = rom16(I + 0x18), l2 = rom16(I + 0x1a);
    uint32_t d1 = pmuArgs(app.args_addr_pmu + 0x08, 0x08);
    pmuData(d1, t1, l1);
    uint32_t d2 = pmuArgs(app.args_addr_pmu + 0x08, 0x10);
    pmuData(d2, t2, l2);
    PSLOG("tabelle init: 0x%x (%u B) -> DMEM 0x%x, 0x%x (%u B) -> DMEM 0x%x", t1, l1, d1, t2, l2, d2);
    put32("PS-init-table1-dmem", d1); put32("PS-init-table2-dmem", d2);

    wr32(FLCN_MAILBOX, 0x5000);
    pmuExec(app.init_addr_pmu);
    uint64_t t0 = 0, now = 0;
    clock_get_uptime(&t0);
    bool done = false;
    uint32_t mb = 0;
    for (int ms = 0; ms < 2000; ms++) {
        mb = rd32(FLCN_MAILBOX);
        if (mb & 0x2000) { done = true; break; }
        IOSleep(1);
    }
    clock_get_uptime(&now);
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(now - t0, &ns);
    PSLOG("DEVINIT %s dopo %llu ms (mailbox 0x%08x, cpuctl 0x%08x)", done ? "FINITO" : "TIMEOUT",
          (unsigned long long)(ns / 1000000), mb, rd32(FLCN_CPUCTL));
    put32("PS-devinit-ms", (uint32_t)(ns / 1000000)); put32("PS-mailbox", mb); put32("PS-cpuctl", rd32(FLCN_CPUCTL));
    setProperty("PS-result", done ? "devinit finito" : "devinit timeout");
    return done;
}

// gm200_devinit_preos: esegue PRE_OS senza aspettare il risultato
void PascalPost::runPreOs() {
    PmuApp app;
    if (!findPmuApp(kAppPreOs, &app)) { setProperty("PS-preos", "non trovata"); return; }
    if (!loadApp(app)) { setProperty("PS-preos", "reset PMU fallito"); return; }
    pmuExec(app.init_addr_pmu);
    setProperty("PS-preos", "avviata");
    PSLOG("PRE_OS avviata");
}

void PascalPost::report(const char *prefix) {
    char key[40];
    uint32_t devinit = rd32(NV_DEVINIT_STATUS), memrng = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);
    uint32_t enable = rd32(NV_PMC_ENABLE), fbpa = rd32(NV_TOP_FBPA_COUNT), totalMB = 0;
    snprintf(key, sizeof key, "PS-%s-devinit", prefix); put32(key, devinit);
    snprintf(key, sizeof key, "PS-%s-mem-range", prefix); put32(key, memrng);
    snprintf(key, sizeof key, "PS-%s-pmc-enable", prefix); put32(key, enable);
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t mb = rd32(NV_PFBPA_AMOUNT + i * NV_PFBPA_STRIDE);
        snprintf(key, sizeof key, "PS-%s-fbpa%u-amount", prefix, i); put32(key, mb);
        if (i < fbpa && mb && (mb >> 16) != 0xbadf && mb <= 16384) totalMB += mb;
    }
    snprintf(key, sizeof key, "PS-%s-vram-mb", prefix); put32(key, totalMB);
    PSLOG("[%s] DEVINIT 0x%08x MEM_RANGE 0x%08x PMC_ENABLE 0x%08x VRAM %u MB", prefix, devinit, memrng, enable, totalMB);
}

static constexpr uint32_t kSampleWords = 16;   // 64 byte per campione

static uint32_t fnv1a(const uint32_t *w, uint32_t n) {
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < n; i++)
        for (uint32_t byte = 0; byte < sizeof(uint32_t); byte++) {
            hash ^= (w[i] >> (byte * 8)) & 0xFF;
            hash *= 16777619u;
        }
    return hash;
}

// solo letture: come sono legate le BAR e se c'è una regione VPR bloccata
void PascalPost::reportBarBinds() {
    uint32_t win = rd32(NV_PBUS_BAR0_WINDOW), bar1 = rd32(NV_PBUS_BAR1_BLOCK);
    uint32_t bind = rd32(NV_PBUS_BIND_STATUS), bar2 = rd32(NV_PBUS_BAR2_BLOCK), vpr = rd32(NV_PFB_VPR_STATUS);
    put32("PS-bar0-window", win); put32("PS-bar1-block", bar1); put32("PS-bind-status", bind);
    put32("PS-bar2-block", bar2); put32("PS-vpr-status", vpr);
    setProperty("PS-bar1-mode", (bar1 & 0x80000000u) ? "virtuale" : "fisico");
    PSLOG("BAR0_WINDOW 0x%08x BAR1_BLOCK 0x%08x (%s) BIND_STATUS 0x%08x BAR2_BLOCK 0x%08x VPR 0x%08x",
          win, bar1, (bar1 & 0x80000000u) ? "virtuale" : "fisico", bind, bar2, vpr);
}

// 64 byte da BAR1[offset] e dallo stesso indirizzo fisico via PRAMIN; il chiamante gestisce 0x1700
void PascalPost::compareSample(uint32_t index, uint32_t offset, volatile const uint8_t *bar1) {
    uint32_t a[kSampleWords], b[kSampleWords];
    volatile const uint32_t *p = (volatile const uint32_t *)(bar1 + offset);
    for (uint32_t i = 0; i < kSampleWords; i++) a[i] = p[i];

    wr32(NV_PBUS_BAR0_WINDOW, (offset & ~(kPraminSize - 1)) >> 16);   // TARGET 0 = VRAM
    (void)rd32(NV_PBUS_BAR0_WINDOW);                                    // la scrittura arriva prima delle letture
    uint32_t in = offset & (kPraminSize - 1);
    for (uint32_t i = 0; i < kSampleWords; i++) b[i] = rd32(NV_PRAMIN + in + i * 4);

    bool match = true;
    for (uint32_t i = 0; i < kSampleWords; i++) if (a[i] != b[i]) match = false;
    uint32_t ha = fnv1a(a, kSampleWords), hb = fnv1a(b, kSampleWords);

    char key[48];
    snprintf(key, sizeof key, "PS-cmp-%u-offset", index); put32(key, offset);
    snprintf(key, sizeof key, "PS-cmp-%u-bar1-hash", index); put32(key, ha);
    snprintf(key, sizeof key, "PS-cmp-%u-pramin-hash", index); put32(key, hb);
    snprintf(key, sizeof key, "PS-cmp-%u-bar1-word0", index); put32(key, a[0]);
    snprintf(key, sizeof key, "PS-cmp-%u-pramin-word0", index); put32(key, b[0]);
    snprintf(key, sizeof key, "PS-cmp-%u-match", index); setProperty(key, match ? "Yes" : "No");
    PSLOG("confronto %u offset 0x%08x: BAR1 0x%08x PRAMIN 0x%08x -> %s",
          index, offset, ha, hb, match ? "UGUALI" : "diversi");
}

// hash FNV-1a di una pagina letta da BAR1, senza buffer
static uint32_t pageHash(volatile const uint32_t *p) {
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < kWrWords; i++) {
        uint32_t w = p[i];
        for (uint32_t byte = 0; byte < 4; byte++) { hash ^= (w >> (byte * 8)) & 0xFF; hash *= 16777619u; }
    }
    return hash;
}

static uint32_t patternA(uint32_t i) { return 0xA5000000u | (i * 4); }   // dipende dall'indirizzo

// ANALISI_06 §4-§6. Il chiamante rimette a posto la finestra 0x1700 dopo.
void PascalPost::writeTest(volatile uint8_t *bar1, bool cmpOk) {
    if (!testEnabled("-ppostwr")) { if (!fCmdFlag) setProperty("PS-wr-enabled", "No"); return; }
    setProperty("PS-wr-enabled", "Yes");
    put32("PS-wr-target", kWrTarget);

    // §4 controlli preliminari
    uint32_t memrng = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);
    uint64_t vram = (uint64_t)((memrng >> 4) & 0x3f) << ((memrng & 0xf) + 20);
    const char *fail = nullptr;
    if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) fail = "POST non fatto";
    else if (vram != (4ULL << 30) || (memrng & 0x40000000u)) fail = "VRAM diversa da 4 GiB";
    else if (rd32(NV_PBUS_BAR1_BLOCK) & 0x80000000u) fail = "BAR1 non in modo fisico";
    else if (rd32(NV_PBUS_BIND_STATUS) != 0) fail = "bind BAR in corso";
    else if (!cmpOk) fail = "confronto BAR1/PRAMIN non 6/6";
    if (fail) { setProperty("PS-wr-precheck", fail); setProperty("PS-wr-result", "non eseguito"); PSLOG("scrittura: %s", fail); return; }

    uint32_t *saved = (uint32_t *)IOMalloc(kWrPage), *check = (uint32_t *)IOMalloc(kWrPage);
    if (!saved || !check) {
        if (saved) IOFree(saved, kWrPage);
        if (check) IOFree(check, kWrPage);
        setProperty("PS-wr-precheck", "memoria"); setProperty("PS-wr-result", "non eseguito");
        return;
    }
    volatile uint32_t *page = (volatile uint32_t *)(bar1 + kWrTarget);
    volatile const uint32_t *before = (volatile const uint32_t *)(bar1 + kWrTarget - kWrPage);
    volatile const uint32_t *after  = (volatile const uint32_t *)(bar1 + kWrTarget + kWrPage);

    // la pagina deve essere stabile e uguale nei due canali; si salvano gli hash dei vicini
    for (uint32_t i = 0; i < kWrWords; i++) saved[i] = page[i];
    for (uint32_t i = 0; i < kWrWords; i++) check[i] = page[i];
    praminWindow(kWrTarget);
    bool stable = true, sameChannels = true;
    for (uint32_t i = 0; i < kWrWords; i++) {
        if (saved[i] != check[i]) stable = false;
        if (saved[i] != praminRd(kWrTarget + i * 4)) sameChannels = false;
    }
    uint32_t hBefore0 = pageHash(before), hAfter0 = pageHash(after);
    if (!stable || !sameChannels) {
        setProperty("PS-wr-precheck", !stable ? "pagina instabile" : "pagina diversa tra BAR1 e PRAMIN");
        setProperty("PS-wr-result", "non eseguito");
        IOFree(saved, kWrPage); IOFree(check, kWrPage);
        return;
    }
    setProperty("PS-wr-precheck", "ok");

    uint32_t firstError = kNoError;
    auto note = [&firstError](uint32_t i) { if (firstError == kNoError) firstError = i * 4; };

    // §5.2-3 motivo A via BAR1, riletto da BAR1 e PRAMIN
    for (uint32_t i = 0; i < kWrWords; i++) page[i] = patternA(i);
    OSSynchronizeIO();
    (void)page[kWrWords - 1];                 // le scritture PCIe sono "posted": la lettura le fa arrivare
    uint32_t aBar1 = 0, aPramin = 0;
    for (uint32_t i = 0; i < kWrWords; i++) if (page[i] != patternA(i)) { aBar1++; note(i); }
    for (uint32_t i = 0; i < kWrWords; i++) if (praminRd(kWrTarget + i * 4) != patternA(i)) { aPramin++; note(i); }

    // §5.4-5 motivo ~A via PRAMIN, riletto da PRAMIN e BAR1
    for (uint32_t i = 0; i < kWrWords; i++) praminWr(kWrTarget + i * 4, ~patternA(i));
    OSSynchronizeIO();
    (void)praminRd(kWrTarget + kWrPage - 4);
    uint32_t bPramin = 0, bBar1 = 0;
    for (uint32_t i = 0; i < kWrWords; i++) if (praminRd(kWrTarget + i * 4) != ~patternA(i)) { bPramin++; note(i); }
    for (uint32_t i = 0; i < kWrWords; i++) if (page[i] != ~patternA(i)) { bBar1++; note(i); }

    // §5.6-7 ripristino dell'originale via BAR1, verificato nei due canali
    for (uint32_t i = 0; i < kWrWords; i++) page[i] = saved[i];
    OSSynchronizeIO();
    (void)page[kWrWords - 1];
    bool restoreOk = true;
    for (uint32_t i = 0; i < kWrWords; i++)
        if (page[i] != saved[i] || praminRd(kWrTarget + i * 4) != saved[i]) restoreOk = false;

    // §5.8 i vicini non devono essere cambiati
    bool neighborsOk = pageHash(before) == hBefore0 && pageHash(after) == hAfter0;

    put32("PS-wr-a-bar1-errors", aBar1); put32("PS-wr-a-pramin-errors", aPramin);
    put32("PS-wr-b-pramin-errors", bPramin); put32("PS-wr-b-bar1-errors", bBar1);
    put32("PS-wr-first-error-offset", firstError);
    setProperty("PS-wr-restore-ok", restoreOk ? "Yes" : "No");
    setProperty("PS-wr-neighbors-ok", neighborsOk ? "Yes" : "No");
    bool ok = !aBar1 && !aPramin && !bPramin && !bBar1 && restoreOk && neighborsOk;
    setProperty("PS-wr-result", ok ? "scrittura e ripristino ok" : "errori");
    PSLOG("scrittura 0x%08x: A bar1 %u pramin %u, ~A pramin %u bar1 %u, ripristino %s, vicini %s -> %s",
          kWrTarget, aBar1, aPramin, bPramin, bBar1, restoreOk ? "ok" : "NO", neighborsOk ? "ok" : "NO",
          ok ? "OK" : "ERRORI");
    IOFree(saved, kWrPage); IOFree(check, kWrPage);
}

// Solo letture (ANALISI_07 §6). I registri sono pubblicati in un ordine fisso: la tabella kFifoRegs qui
// sotto è anche la chiave per decodificare "PS-fifo-regs" (una parola a 32 bit per registro).
static const uint32_t kFifoRegs[] = {
    0x000200, 0x000204,                                         // PMC_ENABLE, enable PBDMA
    0x002004, 0x002254, 0x002270, 0x002274,                     // PBDMA presenti?, USERD BAR1, runlist base/submit
    0x002280, 0x002284, 0x002288, 0x00228c, 0x002290, 0x002294, // stato delle runlist 0-2 (base, info)
    0x002298, 0x00229c, 0x0022a0, 0x0022a4, 0x0022a8, 0x0022ac, // runlist 3-5
    0x002390, 0x002394, 0x002398, 0x00239c,                     // PBDMA -> runlist
    0x002100, 0x002140, 0x002a04, 0x002630, 0x002634,           // intr, intr_en, ?, block runlist, preempt
    0x800000, 0x800004, 0x800008, 0x80000c, 0x800010, 0x800014, 0x800018, 0x80001c,  // PCCSR canali 0-3
    0x800020, 0x800024, 0x800028, 0x80002c, 0x800030, 0x800034, 0x800038, 0x80003c,  // PCCSR canali 4-7
};

void PascalPost::reportFifo() {
    static constexpr uint32_t kPtop = 0x022700, kPtopWords = 64;
    uint32_t ptop[kPtopWords];
    uint32_t used = 0;
    for (uint32_t i = 0; i < kPtopWords; i++) { ptop[i] = rd32(kPtop + i * 4); if (ptop[i]) used++; }
    OSData *d = OSData::withBytes(ptop, sizeof ptop);
    if (d) { setProperty("PS-ptop", d); d->release(); }
    put32("PS-ptop-nonzero", used);

    constexpr uint32_t n = sizeof(kFifoRegs) / sizeof(kFifoRegs[0]);
    uint32_t vals[n];
    for (uint32_t i = 0; i < n; i++) vals[i] = rd32(kFifoRegs[i]);
    OSData *f = OSData::withBytes(vals, sizeof vals);
    if (f) { setProperty("PS-fifo-regs", f); f->release(); }
    put32("PS-fifo-regs-count", n);
    PSLOG("PTOP: %u voci non nulle; FIFO: %u registri letti (PMC_ENABLE 0x%08x, 0x204 0x%08x)",
          used, n, vals[0], vals[1]);
}

// attende che (reg & mask) sia diverso da zero (wantSet) o zero (!wantSet), con passo di 10 us
bool PascalPost::waitReg(uint32_t reg, uint32_t mask, bool wantSet, uint32_t timeoutUs) {
    for (uint32_t t = 0; t <= timeoutUs; t += 10) {
        bool set = (rd32(reg) & mask) != 0;
        if (set == wantSet) return true;
        IODelay(10);
    }
    return false;
}

// ANALISI_08 §3-§5. Il chiamante rimette a posto la finestra 0x1700 dopo.
void PascalPost::cmdTest(volatile uint8_t *bar1, bool cmpOk) {
    if (!testEnabled("-ppostcmd")) { if (!fCmdFlag) setProperty("PS-cmd-enabled", "No"); return; }
    setProperty("PS-cmd-enabled", "Yes");
    volatile uint32_t *m = (volatile uint32_t *)bar1;      // BAR1 in modo fisico: offset = indirizzo VRAM
    auto W = [m](uint32_t a, uint32_t v) { m[a / 4] = v; };
    auto R = [m](uint32_t a) -> uint32_t { return m[a / 4]; };

    // §4.1 controlli preliminari: se uno fallisce non si scrive niente
    uint32_t memrng = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);
    uint64_t vram = (uint64_t)((memrng >> 4) & 0x3f) << ((memrng & 0xf) + 20);
    const char *fail = nullptr;
    if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) fail = "POST non fatto";
    else if (vram != (4ULL << 30)) fail = "VRAM diversa da 4 GiB";
    else if (rd32(NV_PBUS_BAR1_BLOCK) & 0x80000000u) fail = "BAR1 non in modo fisico";
    else if (!cmpOk) fail = "confronto BAR1/PRAMIN non 6/6";
    else if (rd32(NV_PCCSR_INST + kCmdChid * 8) || rd32(NV_PCCSR_CTRL + kCmdChid * 8)) fail = "canale 0 già in uso";
    else if (rd32(NV_PFIFO_RL_BASE) != 0) fail = "runlist già caricata";
    else if (!((rd32(NV_PFIFO_RUNQ_MAP + kCmdPbdma * 4) >> kCmdRunl) & 1)) fail = "PBDMA 2 non serve la runlist 5";
    else if (rd32(NV_PFIFO_RUNQ_STAT + kCmdPbdma * 4) & 0xe000) fail = "PBDMA 2 occupata";
    else if (rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8) & 0x00100000) fail = "aggiornamento runlist in corso";
    else if (rd32(NV_PFIFO_USERD_BAR1) != 0) fail = "USERD BAR1 già impostato";
    else if (rd32(NV_PFIFO_RL_BLOCK) & (1u << kCmdRunl)) fail = "runlist 5 bloccata";
    if (fail) { setProperty("PS-cmd-precheck", fail); setProperty("PS-cmd-result", "non eseguito"); PSLOG("comando: %s", fail); return; }

    uint32_t *saved = (uint32_t *)IOMalloc(kCmdSize);
    if (!saved) { setProperty("PS-cmd-precheck", "memoria"); setProperty("PS-cmd-result", "non eseguito"); return; }
    setProperty("PS-cmd-precheck", "ok");
    for (uint32_t i = 0; i < kCmdSize / 4; i++) saved[i] = R(kCmdBase + i * 4);

    // §3 strutture in VRAM, scritte via BAR1
    for (uint32_t a = kCmdBase; a < kCmdBase + kCmdSize; a += 4) W(a, 0);
    W(kCmdPd3, gp100Pde(kCmdPd2));
    W(kCmdPd2, gp100Pde(kCmdPd1));
    W(kCmdPd1, gp100Pde(kCmdPd0));
    W(kCmdPd0 + ((kCmdBase >> 21) & 0xff) * 16 + 8, gp100Pde(kCmdPt));   // byte 8-15: tabella da 4 KiB
    for (uint32_t i = 0; i < kCmdPages; i++) W(kCmdPt + ((kCmdBase >> 12) & 0x1ff) * 8 + i * 8, gp100Pte(kCmdBase + i * 0x1000));
    W(kCmdInst + 0x200, kCmdPd3 | (1u << 10) | (1u << 11));   // VER2, pagine grandi da 64 KiB, VRAM
    W(kCmdInst + 0x208, 0xffffffffu);
    W(kCmdInst + 0x20c, 0x0001ffffu);
    static const struct { uint32_t off, val; } ramfc[] = {     // gk104_chan_ramfc_write
        { 0x08, kCmdUserd }, { 0x0c, 0 }, { 0x10, 0x0000face }, { 0x30, 0xfffff902 },
        { 0x48, kCmdGpfifo }, { 0x4c, 9u << 16 }, { 0x84, 0x20400000 }, { 0x94, 0x30000fff },
        { 0x9c, 0x00000100 }, { 0xac, 0x0000001f }, { 0xb8, 0xf8000000 }, { 0xe4, 0 },
        { 0xe8, kCmdChid }, { 0xf8, 0x10003080 }, { 0xfc, 0x10000010 },
    };
    for (const auto &r : ramfc) W(kCmdInst + r.off, r.val);
    // pushbuffer: SEMAPHOREA..D (clc06f.h), RELEASE a 4 byte
    W(kCmdPb + 0x00, 0x20000000u | (4u << 16) | (0x10 >> 2));
    W(kCmdPb + 0x04, 0);
    W(kCmdPb + 0x08, kCmdSem);
    W(kCmdPb + 0x0c, kCmdPayload);
    W(kCmdPb + 0x10, 0x2u | (1u << 24));
    W(kCmdGpfifo + 0x0, kCmdPb);
    W(kCmdGpfifo + 0x4, 5u << 10);
    // runlist: intestazione TSG (gk110_runl_insert_cgrp) e canale (gp100_runl_insert_chan, runq 0)
    W(kCmdRl + 0x0, (1u << 26) | (128u << 18) | (3u << 14) | 0x2000u | kCmdTsg);
    W(kCmdRl + 0x4, 0);
    W(kCmdRl + 0x8, kCmdChid);
    W(kCmdRl + 0xc, kCmdInst >> 12);
    OSSynchronizeIO();
    (void)R(kCmdRl + 0xc);

    // le strutture devono essere identiche viste da PRAMIN (stessa finestra da 1 MiB)
    praminWindow(kCmdBase);
    bool tablesOk = true;
    for (uint32_t a = kCmdBase; a < kCmdBase + kCmdSize; a += 4) if (praminRd(a) != R(a)) { tablesOk = false; break; }
    setProperty("PS-cmd-tables-ok", tablesOk ? "Yes" : "No");

    bool runlistOk = false, kicked = false, done = false, tlbOk = false;
    uint32_t gpGet = 0, sem = 0, waitedUs = 0;
    uint32_t savedUserd = rd32(NV_PFIFO_USERD_BAR1);
    uint32_t savedPmc = rd32(NV_PMC_ENABLE);
    put32("PS-cmd-pmc-before", savedPmc);
    if (tablesOk) {
        // accende LCE2 (nvkm_mc_enable: bit di PMC_ENABLE dall'indice di reset PTOP) e rilegge
        mask32(NV_PMC_ENABLE, kCmdEngnPmc, kCmdEngnPmc);
        put32("PS-cmd-pmc-after", rd32(NV_PMC_ENABLE));
        IODelay(20);
        // §4.3 invalidazione TLB (gp100_vmm_invalidate_pdb + gf100_vmm_invalidate)
        tlbOk = waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);     // "free flush slots" diverso da zero
        wr32(NV_MMU_INV_PDB, (kCmdPd3 >> 12) << 4);
        wr32(NV_MMU_INV_PDB_HI, 0);
        wr32(NV_MMU_INV_TRIGGER, 0x80000001);
        tlbOk = waitReg(NV_MMU_CTRL, 0x00008000, true, 2000) && tlbOk;
        // §4.4-6 USERD, PBDMA 2 (interrupt lasciati spenti), bind e start del canale
        wr32(NV_PFIFO_USERD_BAR1, 0x10000000u | (kCmdUserd >> 12));
        mask32(NV_PPBDMA_13C + kCmdPbdma * 0x2000, 0x10000100, 0);
        wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);
        wr32(NV_PCCSR_INST + kCmdChid * 8, 0x80000000u | (kCmdInst >> 12));
        mask32(NV_PCCSR_CTRL + kCmdChid * 8, 0x400, 0x400);
        // §4.7 runlist
        wr32(NV_PFIFO_RL_BASE, kCmdRl >> 12);
        wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 2);
        runlistOk = waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000);
        // §4.8-9 kick: GP_PUT = 1 nella USERD via BAR1, poi attesa di GP_GET e del semaphore
        if (runlistOk) {
            W(kCmdUserd + 0x8c, 1);
            OSSynchronizeIO();
            (void)R(kCmdUserd + 0x8c);
            kicked = true;
            for (waitedUs = 0; waitedUs <= 100000; waitedUs += 10) {
                gpGet = R(kCmdUserd + 0x88);
                sem = R(kCmdSem);
                if (gpGet == 1 && sem == kCmdPayload) { done = true; break; }
                IODelay(10);
            }
        }
    }

    // diagnosi, letta prima dello smontaggio
    put32("PS-cmd-pfifo-intr", rd32(NV_PFIFO_INTR));
    put32("PS-cmd-pbdma-intr", rd32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000));
    put32("PS-cmd-engine-status", rd32(NV_PFIFO_ENGN_STAT + kCmdEngn * 8));
    put32("PS-cmd-runlist-info", rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8));
    put32("PS-cmd-pbdma-status", rd32(NV_PFIFO_RUNQ_STAT + kCmdPbdma * 4));
    put32("PS-cmd-pccsr-ctrl", rd32(NV_PCCSR_CTRL + kCmdChid * 8));
    put32("PS-cmd-mmu-ctrl", rd32(NV_MMU_CTRL));
    put32("PS-cmd-runlist-block", rd32(NV_PFIFO_RL_BLOCK));
    put32("PS-cmd-gp-get", gpGet);
    put32("PS-cmd-semaphore", sem);
    put32("PS-cmd-waited-us", waitedUs);
    setProperty("PS-cmd-tlb-ok", tlbOk ? "Yes" : "No");
    setProperty("PS-cmd-runlist-ok", runlistOk ? "Yes" : "No");
    setProperty("PS-cmd-kicked", kicked ? "Yes" : "No");

    // §4.10 smontaggio, comunque sia andata
    bool teardownOk = true;
    if (tablesOk) {
        mask32(NV_PCCSR_CTRL + kCmdChid * 8, 0x800, 0x800);
        wr32(NV_PFIFO_PREEMPT, 0x01000000u | kCmdTsg);
        teardownOk = waitReg(NV_PFIFO_PREEMPT, 0x00100000, false, 100000) && teardownOk;
        wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 0);
        teardownOk = waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000) && teardownOk;
        wr32(NV_PCCSR_INST + kCmdChid * 8, 0);
        wr32(NV_PFIFO_RL_BASE, 0);
        wr32(NV_PFIFO_USERD_BAR1, savedUserd);
        wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);   // pulisce eventuali interrupt pendenti
        teardownOk = teardownOk && rd32(NV_PCCSR_INST + kCmdChid * 8) == 0;
        // LCE2 torna com'era (spento se lo era prima del test)
        mask32(NV_PMC_ENABLE, kCmdEngnPmc, savedPmc & kCmdEngnPmc);
        put32("PS-cmd-pmc-restored", rd32(NV_PMC_ENABLE));
        teardownOk = teardownOk && rd32(NV_PMC_ENABLE) == savedPmc;
    }
    for (uint32_t i = 0; i < kCmdSize / 4; i++) W(kCmdBase + i * 4, saved[i]);
    OSSynchronizeIO();
    bool restoreOk = true;
    for (uint32_t i = 0; i < kCmdSize / 4; i++) if (R(kCmdBase + i * 4) != saved[i]) { restoreOk = false; break; }
    IOFree(saved, kCmdSize);

    setProperty("PS-cmd-teardown-ok", teardownOk ? "Yes" : "No");
    setProperty("PS-cmd-restore-ok", restoreOk ? "Yes" : "No");
    const char *result = done ? "comando eseguito" :
                         !tablesOk ? "strutture non coerenti" :
                         !runlistOk ? "runlist non accettata" :
                         gpGet == 0 ? "GP_GET fermo (kick non visto?)" : "GP_GET avanzato ma semaphore assente";
    setProperty("PS-cmd-result", result);
    PSLOG("comando: %s (GP_GET %u, semaphore 0x%08x, %u us; smontaggio %s, ripristino %s)",
          result, gpGet, sem, waitedUs, teardownOk ? "ok" : "NO", restoreOk ? "ok" : "NO");
}

void PascalPost::engnStatus(const char *key) {
    char buf[kEngnCount * 11 + 1];
    uint32_t pos = 0;
    for (uint32_t n = 0; n < kEngnCount && pos < sizeof buf; n++)
        pos += (uint32_t)snprintf(buf + pos, sizeof buf - pos, "%s%08x", n ? " " : "", rd32(NV_PFIFO_ENGN_STAT + n * 8));
    setProperty(key, buf);
}

// ANALISI_09 §2-§5: copia di una pagina di VRAM con il copy engine LCE2. Il canale è quello del Test 13
// (cmdTest), qui ricostruito per intero: cmdTest resta invariato. Il chiamante rimette a posto 0x1700.
void PascalPost::ceTest(volatile uint8_t *bar1, bool cmpOk) {
    if (!testEnabled("-ppostce")) { if (!fCmdFlag) setProperty("PS-ce-enabled", "No"); return; }
    setProperty("PS-ce-enabled", "Yes");
    volatile uint32_t *m = (volatile uint32_t *)bar1;      // BAR1 in modo fisico: offset = indirizzo VRAM
    auto W = [m](uint32_t a, uint32_t v) { m[a / 4] = v; };
    auto R = [m](uint32_t a) -> uint32_t { return m[a / 4]; };

    // §4.1 controlli preliminari: se uno fallisce non si scrive niente
    uint32_t memrng = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);
    uint64_t vram = (uint64_t)((memrng >> 4) & 0x3f) << ((memrng & 0xf) + 20);
    const char *fail = nullptr;
    if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) fail = "POST non fatto";
    else if (vram != (4ULL << 30)) fail = "VRAM diversa da 4 GiB";
    else if (rd32(NV_PBUS_BAR1_BLOCK) & 0x80000000u) fail = "BAR1 non in modo fisico";
    else if (!cmpOk) fail = "confronto BAR1/PRAMIN non 6/6";
    else if (rd32(NV_PCCSR_INST + kCmdChid * 8) || rd32(NV_PCCSR_CTRL + kCmdChid * 8)) fail = "canale 0 già in uso";
    else if (rd32(NV_PFIFO_RL_BASE) != 0) fail = "runlist già caricata";
    else if (!((rd32(NV_PFIFO_RUNQ_MAP + kCmdPbdma * 4) >> kCmdRunl) & 1)) fail = "PBDMA 2 non serve la runlist 5";
    else if (rd32(NV_PFIFO_RUNQ_STAT + kCmdPbdma * 4) & 0xe000) fail = "PBDMA 2 occupata";
    else if (rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8) & 0x00100000) fail = "aggiornamento runlist in corso";
    else if (rd32(NV_PFIFO_USERD_BAR1) != 0) fail = "USERD BAR1 già impostato";
    else if (rd32(NV_PFIFO_RL_BLOCK) & (1u << kCmdRunl)) fail = "runlist 5 bloccata";
    else if (rd32(NV_PFIFO_INTR) != 0) fail = "interrupt PFIFO pendenti";
    else if (rd32(NV_PFIFO_MMU_FAULT_ID) != 0) fail = "fault MMU pendente";
    else if (rd32(NV_PMC_ENABLE) & kCmdEngnPmc) fail = "LCE2 già acceso";
    if (fail) { setProperty("PS-ce-precheck", fail); setProperty("PS-ce-result", "non eseguito"); PSLOG("copia CE: %s", fail); return; }

    uint32_t *saved = (uint32_t *)IOMalloc(kCeSize);
    if (!saved) { setProperty("PS-ce-precheck", "memoria"); setProperty("PS-ce-result", "non eseguito"); return; }
    setProperty("PS-ce-precheck", "ok");
    for (uint32_t i = 0; i < kCeSize / 4; i++) saved[i] = R(kCmdBase + i * 4);

    // §2 strutture in VRAM, scritte via BAR1 (come cmdTest, ma 13 pagine mappate)
    for (uint32_t a = kCmdBase; a < kCmdBase + kCeSize; a += 4) W(a, 0);
    W(kCmdPd3, gp100Pde(kCmdPd2));
    W(kCmdPd2, gp100Pde(kCmdPd1));
    W(kCmdPd1, gp100Pde(kCmdPd0));
    W(kCmdPd0 + ((kCmdBase >> 21) & 0xff) * 16 + 8, gp100Pde(kCmdPt));   // byte 8-15: tabella da 4 KiB
    for (uint32_t i = 0; i < kCePages; i++) W(kCmdPt + ((kCmdBase >> 12) & 0x1ff) * 8 + i * 8, gp100Pte(kCmdBase + i * 0x1000));
    W(kCmdInst + 0x200, kCmdPd3 | (1u << 10) | (1u << 11));   // VER2, pagine grandi da 64 KiB, VRAM
    W(kCmdInst + 0x208, 0xffffffffu);
    W(kCmdInst + 0x20c, 0x0001ffffu);
    static const struct { uint32_t off, val; } ramfc[] = {     // gk104_chan_ramfc_write
        { 0x08, kCmdUserd }, { 0x0c, 0 }, { 0x10, 0x0000face }, { 0x30, 0xfffff902 },
        { 0x48, kCmdGpfifo }, { 0x4c, 9u << 16 }, { 0x84, 0x20400000 }, { 0x94, 0x30000fff },
        { 0x9c, 0x00000100 }, { 0xac, 0x0000001f }, { 0xb8, 0xf8000000 }, { 0xe4, 0 },
        { 0xe8, kCmdChid }, { 0xf8, 0x10003080 }, { 0xfc, 0x10000010 },
    };
    for (const auto &r : ramfc) W(kCmdInst + r.off, r.val);
    // §3 pushbuffer, 22 parole
    const uint32_t pb[] = {
        pbHdr(0, 0x010, 4), 0, kCeSemHost, kCmdPayload, 0x2u | (1u << 24),   // host: SEMAPHOREA..D, release 4 byte
        pbHdr(kCeSubc, 0x000, 1), kCeClass,                                  // SET_OBJECT
        pbHdr(kCeSubc, 0x240, 3), 0, kCeSemCe, kCePayload,                   // SET_SEMAPHORE_A/B/PAYLOAD
        pbHdr(kCeSubc, 0x400, 8), 0, kCeSrc, 0, kCeDst,                      // OFFSET_IN/OUT alto, basso
            0x1000, 0x1000, 0x1000, 1,                                       // PITCH_IN/OUT, LINE_LENGTH_IN, LINE_COUNT
        pbHdr(kCeSubc, 0x300, 1), kCeLaunch,                                 // LAUNCH_DMA
    };
    constexpr uint32_t pbWords = sizeof pb / sizeof pb[0];
    static_assert(pbWords == 22, "pushbuffer di 22 parole");
    for (uint32_t i = 0; i < pbWords; i++) W(kCmdPb + i * 4, pb[i]);
    W(kCmdGpfifo + 0x0, kCmdPb);
    W(kCmdGpfifo + 0x4, pbWords << 10);
    // runlist: intestazione TSG e canale, come cmdTest
    W(kCmdRl + 0x0, (1u << 26) | (128u << 18) | (3u << 14) | 0x2000u | kCmdTsg);
    W(kCmdRl + 0x4, 0);
    W(kCmdRl + 0x8, kCmdChid);
    W(kCmdRl + 0xc, kCmdInst >> 12);
    // sorgente con contenuto noto, destinazione con un valore diverso
    for (uint32_t i = 0; i < kCeWords; i++) { W(kCeSrc + i * 4, 0x1C8D0000u | i); W(kCeDst + i * 4, kCeDstFill); }
    OSSynchronizeIO();
    (void)R(kCeDst + 0xffc);

    // tutte le 13 pagine identiche viste da PRAMIN (stessa finestra da 1 MiB)
    praminWindow(kCmdBase);
    bool tablesOk = true;
    for (uint32_t a = kCmdBase; a < kCmdBase + kCeSize; a += 4) if (praminRd(a) != R(a)) { tablesOk = false; break; }
    setProperty("PS-ce-tables-ok", tablesOk ? "Yes" : "No");

    bool runlistOk = false, kicked = false, done = false, tlbOk = false;
    uint32_t gpGet = 0, semHost = 0, semCe = 0, waitedUs = 0;
    uint32_t savedUserd = rd32(NV_PFIFO_USERD_BAR1);
    uint32_t savedPmc = rd32(NV_PMC_ENABLE);
    put32("PS-ce-pmc-before", savedPmc);
    if (tablesOk) {
        // §4.3 come il Test 13: LCE2 acceso, TLB, USERD, PBDMA 2, bind e start, runlist 5
        mask32(NV_PMC_ENABLE, kCmdEngnPmc, kCmdEngnPmc);
        put32("PS-ce-pmc-after", rd32(NV_PMC_ENABLE));
        IODelay(20);
        tlbOk = waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
        wr32(NV_MMU_INV_PDB, (kCmdPd3 >> 12) << 4);
        wr32(NV_MMU_INV_PDB_HI, 0);
        wr32(NV_MMU_INV_TRIGGER, 0x80000001);
        tlbOk = waitReg(NV_MMU_CTRL, 0x00008000, true, 2000) && tlbOk;
        wr32(NV_PFIFO_USERD_BAR1, 0x10000000u | (kCmdUserd >> 12));
        mask32(NV_PPBDMA_13C + kCmdPbdma * 0x2000, 0x10000100, 0);
        wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);
        wr32(NV_PCCSR_INST + kCmdChid * 8, 0x80000000u | (kCmdInst >> 12));
        mask32(NV_PCCSR_CTRL + kCmdChid * 8, 0x400, 0x400);
        wr32(NV_PFIFO_RL_BASE, kCmdRl >> 12);
        wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 2);
        runlistOk = waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000);
        engnStatus("PS-ce-engn-before");
        // §4.5-6 kick e attesa dei due semaphore
        if (runlistOk) {
            W(kCmdUserd + 0x8c, 1);
            OSSynchronizeIO();
            (void)R(kCmdUserd + 0x8c);
            kicked = true;
            for (waitedUs = 0; waitedUs <= 100000; waitedUs += 10) {
                gpGet = R(kCmdUserd + 0x88);
                semHost = R(kCeSemHost);
                semCe = R(kCeSemCe);
                if (gpGet == 1 && semHost == kCmdPayload && semCe == kCePayload) { done = true; break; }
                IODelay(10);
            }
        }
    }

    // §4.7 diagnosi, letta prima dello smontaggio (LCE2 ancora acceso)
    uint32_t pfifoIntr = rd32(NV_PFIFO_INTR), faultId = rd32(NV_PFIFO_MMU_FAULT_ID);
    uint32_t ceIntr = 0, launchErr = 0;
    put32("PS-ce-pfifo-intr", pfifoIntr);
    put32("PS-ce-pbdma-intr", rd32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000));
    put32("PS-ce-runlist-info", rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8));
    put32("PS-ce-pbdma-status", rd32(NV_PFIFO_RUNQ_STAT + kCmdPbdma * 4));
    put32("PS-ce-pccsr-ctrl", rd32(NV_PCCSR_CTRL + kCmdChid * 8));
    put32("PS-ce-runlist-block", rd32(NV_PFIFO_RL_BLOCK));
    if (tablesOk) {
        engnStatus("PS-ce-engn-after");
        ceIntr = rd32(NV_CE_INTR + kCeRegBase);
        launchErr = rd32(NV_CE_LAUNCHERR + kCeRegBase);
        put32("PS-ce-intr", ceIntr);
        put32("PS-ce-intr-mask", rd32(NV_CE_INTR_MASK + kCeRegBase));
        put32("PS-ce-launcherr", launchErr);
    }
    put32("PS-ce-mmu-fault", faultId);
    bool ceFault = (faultId >> kCeFaultUnit) & 1;
    if (faultId) {
        uint32_t unit = ceFault ? kCeFaultUnit : (uint32_t)__builtin_ctz(faultId);
        uint32_t fb = NV_PFIFO_FAULT_INFO + unit * 0x10;
        char info[96];
        snprintf(info, sizeof info, "unita %u inst 0x%08x va 0x%08x:%08x tipo 0x%08x",
                 unit, rd32(fb), rd32(fb + 8), rd32(fb + 4), rd32(fb + 0xc));
        setProperty("PS-ce-fault-info", info);
    }
    put32("PS-ce-gp-get", gpGet);
    put32("PS-ce-sem-host", semHost);
    put32("PS-ce-sem-ce", semCe);
    put32("PS-ce-waited-us", waitedUs);
    setProperty("PS-ce-tlb-ok", tlbOk ? "Yes" : "No");
    setProperty("PS-ce-runlist-ok", runlistOk ? "Yes" : "No");
    setProperty("PS-ce-kicked", kicked ? "Yes" : "No");

    // §4.8 confronto: destinazione = sorgente, sorgente intatta
    uint32_t match = 0, firstBad = kNoError, badValue = 0;
    bool srcIntact = true;
    for (uint32_t i = 0; i < kCeWords; i++) {
        uint32_t want = 0x1C8D0000u | i, got = R(kCeDst + i * 4);
        if (got == want) match++;
        else if (firstBad == kNoError) { firstBad = i; badValue = got; }
        if (R(kCeSrc + i * 4) != want) srcIntact = false;
    }
    put32("PS-ce-match-words", match);
    put32("PS-ce-first-bad", firstBad);
    put32("PS-ce-bad-value", badValue);
    setProperty("PS-ce-src-intact", srcIntact ? "Yes" : "No");

    // §4.9-10 smontaggio, comunque sia andata (come cmdTest), e pulizia dei soli bit accesi dal test
    bool teardownOk = true;
    if (tablesOk) {
        mask32(NV_PCCSR_CTRL + kCmdChid * 8, 0x800, 0x800);
        wr32(NV_PFIFO_PREEMPT, 0x01000000u | kCmdTsg);
        teardownOk = waitReg(NV_PFIFO_PREEMPT, 0x00100000, false, 100000) && teardownOk;
        wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 0);
        teardownOk = waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000) && teardownOk;
        wr32(NV_PCCSR_INST + kCmdChid * 8, 0);
        wr32(NV_PFIFO_RL_BASE, 0);
        wr32(NV_PFIFO_USERD_BAR1, savedUserd);
        wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);
        teardownOk = teardownOk && rd32(NV_PCCSR_INST + kCmdChid * 8) == 0;
        uint32_t ci = rd32(NV_CE_INTR + kCeRegBase) & 0x7;   // blockpipe, nonblockpipe, launcherr
        if (ci) wr32(NV_CE_INTR + kCeRegBase, ci);
        mask32(NV_PMC_ENABLE, kCmdEngnPmc, savedPmc & kCmdEngnPmc);   // LCE2 di nuovo in reset
        put32("PS-ce-pmc-restored", rd32(NV_PMC_ENABLE));
        teardownOk = teardownOk && rd32(NV_PMC_ENABLE) == savedPmc;
        // prima del test erano 0 (controlli preliminari): si cancellano scrivendo 1
        uint32_t f = rd32(NV_PFIFO_MMU_FAULT_ID); if (f) wr32(NV_PFIFO_MMU_FAULT_ID, f);
        uint32_t p = rd32(NV_PFIFO_INTR);         if (p) wr32(NV_PFIFO_INTR, p);
        put32("PS-ce-pfifo-intr-after", rd32(NV_PFIFO_INTR));
        put32("PS-ce-mmu-fault-after", rd32(NV_PFIFO_MMU_FAULT_ID));
    }
    for (uint32_t i = 0; i < kCeSize / 4; i++) W(kCmdBase + i * 4, saved[i]);
    OSSynchronizeIO();
    bool restoreOk = true;
    for (uint32_t i = 0; i < kCeSize / 4; i++) if (R(kCmdBase + i * 4) != saved[i]) { restoreOk = false; break; }
    IOFree(saved, kCeSize);

    setProperty("PS-ce-teardown-ok", teardownOk ? "Yes" : "No");
    setProperty("PS-ce-restore-ok", restoreOk ? "Yes" : "No");
    const char *result =
        !tablesOk ? "strutture non coerenti" :
        !runlistOk ? "runlist non accettata" :
        semHost != kCmdPayload ? "canale fermo" :
        ceFault ? "fault MMU" :
        (ceIntr & 0x4) || (launchErr & 0xf) ? "errore di lancio" :
        semCe != kCePayload ? "copy engine non ha risposto" :
        (match != kCeWords || !srcIntact) ? "copia incompleta" :
        done ? "copia eseguita" : "esito incerto";
    setProperty("PS-ce-result", result);
    PSLOG("copia CE: %s (GP_GET %u, sem host 0x%08x, sem CE 0x%08x, %u us, %u/%u parole; smontaggio %s, ripristino %s)",
          result, gpGet, semHost, semCe, waitedUs, match, kCeWords, teardownOk ? "ok" : "NO", restoreOk ? "ok" : "NO");
}

// ===== 0.10.0: funzioni comuni ai Test 15 e 16 (ANALISI_10). Stessa sequenza di ceTest, divisa in passi. =====

static uint64_t nowNs() { uint64_t t, ns; clock_get_uptime(&t); absolutetime_to_nanoseconds(t, &ns); return ns; }

void PascalPost::putK(const char *p, const char *n, uint32_t v) {
    char k[64]; snprintf(k, sizeof k, "PS-%s-%s", p, n); setProperty(k, v, 32);
}
void PascalPost::strK(const char *p, const char *n, const char *s) {
    char k[64]; snprintf(k, sizeof k, "PS-%s-%s", p, n); setProperty(k, s);
}

bool PascalPost::vSave(VSave &s) {
    s.buf = (uint32_t *)IOMalloc(s.size);
    if (!s.buf) return false;
    for (uint32_t i = 0; i < s.size / 4; i++) s.buf[i] = vR(s.base + i * 4);
    return true;
}
bool PascalPost::vRestore(VSave &s) {
    if (!s.buf) return true;
    for (uint32_t i = 0; i < s.size / 4; i++) vW(s.base + i * 4, s.buf[i]);
    OSSynchronizeIO();
    bool ok = true;
    for (uint32_t i = 0; i < s.size / 4; i++) if (vR(s.base + i * 4) != s.buf[i]) { ok = false; break; }
    IOFree(s.buf, s.size);
    s.buf = nullptr;
    return ok;
}

// stessi controlli di ceTest: se uno fallisce non si scrive niente
const char *PascalPost::chPrecheck(bool cmpOk) {
    uint32_t memrng = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);
    uint64_t vram = (uint64_t)((memrng >> 4) & 0x3f) << ((memrng & 0xf) + 20);
    if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) return "POST non fatto";
    if (vram != (4ULL << 30)) return "VRAM diversa da 4 GiB";
    if (rd32(NV_PBUS_BAR1_BLOCK) & 0x80000000u) return "BAR1 non in modo fisico";
    if (!cmpOk) return "confronto BAR1/PRAMIN non 6/6";
    if (rd32(NV_PCCSR_INST + kCmdChid * 8) || rd32(NV_PCCSR_CTRL + kCmdChid * 8)) return "canale 0 già in uso";
    if (rd32(NV_PFIFO_RL_BASE) != 0) return "runlist già caricata";
    if (!((rd32(NV_PFIFO_RUNQ_MAP + kCmdPbdma * 4) >> kCmdRunl) & 1)) return "PBDMA 2 non serve la runlist 5";
    if (rd32(NV_PFIFO_RUNQ_STAT + kCmdPbdma * 4) & 0xe000) return "PBDMA 2 occupata";
    if (rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8) & 0x00100000) return "aggiornamento runlist in corso";
    if (rd32(NV_PFIFO_USERD_BAR1) != 0) return "USERD BAR1 già impostato";
    if (rd32(NV_PFIFO_RL_BLOCK) & (1u << kCmdRunl)) return "runlist 5 bloccata";
    if (rd32(NV_PFIFO_INTR) != 0) return "interrupt PFIFO pendenti";
    if (rd32(NV_PFIFO_MMU_FAULT_ID) != 0) return "fault MMU pendente";
    if (rd32(NV_PMC_ENABLE) & kCmdEngnPmc) return "LCE2 già acceso";
    return nullptr;
}

// una voce da 8 byte di una tabella delle pagine da 4 KiB
void PascalPost::ptSet(uint32_t pt, uint32_t idx, uint64_t addr, uint32_t flags) {
    uint64_t pte = (addr >> 4) | flags;
    vW(pt + idx * 8, (uint32_t)pte);
    vW(pt + idx * 8 + 4, (uint32_t)(pte >> 32));
}

// §2: azzera le 15 pagine, tabelle (PD0[8..10] -> PT, PT2, PT3), mappa identica delle strutture,
// blocco istanza/RAMFC e runlist come cmdTest. Le aree dati le mappa il chiamante.
void PascalPost::chBuild() {
    for (uint32_t a = kCmdBase; a < kCmdBase + kChSize; a += 4) vW(a, 0);
    vW(kCmdPd3, gp100Pde(kCmdPd2));
    vW(kCmdPd2, gp100Pde(kCmdPd1));
    vW(kCmdPd1, gp100Pde(kCmdPd0));
    vW(kCmdPd0 + 8 * 16 + 8, gp100Pde(kCmdPt));      // byte 8-15: tabella da 4 KiB
    vW(kCmdPd0 + 9 * 16 + 8, gp100Pde(kChPt2));
    vW(kCmdPd0 + 10 * 16 + 8, gp100Pde(kChPt3));
    for (uint32_t i = 0; i < kChPages; i++) ptSet(kCmdPt, i, kCmdBase + i * 0x1000, 1);
    vW(kCmdInst + 0x200, kCmdPd3 | (1u << 10) | (1u << 11));
    vW(kCmdInst + 0x208, 0xffffffffu);
    vW(kCmdInst + 0x20c, 0x0001ffffu);
    static const struct { uint32_t off, val; } ramfc[] = {     // gk104_chan_ramfc_write
        { 0x08, kCmdUserd }, { 0x0c, 0 }, { 0x10, 0x0000face }, { 0x30, 0xfffff902 },
        { 0x48, kCmdGpfifo }, { 0x4c, 9u << 16 }, { 0x84, 0x20400000 }, { 0x94, 0x30000fff },
        { 0x9c, 0x00000100 }, { 0xac, 0x0000001f }, { 0xb8, 0xf8000000 }, { 0xe4, 0 },
        { 0xe8, kCmdChid }, { 0xf8, 0x10003080 }, { 0xfc, 0x10000010 },
    };
    for (const auto &r : ramfc) vW(kCmdInst + r.off, r.val);
    vW(kCmdRl + 0x0, (1u << 26) | (128u << 18) | (3u << 14) | 0x2000u | kCmdTsg);
    vW(kCmdRl + 0x4, 0);
    vW(kCmdRl + 0x8, kCmdChid);
    vW(kCmdRl + 0xc, kCmdInst >> 12);
}

// segmento 0: semaphore dell'host da 16 byte (slot 0, con timestamp) e SET_OBJECT sul sottocanale 4
uint32_t PascalPost::pbSeg0(uint32_t at) {
    const uint32_t w[] = { pbHdr(0, 0x010, 4), 0, semSlot(0), kHostPayload, 0x2u /* RELEASE, 16 byte */,
                           pbHdr(kCeSubc, 0x000, 1), kCeClass };
    for (uint32_t i = 0; i < 7; i++) vW(at + i * 4, w[i]);
    return 7;
}
// una copia del copy engine, a righe da 4 KiB, con semaphore a quattro parole sullo slot indicato
uint32_t PascalPost::pbCopy(uint32_t at, uint32_t slot, uint32_t src, uint32_t dst, uint32_t lines) {
    const uint32_t w[] = { pbHdr(kCeSubc, 0x240, 3), 0, semSlot(slot), slotPayload(slot),
                           pbHdr(kCeSubc, 0x400, 8), 0, src, 0, dst, 0x1000, 0x1000, 0x1000, lines,
                           pbHdr(kCeSubc, 0x300, 1), kChLaunch4 };
    for (uint32_t i = 0; i < 15; i++) vW(at + i * 4, w[i]);
    return 15;
}
void PascalPost::gpEntry(uint32_t i, uint32_t seg, uint32_t words) {
    vW(kCmdGpfifo + i * 8, seg);
    vW(kCmdGpfifo + i * 8 + 4, words << 10);
}

// le 15 pagine di strutture identiche viste da PRAMIN
bool PascalPost::chTablesOk() {
    praminWindow(kCmdBase);
    for (uint32_t a = kCmdBase; a < kCmdBase + kChSize; a += 4) if (praminRd(a) != vR(a)) return false;
    return true;
}

// §4.3 di ANALISI_09: LCE2 acceso, TLB, USERD, PBDMA 2, bind e start del canale, runlist 5
bool PascalPost::chStart(const char *p, bool *tlbOk) {
    mask32(NV_PMC_ENABLE, kCmdEngnPmc, kCmdEngnPmc);
    putK(p, "pmc-after", rd32(NV_PMC_ENABLE));
    IODelay(20);
    bool t = waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
    wr32(NV_MMU_INV_PDB, (kCmdPd3 >> 12) << 4);
    wr32(NV_MMU_INV_PDB_HI, 0);
    wr32(NV_MMU_INV_TRIGGER, 0x80000001);
    *tlbOk = waitReg(NV_MMU_CTRL, 0x00008000, true, 2000) && t;
    wr32(NV_PFIFO_USERD_BAR1, 0x10000000u | (kCmdUserd >> 12));
    mask32(NV_PPBDMA_13C + kCmdPbdma * 0x2000, 0x10000100, 0);
    wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);
    wr32(NV_PCCSR_INST + kCmdChid * 8, 0x80000000u | (kCmdInst >> 12));
    mask32(NV_PCCSR_CTRL + kCmdChid * 8, 0x400, 0x400);
    wr32(NV_PFIFO_RL_BASE, kCmdRl >> 12);
    wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 2);
    return waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000);
}

// kick: GP_PUT = put via BAR1, poi attesa (max 100 ms) di GP_GET = put e degli slot [first, last]
bool PascalPost::chKick(uint32_t put, uint32_t first, uint32_t last, uint32_t *waitedUs) {
    vW(kCmdUserd + 0x8c, put);
    OSSynchronizeIO();
    (void)vR(kCmdUserd + 0x8c);
    for (uint32_t t = 0; t <= 100000; t += 10) {
        bool ok = vR(kCmdUserd + 0x88) == put;
        for (uint32_t k = first; ok && k <= last; k++) ok = vR(semSlot(k)) == slotPayload(k);
        if (ok) { *waitedUs = t; return true; }
        IODelay(10);
    }
    *waitedUs = 100000;
    return false;
}

uint64_t PascalPost::semTs(uint32_t k) { return (uint64_t)vR(semSlot(k) + 8) | ((uint64_t)vR(semSlot(k) + 12) << 32); }

// tempo tra due slot in ns (0 se mancano) e velocità corrispondente in MB/s (10^6 byte/s)
void PascalPost::putSpan(const char *p, const char *name, uint32_t a, uint32_t b, uint32_t bytes) {
    uint64_t ta = semTs(a), tb = semTs(b);
    uint32_t ns = (vR(semSlot(a)) == slotPayload(a) && vR(semSlot(b)) == slotPayload(b) && tb > ta)
                  ? (uint32_t)((tb - ta) > 0xffffffffull ? 0xffffffffu : (tb - ta)) : 0;
    char n[48];
    snprintf(n, sizeof n, "%s-ns", name); putK(p, n, ns);
    snprintf(n, sizeof n, "%s-mbs", name); putK(p, n, ns ? (uint32_t)((uint64_t)bytes * 1000ull / ns) : 0);
}

// diagnosi letta prima dello smontaggio (LCE2 ancora acceso). Restituisce i bit utili per l'esito.
void PascalPost::chDiag(const char *p, bool started, ChDiag *d) {
    d->pfifo = rd32(NV_PFIFO_INTR);
    d->fault = rd32(NV_PFIFO_MMU_FAULT_ID);
    putK(p, "pfifo-intr", d->pfifo);
    putK(p, "pbdma-intr", rd32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000));
    putK(p, "runlist-info", rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8));
    putK(p, "pbdma-status", rd32(NV_PFIFO_RUNQ_STAT + kCmdPbdma * 4));
    putK(p, "pccsr-ctrl", rd32(NV_PCCSR_CTRL + kCmdChid * 8));
    putK(p, "gp-get", vR(kCmdUserd + 0x88));
    if (started) {
        char k[48]; snprintf(k, sizeof k, "PS-%s-engn-after", p); engnStatus(k);
        d->ceIntr = rd32(NV_CE_INTR + kCeRegBase);
        d->launchErr = rd32(NV_CE_LAUNCHERR + kCeRegBase);
        putK(p, "ce-intr", d->ceIntr);
        putK(p, "ce-launcherr", d->launchErr);
    }
    putK(p, "mmu-fault", d->fault);
    if (d->fault) {
        uint32_t unit = ((d->fault >> kCeFaultUnit) & 1) ? kCeFaultUnit : (uint32_t)__builtin_ctz(d->fault);
        uint32_t fb = NV_PFIFO_FAULT_INFO + unit * 0x10;
        char info[96];
        snprintf(info, sizeof info, "unita %u inst 0x%08x va 0x%08x:%08x tipo 0x%08x",
                 unit, rd32(fb), rd32(fb + 8), rd32(fb + 4), rd32(fb + 0xc));
        strK(p, "fault-info", info);
    }
    char sl[kChSlots * 9 + 1]; uint32_t pos = 0;
    for (uint32_t k = 0; k < kChSlots; k++)
        pos += (uint32_t)snprintf(sl + pos, sizeof sl - pos, "%s%08x", k ? " " : "", vR(semSlot(k)));
    strK(p, "slots", sl);
}

// smontaggio come ceTest, comunque sia andata; pulisce solo i bit che il test può aver acceso
bool PascalPost::chStop(const char *p, uint32_t savedPmc, uint32_t savedUserd) {
    bool ok = true;
    mask32(NV_PCCSR_CTRL + kCmdChid * 8, 0x800, 0x800);
    wr32(NV_PFIFO_PREEMPT, 0x01000000u | kCmdTsg);
    ok = waitReg(NV_PFIFO_PREEMPT, 0x00100000, false, 100000) && ok;
    wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 0);
    ok = waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000) && ok;
    wr32(NV_PCCSR_INST + kCmdChid * 8, 0);
    wr32(NV_PFIFO_RL_BASE, 0);
    wr32(NV_PFIFO_USERD_BAR1, savedUserd);
    wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);
    ok = ok && rd32(NV_PCCSR_INST + kCmdChid * 8) == 0;
    uint32_t ci = rd32(NV_CE_INTR + kCeRegBase) & 0x7;
    if (ci) wr32(NV_CE_INTR + kCeRegBase, ci);
    mask32(NV_PMC_ENABLE, kCmdEngnPmc, savedPmc & kCmdEngnPmc);
    putK(p, "pmc-restored", rd32(NV_PMC_ENABLE));
    ok = ok && rd32(NV_PMC_ENABLE) == savedPmc;
    uint32_t f = rd32(NV_PFIFO_MMU_FAULT_ID); if (f) wr32(NV_PFIFO_MMU_FAULT_ID, f);
    uint32_t i = rd32(NV_PFIFO_INTR);         if (i) wr32(NV_PFIFO_INTR, i);
    putK(p, "pfifo-intr-after", rd32(NV_PFIFO_INTR));
    putK(p, "mmu-fault-after", rd32(NV_PFIFO_MMU_FAULT_ID));
    return ok;
}

static const char *chResult(bool tablesOk, bool runlistOk, bool hostOk, const ChDiag &d, bool ceOk, bool dataOk) {
    return !tablesOk ? "strutture non coerenti" :
           !runlistOk ? "runlist non accettata" :
           !hostOk ? "canale fermo" :
           d.fault ? "fault MMU" :
           ((d.ceIntr & 0x4) || (d.launchErr & 0xf)) ? "errore di lancio" :
           !ceOk ? "copy engine non ha finito" :
           !dataOk ? "dati diversi" : nullptr;
}

// ===== Test 15 (ANALISI_10 §3): coda di 5 voci GPFIFO, kick in due tempi, 4 copie da 512 KiB =====
void PascalPost::qTest(volatile uint8_t *bar1, bool cmpOk) {
    const char *P = "q";
    if (!testEnabled("-ppostq")) { if (!fCmdFlag) setProperty("PS-q-enabled", "No"); return; }
    setProperty("PS-q-enabled", "Yes");
    fV = (volatile uint32_t *)bar1;
    const char *fail = chPrecheck(cmpOk);
    VSave sCh = { kCmdBase, kChSize, nullptr }, sData = { kQSrc, 2 * kQBytes, nullptr };   // sorgente + destinazione contigue
    uint64_t t0 = nowNs();
    if (!fail && !(vSave(sCh) && vSave(sData))) fail = "memoria";
    if (fail) {
        if (sCh.buf) IOFree(sCh.buf, sCh.size);
        if (sData.buf) IOFree(sData.buf, sData.size);
        strK(P, "precheck", fail); strK(P, "result", "non eseguito"); PSLOG("coda: %s", fail);
        return;
    }
    putK(P, "io-save-ms", (uint32_t)((nowNs() - t0) / 1000000));
    strK(P, "precheck", "ok");

    chBuild();
    for (uint32_t i = 0; i < 512; i++) { ptSet(kChPt2, i, kQSrc + i * 0x1000, 1); ptSet(kChPt3, i, kQDst + i * 0x1000, 1); }
    uint32_t w = pbSeg0(kCmdPb);
    gpEntry(0, kCmdPb, w);
    for (uint32_t i = 1; i <= kQCopies; i++) {
        uint32_t seg = kCmdPb + 0x100 * i, off = (i - 1) * kQChunk;
        gpEntry(i, seg, pbCopy(seg, i, kQSrc + off, kQDst + off, kQChunk / 0x1000));
    }
    for (uint32_t j = 0; j < kQBytes / 4; j++) { vW(kQSrc + j * 4, qPat(j)); vW(kQDst + j * 4, kFill); }
    OSSynchronizeIO();
    (void)vR(kQDst + kQBytes - 4);
    bool tablesOk = chTablesOk();
    strK(P, "tables-ok", tablesOk ? "Yes" : "No");

    bool runlistOk = false, tlbOk = false, k1 = false, k2 = false;
    uint32_t w1 = 0, w2 = 0;
    uint32_t savedUserd = rd32(NV_PFIFO_USERD_BAR1), savedPmc = rd32(NV_PMC_ENABLE);
    putK(P, "pmc-before", savedPmc);
    if (tablesOk) {
        runlistOk = chStart(P, &tlbOk);
        if (runlistOk) k1 = chKick(3, 0, 2, &w1);            // voci 0-2: avvio + copie 1 e 2
        if (k1) k2 = chKick(5, 3, 4, &w2);                    // voci 3-4: copie 3 e 4
    }
    strK(P, "tlb-ok", tlbOk ? "Yes" : "No");
    strK(P, "runlist-ok", runlistOk ? "Yes" : "No");
    strK(P, "kick1-ok", k1 ? "Yes" : "No");
    strK(P, "kick2-ok", k2 ? "Yes" : "No");
    putK(P, "kick1-us", w1); putK(P, "kick2-us", w2);
    ChDiag d = {};
    chDiag(P, tablesOk, &d);
    bool hostOk = vR(semSlot(0)) == kHostPayload;       // prima del ripristino della VRAM
    putSpan(P, "copy1", 0, 1, kQChunk);    // con l'avvio del copy engine
    putSpan(P, "copy2", 1, 2, kQChunk);    // copia consecutiva nella coda
    putSpan(P, "copy4", 3, 4, kQChunk);    // copia consecutiva dopo il secondo kick

    t0 = nowNs();
    uint32_t match = 0, firstBad = kNoError, badValue = 0;
    bool srcIntact = true;
    for (uint32_t j = 0; j < kQBytes / 4; j++) {
        uint32_t got = vR(kQDst + j * 4);
        if (got == qPat(j)) match++; else if (firstBad == kNoError) { firstBad = j; badValue = got; }
        if (srcIntact && vR(kQSrc + j * 4) != qPat(j)) srcIntact = false;
    }
    putK(P, "io-verify-ms", (uint32_t)((nowNs() - t0) / 1000000));
    putK(P, "match-words", match); putK(P, "first-bad", firstBad); putK(P, "bad-value", badValue);
    strK(P, "src-intact", srcIntact ? "Yes" : "No");

    bool teardownOk = tablesOk ? chStop(P, savedPmc, savedUserd) : true;
    bool restoreOk = vRestore(sData);
    restoreOk = vRestore(sCh) && restoreOk;
    strK(P, "teardown-ok", teardownOk ? "Yes" : "No");
    strK(P, "restore-ok", restoreOk ? "Yes" : "No");
    const char *r = chResult(tablesOk, runlistOk, hostOk, d, k1 && k2, match == kQBytes / 4 && srcIntact);
    strK(P, "result", r ? r : "coda eseguita");
    PSLOG("coda: %s (kick %s/%s, %u/%u parole; smontaggio %s, ripristino %s)", r ? r : "coda eseguita",
          k1 ? "ok" : "NO", k2 ? "ok" : "NO", match, kQBytes / 4, teardownOk ? "ok" : "NO", restoreOk ? "ok" : "NO");
}

// ===== Test 16 (ANALISI_10 §4): RAM del Mac -> VRAM -> RAM del Mac, 512 KiB per verso =====
void PascalPost::sysTest(volatile uint8_t *bar1, bool cmpOk) {
    const char *P = "sys";
    if (!testEnabled("-ppostsys")) { if (!fCmdFlag) setProperty("PS-sys-enabled", "No"); return; }
    setProperty("PS-sys-enabled", "Yes");
    fV = (volatile uint32_t *)bar1;
    const char *fail = chPrecheck(cmpOk);
    if (!fail && !(fPci->configRead16(kIOPCIConfigCommand) & 0x4)) fail = "bus master spento";

    // buffer di 1 MiB nella RAM, contiguo e sotto i 4 GiB; indirizzo per la GPU da IODMACommand
    IOBufferMemoryDescriptor *hb = nullptr;
    IODMACommand *dma = nullptr;
    uint64_t bus = 0;
    if (!fail) {
        hb = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
                 kIODirectionInOut | kIOMemoryPhysicallyContiguous, kSysBuf, 0x00000000FFFFF000ULL);
        if (!hb || hb->prepare() != kIOReturnSuccess) { fail = "buffer RAM"; OSSafeReleaseNULL(hb); }
    }
    if (!fail) {
        dma = IODMACommand::withSpecification(kIODMACommandOutputHost64, 32, 0, IODMACommand::kMapped, 0, 4096);
        IODMACommand::Segment64 seg = {};
        UInt32 n = 1; UInt64 off = 0;
        if (!dma || dma->setMemoryDescriptor(hb) != kIOReturnSuccess ||
            dma->genIOVMSegments(&off, &seg, &n) != kIOReturnSuccess) fail = "IODMACommand";
        else if (n != 1 || seg.fLength != kSysBuf || (seg.fIOVMAddr & 0xfff) || seg.fIOVMAddr + kSysBuf > (1ULL << 32))
            fail = "buffer non contiguo";
        else bus = seg.fIOVMAddr;
    }
    VSave sCh = { kCmdBase, kChSize, nullptr }, sV = { kSysV, kSysHalf, nullptr };
    if (!fail && !(vSave(sCh) && vSave(sV))) fail = "memoria";
    if (fail) {
        if (sCh.buf) IOFree(sCh.buf, sCh.size);
        if (sV.buf) IOFree(sV.buf, sV.size);
        if (dma) { dma->clearMemoryDescriptor(); dma->release(); }
        if (hb) { hb->complete(); hb->release(); }
        strK(P, "precheck", fail); strK(P, "result", "non eseguito"); PSLOG("RAM<->VRAM: %s", fail);
        return;
    }
    strK(P, "precheck", "ok");
    putK(P, "bus-addr", (uint32_t)bus);
    volatile uint32_t *h = (volatile uint32_t *)hb->getBytesNoCopy();
    const uint32_t half = kSysHalf / 4;
    for (uint32_t j = 0; j < half; j++) { h[j] = qPat(j); h[half + j] = kFill; }

    chBuild();
    for (uint32_t k = 0; k < kSysBuf / 0x1000; k++) ptSet(kCmdPt, 256 + k, bus + (uint64_t)k * 0x1000, kPteSys);
    for (uint32_t i = 0; i < kSysHalf / 0x1000; i++) ptSet(kChPt2, i, kSysV + i * 0x1000, 1);
    for (uint32_t j = 0; j < half; j++) vW(kSysV + j * 4, kFill);
    uint32_t w = pbSeg0(kCmdPb);
    gpEntry(0, kCmdPb, w);
    gpEntry(1, kCmdPb + 0x100, pbCopy(kCmdPb + 0x100, 1, kSysVaH0, kSysV, kSysHalf / 0x1000));   // RAM -> VRAM
    gpEntry(2, kCmdPb + 0x200, pbCopy(kCmdPb + 0x200, 2, kSysV, kSysVaH1, kSysHalf / 0x1000));   // VRAM -> RAM
    OSSynchronizeIO();
    (void)vR(kSysV + kSysHalf - 4);
    bool tablesOk = chTablesOk();
    // la prima PTE di sistema riletta da PRAMIN deve puntare al nostro buffer
    bool pteOk = praminRd(kCmdPt + 256 * 8) == (uint32_t)((bus >> 4) | kPteSys) && praminRd(kCmdPt + 256 * 8 + 4) == 0;
    tablesOk = tablesOk && pteOk;
    strK(P, "tables-ok", tablesOk ? "Yes" : "No");

    bool runlistOk = false, tlbOk = false, k1 = false;
    uint32_t w1 = 0;
    uint32_t savedUserd = rd32(NV_PFIFO_USERD_BAR1), savedPmc = rd32(NV_PMC_ENABLE);
    putK(P, "pmc-before", savedPmc);
    if (tablesOk) {
        runlistOk = chStart(P, &tlbOk);
        if (runlistOk) k1 = chKick(3, 0, 2, &w1);
    }
    strK(P, "tlb-ok", tlbOk ? "Yes" : "No");
    strK(P, "runlist-ok", runlistOk ? "Yes" : "No");
    strK(P, "kick-ok", k1 ? "Yes" : "No");
    putK(P, "kick-us", w1);
    ChDiag d = {};
    chDiag(P, tablesOk, &d);
    putSpan(P, "to-vram", 0, 1, kSysHalf);     // con l'avvio del copy engine
    putSpan(P, "to-ram", 1, 2, kSysHalf);
    bool hostOk = vR(semSlot(0)) == kHostPayload;

    uint32_t vMatch = 0, hMatch = 0, firstBad = kNoError;
    bool h0Intact = true;
    for (uint32_t j = 0; j < half; j++) {
        if (vR(kSysV + j * 4) == qPat(j)) vMatch++; else if (firstBad == kNoError) firstBad = j;
        if (h[half + j] == qPat(j)) hMatch++;
        if (h[j] != qPat(j)) h0Intact = false;
    }
    putK(P, "vram-match-words", vMatch); putK(P, "ram-match-words", hMatch); putK(P, "first-bad", firstBad);
    strK(P, "src-intact", h0Intact ? "Yes" : "No");

    bool teardownOk = tablesOk ? chStop(P, savedPmc, savedUserd) : true;
    bool restoreOk = vRestore(sV);
    restoreOk = vRestore(sCh) && restoreOk;
    dma->clearMemoryDescriptor(); dma->release();
    hb->complete(); hb->release();                   // il buffer si libera solo a canale smontato
    strK(P, "teardown-ok", teardownOk ? "Yes" : "No");
    strK(P, "restore-ok", restoreOk ? "Yes" : "No");
    const char *r = chResult(tablesOk, runlistOk, hostOk, d, k1, vMatch == half && hMatch == half && h0Intact);
    strK(P, "result", r ? r : "copie eseguite");
    PSLOG("RAM<->VRAM: %s (VRAM %u/%u, RAM %u/%u; smontaggio %s, ripristino %s)", r ? r : "copie eseguite",
          vMatch, half, hMatch, half, teardownOk ? "ok" : "NO", restoreOk ? "ok" : "NO");
}

// ===== Test 17 (ANALISI_12): ricognizione di SEC2 e del GR, senza firmware =====
// Scritture: bit 12 (GR) e 14 (SEC2) di PMC_ENABLE, rimessi com'erano; selettore d'indice di 0x100cd0/0x100cd4,
// rimesso com'era. Tutto il resto sono letture.
static constexpr uint32_t kGrPmc   = 1u << 12;     // PTOP (Test 11): GR reset 12
static constexpr uint32_t kSec2Pmc = 1u << 14;     // PTOP (Test 11): SEC2 reset 14
static constexpr uint32_t NV_SEC2  = 0x087000, NV_FECS = 0x409000, NV_GPCCS = 0x41a000;
static constexpr uint32_t NV_PFB_VPR_INFO = 0x100cd0, NV_PFB_WPR_INFO = 0x100cd4;

void PascalPost::grRecon() {
    const char *P = "gr";
    if (!testEnabled("-ppostgr")) { if (!fCmdFlag) setProperty("PS-gr-enabled", "No"); return; }
    setProperty("PS-gr-enabled", "Yes");
    const char *fail = nullptr;
    uint32_t pmc = rd32(NV_PMC_ENABLE);
    if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) fail = "POST non fatto";
    else if (pmc & (kGrPmc | kSec2Pmc)) fail = "GR o SEC2 già accesi";
    else if (rd32(NV_PFIFO_INTR) != 0) fail = "interrupt PFIFO pendenti";
    if (fail) { strK(P, "precheck", fail); strK(P, "result", "non eseguito"); PSLOG("ricognizione GR: %s", fail); return; }
    strK(P, "precheck", "ok");
    putK(P, "pmc-before", pmc);

    // §2.2 accensione di GR e SEC2
    mask32(NV_PMC_ENABLE, kGrPmc | kSec2Pmc, kGrPmc | kSec2Pmc);
    (void)rd32(NV_PMC_ENABLE);
    IODelay(20);
    putK(P, "pmc-after", rd32(NV_PMC_ENABLE));

    // §1.1 firma: registro di debug di SEC2 (gm200_flcn_fw_signature, gp102_sec2_flcn.debug = 0x408)
    uint32_t dbg = rd32(NV_SEC2 + 0x408);
    putK(P, "sec2-debug", dbg);
    strK(P, "signature", (dbg & 0xfff00000u) == 0xbad00000u ? "illeggibile" : (dbg & 0x00100000) ? "debug" : "produzione");

    // §1.2 stato dei falcon
    static const struct { const char *name; uint32_t base; } fl[] = {
        { "SEC2", NV_SEC2 }, { "FECS", NV_FECS }, { "GPCCS", NV_GPCCS }, { "PMU", PMU },
    };
    static const uint32_t regs[] = { 0x100, 0x108, 0x12c, 0x240, 0x040, 0x044 };   // CPUCTL HWCFG HWCFG1 SCTL MBOX0 MBOX1
    char buf[400]; uint32_t pos = 0;
    for (const auto &f : fl) {
        pos += (uint32_t)snprintf(buf + pos, sizeof buf - pos, "%s%s", pos ? " | " : "", f.name);
        for (uint32_t r : regs) pos += (uint32_t)snprintf(buf + pos, sizeof buf - pos, " %08x", rd32(f.base + r));
        if (pos >= sizeof buf) break;
    }
    strK(P, "falcons", buf);
    // dimensioni IMEM/DMEM (HWCFG: bit 8:0 e 17:9, blocchi da 256 byte), come nouveau nvkm_falcon_oneinit
    pos = 0;
    for (const auto &f : fl) {
        uint32_t h = rd32(f.base + 0x108);
        pos += (uint32_t)snprintf(buf + pos, sizeof buf - pos, "%s%s imem %u dmem %u", pos ? ", " : "", f.name,
                                  (h & 0x1ff) << 8, ((h >> 9) & 0x1ff) << 8);
    }
    strK(P, "falcon-mem", buf);

    // §1.3 code di SEC2 (gp102_sec2_flcn: cmdq 0xa00/0xa04, msgq 0xa30/0xa34)
    snprintf(buf, sizeof buf, "cmdq %08x %08x msgq %08x %08x", rd32(NV_SEC2 + 0xa00), rd32(NV_SEC2 + 0xa04),
             rd32(NV_SEC2 + 0xa30), rd32(NV_SEC2 + 0xa34));
    strK(P, "sec2-queues", buf);

    // §1.4 topologia (gf100_gr_oneinit: 0x409604, GPC_UNIT(i, 0x2608))
    uint32_t r604 = rd32(0x409604);
    putK(P, "409604", r604);
    putK(P, "gpc-nr", r604 & 0x1f);
    putK(P, "rop-nr", (r604 >> 16) & 0x1f);
    snprintf(buf, sizeof buf, "%08x %08x", rd32(0x500000 + 0x2608), rd32(0x508000 + 0x2608));
    strK(P, "tpc", buf);

    // §1.5 VPR e WPR: selettore d'indice nei bit bassi, rimesso com'era alla fine
    uint32_t vprSaved = rd32(NV_PFB_VPR_INFO), wprSaved = rd32(NV_PFB_WPR_INFO);
    wr32(NV_PFB_VPR_INFO, 0x2);                                // gp102_fb_vpr_scrub_required
    bool scrub = (rd32(NV_PFB_VPR_INFO) & 0x10) != 0;
    strK(P, "vpr-scrub", scrub ? "Yes" : "No");
    char v[120], w[120]; uint32_t pv = 0, pw = 0;
    for (uint32_t i = 0; i < 4; i++) {
        wr32(NV_PFB_VPR_INFO, i); pv += (uint32_t)snprintf(v + pv, sizeof v - pv, "%s%08x", i ? " " : "", rd32(NV_PFB_VPR_INFO));
        wr32(NV_PFB_WPR_INFO, i); pw += (uint32_t)snprintf(w + pw, sizeof w - pw, "%s%08x", i ? " " : "", rd32(NV_PFB_WPR_INFO));
    }
    wr32(NV_PFB_VPR_INFO, vprSaved);
    wr32(NV_PFB_WPR_INFO, wprSaved);
    strK(P, "vpr-info", v);
    strK(P, "wpr-info", w);
    putK(P, "vpr-wpr-restored-ok", rd32(NV_PFB_VPR_INFO) == vprSaved && rd32(NV_PFB_WPR_INFO) == wprSaved);

    // §2.5 GR e SEC2 di nuovo in reset
    mask32(NV_PMC_ENABLE, kGrPmc | kSec2Pmc, pmc & (kGrPmc | kSec2Pmc));
    uint32_t after = rd32(NV_PMC_ENABLE);
    putK(P, "pmc-restored", after);
    const char *r = after != pmc ? "PMC_ENABLE non ripristinato" : "ricognizione eseguita";
    strK(P, "result", r);
    PSLOG("ricognizione GR: %s (firma %s, GPC %u, VPR scrub %s)", r,
          (dbg & 0x00100000) ? "debug" : "produzione", r604 & 0x1f, scrub ? "si" : "no");
}

// ===== Test 18 (ANALISI_13): scrubber della VPR, firmware HS NVIDIA sul falcon NVDEC =====
// Come nouveau gp102_fb_vpr_scrub -> nvkm_falcon_fw_boot(gm200_flcn_fw) su gm107_nvdec_flcn.
#include "fw_scrubber_01.h"
static constexpr uint32_t NV_NVDEC  = 0x084000;    // PTOP (Test 11)
static constexpr uint32_t kNvdecPmc = 1u << 15;    // PTOP: NVDEC reset 15
static constexpr uint32_t kScrubImg = 0xd00;       // immagine (ANALISI_13 §1)

static uint32_t le32(const uint8_t *b, uint32_t off) {
    return (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) | ((uint32_t)b[off + 2] << 16) | ((uint32_t)b[off + 3] << 24);
}

void PascalPost::vprInfo(const char *key) {
    char v[64]; uint32_t pv = 0;
    for (uint32_t i = 0; i < 4; i++) {
        wr32(NV_PFB_VPR_INFO, i);
        pv += (uint32_t)snprintf(v + pv, sizeof v - pv, "%s%08x", i ? " " : "", rd32(NV_PFB_VPR_INFO));
    }
    setProperty(key, v);
}

bool PascalPost::vprScrubRequired() {     // gp102_fb_vpr_scrub_required
    wr32(NV_PFB_VPR_INFO, 0x2);
    return (rd32(NV_PFB_VPR_INFO) & 0x10) != 0;
}

void PascalPost::scrubTest() {
    const char *P = "scrub";
    if (!testEnabled("-ppostscrub")) { if (!fCmdFlag) setProperty("PS-scrub-enabled", "No"); return; }
    setProperty("PS-scrub-enabled", "Yes");
    const uint8_t *fw = kFwScrubber;
    const char *fail = nullptr;
    uint32_t pmc = rd32(NV_PMC_ENABLE), vprSaved = rd32(NV_PFB_VPR_INFO);

    // §1 intestazioni del file (nvkm_falcon_fw_ctor_hs), con i valori attesi di ANALISI_13
    uint32_t hdrOff = 0, dataOff = 0, sigProd = 0, loc = 0;
    if (kFwScrubberLen != 3840 || le32(fw, 0) != 0x000010de) fail = "firmware inatteso";
    else {
        hdrOff = le32(fw, 12); dataOff = le32(fw, 16);
        uint32_t dataSize = le32(fw, 20);
        uint32_t sigProdOff = le32(fw, hdrOff + 8), sigProdSize = le32(fw, hdrOff + 12);
        uint32_t pLoc = le32(fw, hdrOff + 16), pSig = le32(fw, hdrOff + 20), lh = le32(fw, hdrOff + 24);
        if (hdrOff != 0x100 || dataOff != 0x200 || dataSize != kScrubImg || sigProdSize != 16 ||
            pLoc + 4 > kFwScrubberLen || pSig + 4 > kFwScrubberLen || lh + 32 > kFwScrubberLen) fail = "intestazione inattesa";
        else {
            loc = le32(fw, pLoc);
            sigProd = sigProdOff + le32(fw, pSig);
            // load header: non_sec 0/0x100, data 0xc00/0x100, 1 app 0x100/0xb00
            if (loc != 0xc00 || sigProd + 16 > kFwScrubberLen || le32(fw, lh) != 0 || le32(fw, lh + 4) != 0x100 ||
                le32(fw, lh + 8) != 0xc00 || le32(fw, lh + 12) != 0x100 || le32(fw, lh + 16) != 1 ||
                le32(fw, lh + 20) != 0x100 || le32(fw, lh + 24) != 0xb00) fail = "load header inatteso";
        }
    }
    if (!fail && !(rd32(NV_DEVINIT_STATUS) & 0x2)) fail = "POST non fatto";
    if (!fail && (pmc & kNvdecPmc)) fail = "NVDEC già acceso";
    bool required = !fail && vprScrubRequired();
    if (!fail && !required) fail = "scrub non richiesto";
    if (fail) {
        wr32(NV_PFB_VPR_INFO, vprSaved);
        strK(P, "precheck", fail); strK(P, "result", "non eseguito"); PSLOG("scrubber: %s", fail);
        return;
    }
    vprInfo("PS-scrub-vpr-before");

    // immagine con la firma di produzione al posto giusto (nvkm_falcon_fw_patch, Test 17: produzione)
    uint8_t img[kScrubImg];
    for (uint32_t i = 0; i < kScrubImg; i++) img[i] = fw[dataOff + i];
    for (uint32_t i = 0; i < 16; i++) img[loc + i] = fw[sigProd + i];

    // §3.2 reset del falcon: NVDEC era spento (PMC bit 15 = 0), quindi basta accenderlo
    mask32(NV_PMC_ENABLE, kNvdecPmc, kNvdecPmc);
    (void)rd32(NV_PMC_ENABLE);
    bool memOk = waitReg(NV_NVDEC + 0x10c, 0x6, false, 10000);   // gm200_flcn_reset_wait_mem_scrubbing
    wr32(NV_NVDEC + 0x084, rd32(NV_PMC_BOOT_0));
    uint32_t dbg = rd32(NV_NVDEC + 0xd00), hw = rd32(NV_NVDEC + 0x108);
    putK(P, "nvdec-debug", dbg);
    putK(P, "hwcfg", hw);
    strK(P, "signature", (dbg & 0x00100000) ? "debug" : "produzione");
    if (!memOk) fail = "scrubbing della memoria del falcon non finito";
    else if (dbg & 0x00100000) fail = "falcon di debug: servirebbe l'altra firma";
    else if (((hw & 0x1ff) << 8) < 0xc00 || ((hw >> 9) & 0x1ff) << 8 < 0x100) fail = "IMEM/DMEM troppo piccole";

    bool loadOk = false, halted = false;
    uint32_t mbox0 = 0, mbox1 = 0, ms = 0, secMatch = 0;
    if (!fail) {
        strK(P, "precheck", "ok");
        // §3.3 caricamento PIO (gm200_flcn_fw_load senza blocco istanza)
        mask32(NV_NVDEC + 0x624, 0x80, 0x80);
        wr32(NV_NVDEC + 0x10c, 0);
        wr32(NV_NVDEC + 0x180, (1u << 24) | 0x000);                       // IMEM non sicura
        wr32(NV_NVDEC + 0x188, 0);
        for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_NVDEC + 0x184, le32(img, i));
        wr32(NV_NVDEC + 0x180, (1u << 28) | (1u << 24) | 0x100);          // IMEM sicura
        for (uint32_t b = 0; b < 11; b++) {
            wr32(NV_NVDEC + 0x188, 1 + b);
            for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_NVDEC + 0x184, le32(img, 0x100 + b * 0x100 + i));
        }
        wr32(NV_NVDEC + 0x1c0, (1u << 24) | 0x000);                       // DMEM (firma nei primi 16 byte)
        for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_NVDEC + 0x1c4, le32(img, 0xc00 + i));
        // §3.4 rilettura (bit 25 = lettura con auto-incremento): IMEM non sicura e DMEM devono coincidere;
        // la parte sicura può non essere leggibile, se ne pubblica solo il conteggio
        loadOk = true;
        wr32(NV_NVDEC + 0x180, (1u << 25) | 0x000);
        for (uint32_t i = 0; i < 0x100; i += 4) if (rd32(NV_NVDEC + 0x184) != le32(img, i)) loadOk = false;
        wr32(NV_NVDEC + 0x180, (1u << 25) | 0x100);
        for (uint32_t i = 0; i < 0xb00; i += 4) if (rd32(NV_NVDEC + 0x184) == le32(img, 0x100 + i)) secMatch++;
        wr32(NV_NVDEC + 0x1c0, (1u << 25) | 0x000);
        for (uint32_t i = 0; i < 0x100; i += 4) if (rd32(NV_NVDEC + 0x1c4) != le32(img, 0xc00 + i)) loadOk = false;
        strK(P, "load-verify", loadOk ? "Yes" : "No");
        putK(P, "sec-words-readback", secMatch);
        if (!loadOk) fail = "rilettura diversa";
    }
    if (!fail) {
        // §3.5 avvio (gm200_flcn_fw_boot): mailbox 0xcafebeef, BOOTVEC 0, STARTCPU; attesa HALTED (max 5 s)
        wr32(NV_NVDEC + 0x040, 0xcafebeef);
        wr32(NV_NVDEC + 0x104, 0);
        wr32(NV_NVDEC + 0x100, 0x2);
        uint64_t t0 = nowNs();
        for (uint32_t t = 0; t < 50000; t++) {
            if (rd32(NV_NVDEC + 0x100) & 0x10) { halted = true; break; }
            IODelay(100);
        }
        ms = (uint32_t)((nowNs() - t0) / 1000000);
        mbox0 = rd32(NV_NVDEC + 0x040);
        mbox1 = rd32(NV_NVDEC + 0x044);
        putK(P, "ms", ms);
        strK(P, "halted", halted ? "Yes" : "No");
        putK(P, "mbox0", mbox0);
        putK(P, "mbox1", mbox1);
        putK(P, "cpuctl", rd32(NV_NVDEC + 0x100));
        putK(P, "sctl", rd32(NV_NVDEC + 0x240));
    } else {
        strK(P, "precheck", fail);
    }

    // §3.6 esito sulla VPR, poi §3.7 NVDEC di nuovo spento e registri come prima
    bool still = vprScrubRequired();
    strK(P, "still-required", still ? "Yes" : "No");
    vprInfo("PS-scrub-vpr-after");
    wr32(NV_PFB_VPR_INFO, vprSaved);
    mask32(NV_NVDEC + 0x048, 0x3, 0);
    wr32(NV_NVDEC + 0x014, 0xffffffff);
    mask32(NV_PMC_ENABLE, kNvdecPmc, pmc & kNvdecPmc);
    uint32_t after = rd32(NV_PMC_ENABLE);
    putK(P, "pmc-restored", after);

    const char *r = fail ? "non eseguito" :
                    !halted ? "falcon non fermato" :
                    mbox0 != 0 ? "mailbox errata" :
                    still ? "VPR ancora bloccata" : "VPR sbloccata";
    strK(P, "result", r);
    PSLOG("scrubber: %s (%u ms, mbox 0x%08x 0x%08x, VPR %s, PMC 0x%08x)", fail ? fail : r, ms, mbox0, mbox1,
          still ? "bloccata" : "libera", after);
}

void PascalPost::probeBar1() {
    static constexpr uint32_t kSampleBytes = kSampleWords * 4;
    reportBarBinds();

    fBar1 = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress1, kIOMapInhibitCache);
    if (!fBar1) {
        setProperty("PS-cmp-result", "map BAR1 fallito");
        PSLOG("BAR1: mapping non riuscito; nessuna lettura eseguita");
        return;
    }
    uint64_t length = fBar1->getLength();
    put32("PS-bar1-length-mb", (uint32_t)(length >> 20));
    if (length < 32 * 1024 * 1024 || length > UINT32_MAX || !fBar1->getVirtualAddress() ||
        fBar0Len < NV_PRAMIN + kPraminSize) {
        setProperty("PS-cmp-result", "range non valido");
        PSLOG("BAR1 %llu byte, BAR0 %u byte: intervalli non validi", (unsigned long long)length, fBar0Len);
        OSSafeReleaseNULL(fBar1);
        return;
    }

    // gli stessi sei offset del Test 8; ognuno sta dentro una finestra PRAMIN da 1 MiB
    uint32_t len = (uint32_t)length;
    uint32_t offsets[] = { 0, 4 * 1024, 1 * 1024 * 1024, 16 * 1024 * 1024,
                           (len / 2) & ~0x3u, (len - kSampleBytes) & ~0x3u };
    const uint32_t count = sizeof(offsets) / sizeof(offsets[0]);
    for (uint32_t i = 0; i < count; i++) {
        if (offsets[i] > len - kSampleBytes || (offsets[i] & (kPraminSize - 1)) + kSampleBytes > kPraminSize) {
            setProperty("PS-cmp-result", "offset non valido");
            OSSafeReleaseNULL(fBar1);
            return;
        }
    }

    volatile const uint8_t *bar1 = (volatile const uint8_t *)fBar1->getVirtualAddress();
    uint32_t savedWindow = rd32(NV_PBUS_BAR0_WINDOW);
    uint32_t matches = 0;
    for (uint32_t i = 0; i < count; i++) {
        compareSample(i, offsets[i], bar1);
        char key[32];
        snprintf(key, sizeof key, "PS-cmp-%u-match", i);
        OSString *m = OSDynamicCast(OSString, getProperty(key));
        if (m && m->isEqualTo("Yes")) matches++;
    }
    writeTest((volatile uint8_t *)bar1, matches == count);
    cmdTest((volatile uint8_t *)bar1, matches == count);
    ceTest((volatile uint8_t *)bar1, matches == count);
    qTest((volatile uint8_t *)bar1, matches == count);
    sysTest((volatile uint8_t *)bar1, matches == count);
    acrTest((volatile uint8_t *)bar1, matches == count);
    wr32(NV_PBUS_BAR0_WINDOW, savedWindow);
    uint32_t restored = rd32(NV_PBUS_BAR0_WINDOW);

    put32("PS-cmp-count", count); put32("PS-cmp-matches", matches);
    put32("PS-bar0-window-restored", restored);
    setProperty("PS-bar0-window-restore-ok", restored == savedWindow ? "Yes" : "No");
    setProperty("PS-cmp-result", matches == count ? "BAR1 = VRAM fisica" : (matches ? "parziale" : "nessuna corrispondenza"));
    PSLOG("confronto BAR1/PRAMIN: %u su %u uguali; finestra 0x1700 ripristinata a 0x%08x (%s)",
          matches, count, restored, restored == savedWindow ? "ok" : "DIVERSA");
    OSSafeReleaseNULL(fBar1);
}

// ===== 0.14.0 (ANALISI_15, fase 2): firmware caricati da pascalctl e reset della GPU senza riavvio =====
#include "sha256_01.h"
#include "fw_table_01.h"     // generato da build_14.sh da firmware/SHA256_01.txt: kFwTable[kFwCount]
static constexpr uint32_t kFwMaxSize = 256 * 1024;

// il file viene accettato solo se dimensione e SHA-256 coincidono con una voce della tabella
IOReturn PascalPost::fwLoad(const uint8_t *data, uint32_t len, uint64_t *slotOut) {
    if (!data || !len || len > kFwMaxSize) return kIOReturnBadArgument;
    Sha256 s; uint8_t h[32];
    sha256Init(&s); sha256Update(&s, data, len); sha256Final(&s, h);
    for (uint32_t i = 0; i < kFwCount; i++) {
        if (kFwTable[i].size != len) continue;
        bool same = true;
        for (int b = 0; b < 32; b++) if (kFwTable[i].sha[b] != h[b]) { same = false; break; }
        if (!same) continue;
        OSData *d = OSData::withBytes(data, len);
        if (!d) return kIOReturnNoMemory;
        IOLockLock(fCmdLock);
        OSSafeReleaseNULL(fFw[i]);
        fFw[i] = d;
        IOLockUnlock(fCmdLock);
        *slotOut = i;
        PSLOG("pascalctl: firmware %s caricato (%u byte, slot %u)", kFwTable[i].name, len, i);
        return kIOReturnSuccess;
    }
    PSLOG("pascalctl: firmware rifiutato (%u byte, hash sconosciuto)", len);
    return kIOReturnNotPermitted;
}

uint64_t PascalPost::fwMask() const {
    uint64_t m = 0;
    for (uint32_t i = 0; i < kFwCount; i++) if (fFw[i]) m |= 1ull << i;
    return m;
}

// ANALISI_15 §2: DGPU._OFF / _ON (SSDT di test, _HID DGPU1000), stato PCI salvato e ripristinato, nuovo POST
IOReturn PascalPost::resetGpu() {
    const char *P = "reset";
    if (fSession == 1) return kIOReturnBusy;                // 0.24.0: prima cp-chiudi
    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;
    fSession = 0; fCxOn = false;
    uint64_t t0 = nowNs();
    fResetCount++;
    putK(P, "seq", fResetCount);
    IOACPIPlatformDevice *acpi = nullptr;
    OSDictionary *match = IOService::nameMatching("DGPU1000");
    if (match) {
        IOService *svc = IOService::waitForMatchingService(match, 1000000000ULL);   // 1 s, non consuma match
        match->release();
        if (svc) { acpi = OSDynamicCast(IOACPIPlatformDevice, svc); if (acpi) acpi->retain(); svc->release(); }
    }
    const char *fail = nullptr;
    if (!acpi) fail = "dispositivo ACPI DGPU1000 non trovato";
    else if (!fRom) fail = "VBIOS non in memoria";
    if (fail) {
        strK(P, "result", fail); OSSafeReleaseNULL(acpi); IOLockUnlock(fCmdLock);
        PSLOG("reset: %s", fail);
        return kIOReturnNotReady;
    }
    putK(P, "post-before", fMmio ? ((rd32(NV_DEVINIT_STATUS) >> 1) & 1) : 0);

    // §2.2 stato PCI salvato, poi il kext smette di usare la GPU
    IOReturn rSave = fPci->saveDeviceState();
    fMmio = nullptr; fBar0Len = 0;
    OSSafeReleaseNULL(fJobMap);                             // 0.29.0
    OSSafeReleaseNULL(fBar1);
    OSSafeReleaseNULL(fBar0);
    // §2.3-2.4 spegnimento e riaccensione
    IOReturn rOff = acpi->evaluateObject("_OFF");
    IOSleep(200);
    uint32_t idOff = fPci->configRead32(0);
    IOReturn rOn = acpi->evaluateObject("_ON");
    IOSleep(200);
    // §2.5 configurazione PCI di nuovo al suo posto
    IOReturn rRestore = fPci->restoreDeviceState();
    fPci->setMemoryEnable(true);
    fPci->setBusMasterEnable(true);
    uint32_t idOn = fPci->configRead32(0);
    acpi->release();
    putK(P, "acpi-off", (uint32_t)rOff); putK(P, "acpi-on", (uint32_t)rOn);
    putK(P, "pci-save", (uint32_t)rSave); putK(P, "pci-restore", (uint32_t)rRestore);
    putK(P, "pci-id-off", idOff); putK(P, "pci-id-on", idOn);

    const char *r = nullptr;
    if (idOn != 0x1c8d10de) { fGone = true; r = "GPU non tornata"; }
    else {
        // §2.6 BAR0 di nuovo, controllo dell'identità e del POST azzerato
        fBar0 = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, kIOMapInhibitCache);
        if (fBar0) { fMmio = (volatile uint8_t *)fBar0->getVirtualAddress(); fBar0Len = (uint32_t)fBar0->getLength(); }
        uint32_t boot0 = rd32(NV_PMC_BOOT_0);
        putK(P, "boot0", boot0);
        bool postAfterOn = (rd32(NV_DEVINIT_STATUS) & 0x2) != 0;
        strK(P, "post-after-on", postAfterOn ? "Yes" : "No");
        if (!fMmio || ((boot0 >> 20) & 0x1FF) != 0x137) { fGone = true; r = "GPU non riconosciuta"; }
        else if (postAfterOn) r = "GPU non spenta (POST ancora fatto)";
        else {
            // §2.7 nuovo POST dalla VBIOS in memoria
            if (runDevinit()) {
                if (!bootFlag("-ppostnopreos")) runPreOs();
                report("dopo");
            }
            uint32_t memrng = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);
            uint32_t mb = (uint32_t)(((uint64_t)((memrng >> 4) & 0x3f) << ((memrng & 0xf) + 20)) >> 20);
            putK(P, "vram-mb", mb);
            putK(P, "pmc", rd32(NV_PMC_ENABLE));
            r = (rd32(NV_DEVINIT_STATUS) & 0x2) && mb == 4096 ? "GPU spenta, riaccesa e ripostata" : "POST fallito";
        }
    }
    putK(P, "ms", (uint32_t)((nowNs() - t0) / 1000000));
    strK(P, "result", r);
    PSLOG("reset: %s (OFF 0x%x, ON 0x%x, ID spento 0x%08x, acceso 0x%08x)", r, rOff, rOn, idOff, idOn);
    IOLockUnlock(fCmdLock);
    return fGone ? kIOReturnNoDevice : kIOReturnSuccess;
}

// ===== 0.15.0 (ANALISI_16): ACR su SEC2, WPR a 0x02040000, avvio dell'RTOS di SEC2 =====
static constexpr uint32_t kAcrShadow = 0x02000000;      // ombra (pacchetto LS)
static constexpr uint32_t kAcrHalf   = 0x40000;         // 256 KiB ciascuna (gp102_acr_wpr_alloc)
static constexpr uint32_t kAcrImg    = 0x4100;          // immagine di acr/ucode_load (analizza_hs_01.py)
static constexpr uint32_t kAcrDesc   = 0x2900;          // flcn_acr_desc_v1 = inizio della DMEM (data_dma_base)

// ============================================================================================================
// 0.35.0 SCAFFOLD — ADOZIONE DELL'ACR DI RM (e2056) al posto dell'ACR di nouveau (acr/ucode_load.bin).
// Fonte: HANDOFF/SPEC_LINUX_sera24 (ACR di RM estratto+disassemblato) + verifica statica sera-25 su hs_e2056.bin.
// PERCHE': l'ACR di nouveau compone il preimage CODE del PMU diversamente da RM (DMA-diretto vs ptlb/itlb + 8 op
//   SCP inline + memcpy sw) => la CMAC e0699 (firmata per il preimage di RM) non torna => mbox0=0x0b. Facendo
//   girare l'ACR GENUINO di RM (e2056, firmato HS da NVIDIA) con lo stesso WPR, l'HW ricalcola la CMAC sul
//   preimage di RM => deve combaciare con e0699 => verify PASSA senza forgiare chiavi.
//   ATTENZIONE: con e2056 i codici mailbox sono DIVERSI -> NON aspettarsi piu' 0x0b come segnale d'errore.
// STATO: A-D RISOLTI da Linux (HANDOFF_LINUX_sera25). Costanti sotto corrette e verificate (disasm del bootloader
//   letto sul Mac: sec=0xf00, data_off=0x1000, descrittore a DMEM 0x200). Finche' kE2056_PRONTO==0, 0.35.0 resta
//   inerte (identico a 0.34.0). Il path d'esecuzione e2056 e' dietro il flag -ppostacrrm (vedi acrTest).
// Geometria e2056 CORRETTA (geom [0,0x100,0x1000,0x800,1,0x100,0xf00,0x100,0]; disasm e2056_bootloader_0x0.asm):
[[maybe_unused]] static constexpr uint32_t kE2056Img     = 0x1800;  // immagine RAW (vs kAcrImg 0x4100 nouveau)
[[maybe_unused]] static constexpr uint32_t kE2056NsCode  = 0x100;   // bootloader non-sicuro  img[0x000:0x100]
[[maybe_unused]] static constexpr uint32_t kE2056SecOff  = 0x100;   // CODE/IMEM-sicura inizio
[[maybe_unused]] static constexpr uint32_t kE2056SecSize = 0xf00;   // CODE/IMEM-sicura dim (sera-25: 0xf00, img 0x100..0x1000)
[[maybe_unused]] static constexpr uint32_t kE2056DmemOff = 0x1000;  // DATA/DMEM inizio immagine (sera-25: 0x1000, non 0x1100)
[[maybe_unused]] static constexpr uint32_t kE2056DmemSz  = 0x800;   // DATA/DMEM dim (img 0x1000..0x1800)
[[maybe_unused]] static constexpr uint32_t kE2056Bootvec = 0x0;     // (D) BOOTVEC=0: parte dal proprio bootloader non-sec
[[maybe_unused]] static constexpr uint32_t kE2056UcodeSz = 0x1710;  // acr_prod_size (label 0x3b)
[[maybe_unused]] static constexpr uint32_t kE2056DescIn  = 0x200;   // (C) descrittore d'ingresso a DMEM 0x200 [CERTO, disasm]
// 0.64.0 (Linux sera-129): le store dell'HS collocano wpr_region_id a DMEM 0x210 (img 0x1210), non 0x200.
//     Con descBase+0x210 come offset img, serve base = 0x1210 - 0x210 = 0x1000 (prima 0xFF0 -> wpr a DMEM 0x200,
//     16 byte troppo in basso). Lo spostamento riallinea in blocco tutti i campi del descrittore.
[[maybe_unused]] static constexpr uint32_t kE2056DescBase = 0x1000;
#define kE2056_PRONTO 1   // path e2056 CABLATO dietro il flag -ppostacrrm (0.35.0). Default (senza flag) = identico a 0.34.0.
// 0.36.0 (sera-28): modello di LOAD per e2056. 1 = variante-B (acrVmmBuild + acrLoadRm + bootloader generico bl.bin
// che DMA l'immagine e2056 dalla VMM, bootvec al bl generico; il bootloader e2056 gira e fa il suo setup+lcall 0x100).
// 0 = vecchio PIO-preload di 0.35.0 (fallback). TEST_70 (PIO) ha dato halt 0x100 perche' il bootloader e2056 non
// girava: con VIAVMM gira. Vedi HANDOFF_MAC_sera28.
#define kRm36_VIAVMM 0   // 0.66.0 TEST1 (Linux sera-134): instrada e2056 sul PIO (BOOTVEC=0, stub NS unico entry, niente BL/VMM). acr-mbox0 dopo l'halt decide se lo stub NS gira su production (chiude o riapre SEC2).
// (A) patch_loc = tag 0x3b dell'archivio e2056 = 0x1710 (CORREZIONE 0.43.0/sera-69). Era 0x1000 (candidato DMEM 0x0):
//     SBAGLIATO. 0x1710 cade nei dati [0x1000,0x1800], fuori dal CODE autenticato [0x100,0x1000). Slot = tag 0x3a = 0.
// 0.50.0 (Linux sera-95): micro-ucode NON-secure di prova (AMBIENTE_LINUX/strada_acr_rm/ucode_microdma_sera95/
// microdma.bin, 69B, sha256 ae584bdb806d5abb1f7568b390b02af1664186f0105e6a217a6abbd0727f3870). Fa UNA DMA fisica
// (PA immagine e2056)->IMEM[0], scrive MAILBOX0=0xd1, halt. Patchare offset 0x1e (4B LE) con (PA>>8) prima del load.
// 0.54.0 (TEST_89 run04: scritture FBIF/DMACTL/TRANSCFG non attecchite + tracepc selvaggi): microdma v2 STRUMENTATO
// (microdma_v2_mac_sera96.bin, 102B, sha 537853a9). Aggiunge marcatori su MAILBOX1: M1=1 (prima istruzione, "l'ucode
// gira"), M2=2 (dopo le 3 scritture DMA), M3=3 (dopo xcld/xcwait). mb1 dopo l'halt = ultima tappa raggiunta:
//   mb1=0 -> non parte (caricamento/entry); 1 -> deraglia subito; 2 -> fa le 3 scritture ma muore su xcld; 3 -> xcld ok.
// Patch dell'immediato xcbase spostato a 0x34 (prima era 0x1e, per i marcatori inseriti). Verificato con envydis.
static const uint32_t kMicroDmaLen = 102;
static const uint8_t  kMicroDma[102] = {
    0x89,0x44,0x00,0x00,0x8f,0x01,0x00,0x00,0xfa,0x9f,0x00,0x89,
    0x24,0x06,0x00,0x8f,0x80,0x00,0x00,0xfa,0x9f,0x00,0x89,0x0c,
    0x01,0x00,0xbd,0xf4,0xfa,0x9f,0x00,0x89,0x10,0x06,0x00,0x0f,
    0x05,0xfa,0x9f,0x00,0x89,0x44,0x00,0x00,0x8f,0x02,0x00,0x00,
    0xfa,0x9f,0x00,0xdf,0x00,0x00,0x00,0x00,0xfe,0xf6,0x00,0xbd,
    0xf4,0xfe,0xfe,0x00,0x89,0x04,0x44,0x00,0xfe,0x9b,0x00,0xbd,
    0x94,0xbd,0xd4,0xfa,0x9d,0x04,0xf8,0x07,0x89,0x44,0x00,0x00,
    0x8f,0x03,0x00,0x00,0xfa,0x9f,0x00,0x09,0x40,0x8f,0xd1,0x00,
    0x00,0xfa,0x9f,0x00,0xf8,0x02,
};
// 0.55.0 passo-A (guida utente, TEST_89 run05 mb1=0): micro-ucode MINIMO di marker, NESSUNA DMA. Byte riusati da kMicroDma
// (gia' confermati da envydis): mov $r9 0x44 / mov $r15 0xaa / iowr I[$r9] $r15 (MAILBOX1=0xAA) ; mov $r9 0x40 /
// mov $r15 0xd1 / iowr I[$r9] $r15 (MAILBOX0=0xD1) ; exit. Isola caricamento IMEM/BOOTVEC/entry/lettura-marker dalla DMA.
// Atteso se load/bootvec/entry OK: mb1=0xAA, mbox0=0xD1, done=Yes. Se mb1=0 => il problema e' a monte della DMA (load/start).
static const uint32_t kMicroMarkLen = 22;
static const uint8_t  kMicroMark[22] = {
    0x89,0x44,0x00,0x00, 0x8f,0xaa,0x00,0x00, 0xfa,0x9f,0x00,
    0x09,0x40, 0x8f,0xd1,0x00,0x00, 0xfa,0x9f,0x00, 0xf8,0x02,
};
[[maybe_unused]] static constexpr uint32_t kE2056SigPatchLoc = 0x1710;
// (B) firma HS (CORREZIONE 0.43.0/sera-69, labeling nvdriver gp106): tag 0x3d = PRODUCTION, tag 0x39 = development.
//     Prima avevamo invertito (patchavamo la 0x39=dev su chip prod-fused) = CANDIDATO CAUSA-RADICE del muro e2056.
[[maybe_unused]] static constexpr uint8_t  kE2056SigProd[16] = {   // tag 0x3d = PRODUCTION (73f813c0..)
    0x73,0xf8,0x13,0xc0,0xde,0x32,0x7d,0x0f,0x5a,0xb9,0x64,0xf3,0xb4,0x0c,0x44,0xf2 };
[[maybe_unused]] static constexpr uint8_t  kE2056SigDebug[16] = {  // tag 0x39 = development (4f035c95..)
    0x4f,0x03,0x5c,0x95,0xb7,0x7c,0x60,0x59,0xdc,0xfb,0x5a,0x1c,0x90,0x4e,0xc1,0x15 };
// (D) bootloader PROPRIO di e2056 (img[0:0x100]): niente acr/bl.bin, niente flcn_bl_dmem_desc_v1. Caricare l'immagine
//     (non-sec 0x100 + sec 0xf00 + data 0x800 con descrittore a DMEM 0x200), BOOTVEC=0, start; il bootloader di e2056
//     fa DMA+setup+ingresso sicuro (lcall 0x100). Nel kext: path dedicato, NON acrLoadB().
// IMMAGINE: nuovo slot firmware "nvidia/gp107/acr_rm/e2056.bin" (hs_e2056.bin, sha 683a36e4..) da aggiungere a
//   firmware/ + firmware/SHA256_01.txt (max 32 voci) e caricare con fwSlot(), accanto a acr/ucode_load.bin.
// ============================================================================================================
static constexpr uint32_t kSec2Emem  = 0x01000000;      // gp102_sec2_flcn.emem_addr

static void wrLe32(uint8_t *b, uint32_t off, uint32_t v) {
    b[off] = (uint8_t)v; b[off + 1] = (uint8_t)(v >> 8); b[off + 2] = (uint8_t)(v >> 16); b[off + 3] = (uint8_t)(v >> 24);
}

int PascalPost::fwSlot(const char *name) const {
    for (uint32_t i = 0; i < kFwCount; i++) if (!strcmp(kFwTable[i].name, name)) return (int)i;
    return -1;
}

// selettore 4: pacchetto WPR costruito da costruisci_wpr_01.py; accettato solo se le firme sono quelle dei
// file *_sig caricati con fw (verificati con SHA-256) e la struttura è coerente
IOReturn PascalPost::wprLoad(const uint8_t *d, uint32_t len) {
    if (!d || len < 0x300 || len > 0x80000 || (len & 3)) return kIOReturnBadArgument;   // 0.32.0: fino a 0x80000 (metà grande, PMU reale)
    uint32_t seen = 0, n = 0;
    for (uint32_t o = 0;; o += 24) {
        if (o + 24 > len) return kIOReturnBadArgument;
        uint32_t id = le32(d, o);
        if (id == 0xffffffffu) break;
        // 0.31.0 (ANALISI_43): ammesso anche il PMU (id 0) per la prova ACR-1
        if (++n > 11 || (id != 0 && id != 2 && id != 3 && id != 7) || (seen & (1u << id))) return kIOReturnBadArgument;
        seen |= 1u << id;
        uint32_t lsb = le32(d, o + 4);
        if ((lsb & 0xff) || lsb + 240 > len) return kIOReturnBadArgument;
        // id 0 (PMU): la firma viene dal dump, non è un file noto → solo controlli strutturali, niente memcmp
        if (id != 0) {
            const char *sn = id == 2 ? "nvidia/gp107/gr/fecs_sig.bin" : id == 3 ? "nvidia/gp107/gr/gpccs_sig.bin"
                                                                                : "nvidia/gp102/sec2/sig-1.bin";
            int s = fwSlot(sn);
            if (s < 0 || !fFw[s] || fFw[s]->getLength() != 192 || memcmp(d + lsb, fFw[s]->getBytesNoCopy(), 192))
                return kIOReturnNotPermitted;
        }
        uint32_t uOff = le32(d, lsb + 192), uSize = le32(d, lsb + 196), dSize = le32(d, lsb + 200);
        uint32_t bOff = le32(d, lsb + 212), bSize = le32(d, lsb + 216);
        if ((uOff & 0xfff) || uOff + uSize + dSize > len || bOff + bSize > len) return kIOReturnBadArgument;
    }
    // 0.31.0: devono esserci FECS/GPCCS/SEC2; il PMU (id 0) è ammesso in più (prova ACR-1)
    if ((seen & ((1u << 2) | (1u << 3) | (1u << 7))) != ((1u << 2) | (1u << 3) | (1u << 7))) return kIOReturnBadArgument;
    OSData *w = OSData::withBytes(d, len);
    if (!w) return kIOReturnNoMemory;
    Sha256 s; uint8_t h[32]; char hex[65];
    sha256Init(&s); sha256Update(&s, d, len); sha256Final(&s, h);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    IOLockLock(fCmdLock);
    OSSafeReleaseNULL(fWpr);
    fWpr = w;
    IOLockUnlock(fCmdLock);
    put32("PS-wpr-size", len);
    setProperty("PS-wpr-sha256", hex);
    PSLOG("pascalctl: pacchetto WPR caricato (%u byte, %s)", len, hex);
    return kIOReturnSuccess;
}

void PascalPost::wprRange(uint32_t *start, uint32_t *limit) {   // gm200_acr_wpr_check (32 bit: VRAM < 4 GiB)
    uint32_t saved = rd32(NV_PFB_WPR_INFO);
    wr32(NV_PFB_WPR_INFO, 2); uint64_t s = (uint64_t)(rd32(NV_PFB_WPR_INFO) & 0xffffff00) << 8;
    wr32(NV_PFB_WPR_INFO, 3); uint64_t l = ((uint64_t)(rd32(NV_PFB_WPR_INFO) & 0xffffff00) << 8) + 0x20000;
    wr32(NV_PFB_WPR_INFO, saved);
    *start = s > 0xffffffffull ? 0xffffffffu : (uint32_t)s;
    *limit = l > 0xffffffffull ? 0xffffffffu : (uint32_t)l;
}

// ===== 0.16.0 (TEST_21/RISULTATI_01, variante B): ACR caricato come nouveau, con il bootloader acr/bl e il DMA del
// falcon attraverso un blocco istanza e una VMM nostra (gm200_flcn_fw_load con fw->inst, gm200_flcn_bind_inst,
// gm200_acr_hsfw_load_bld). Immagine dell'ACR in VRAM, mappata con VA = indirizzo fisico.
static constexpr uint32_t kAvBase = 0x02100000;              // fuori da ombra e WPR (0x02000000-0x0207FFFF)
static constexpr uint32_t kAvInst = kAvBase + 0x0000, kAvPd3 = kAvBase + 0x1000, kAvPd2 = kAvBase + 0x2000;
static constexpr uint32_t kAvPd1 = kAvBase + 0x3000, kAvPd0 = kAvBase + 0x4000, kAvPt = kAvBase + 0x5000;
static constexpr uint32_t kAvImg = kAvBase + 0x10000;        // VA = PA, 5 pagine da 4 KiB
static constexpr uint32_t kAvSize = 0x15000;                 // strutture + immagine
static constexpr uint32_t kBlCodeSize = 0x200, kBlTag = 0xfd; // acr/bl.bin: start_tag 0xfd, code_size 0x200
static constexpr uint32_t kSec2ImemLimit = 0x10000;          // HWCFG di SEC2 (Test 17): IMEM 64 KiB

// prepara blocco istanza e tabelle (gp100_vmm_join: VER2 | 64 KiB) e scrive l'immagine dell'ACR
bool PascalPost::acrVmmBuild(const uint8_t *img, uint32_t imgLen) {
    for (uint32_t a = kAvBase; a < kAvBase + kAvSize; a += 4) vW(a, 0);
    vW(kAvPd3, gp100Pde(kAvPd2));
    vW(kAvPd2, gp100Pde(kAvPd1));
    vW(kAvPd1, gp100Pde(kAvPd0));
    uint64_t ram = 0;
    if (fAcrCfg & 0x80) {       // immagine in RAM, VA 0
        if (!fAcrRam) {
            fAcrRam = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
                          kIODirectionInOut | kIOMemoryPhysicallyContiguous, 0x5000, 0x000000FFFFFFF000ULL);
            if (fAcrRam && fAcrRam->prepare() != kIOReturnSuccess) OSSafeReleaseNULL(fAcrRam);
        }
        if (!fAcrRam) return false;
        ram = fAcrRam->getPhysicalSegment(0, nullptr, kIOMemoryMapperNone);
        if (!ram || (ram & 0xfff)) return false;
        bzero(fAcrRam->getBytesNoCopy(), 0x5000);
        memcpy(fAcrRam->getBytesNoCopy(), img, imgLen);
        putK("acr", "img-ram-page", (uint32_t)(ram >> 12));
    }
    uint32_t va = ram ? 0 : kAvImg;
    vW(kAvPd0 + ((va >> 21) & 0xff) * 16 + 8, gp100Pde(kAvPt));     // byte 8-15: tabella da 4 KiB
    for (uint32_t p = 0; p < 5; p++) ptSet(kAvPt, ((va >> 12) & 0x1ff) + p, (ram ? ram : kAvImg) + p * 0x1000, ram ? kPteSys : 1);
    vW(kAvInst + 0x200, kAvPd3 | (1u << 10) | (1u << 11));
    vW(kAvInst + 0x208, 0xffffffffu);
    vW(kAvInst + 0x20c, 0x0001ffffu);
    for (uint32_t o = 0; o < imgLen; o += 4) vW(kAvImg + o, le32(img, o));
    OSSynchronizeIO();
    for (uint32_t o = 0; o < imgLen; o += 4) if (vR(kAvImg + o) != le32(img, o)) return false;
    return vR(kAvInst + 0x200) == (kAvPd3 | (1u << 10) | (1u << 11));
}

// gm200_flcn_fw_load con blocco istanza + bootloader + descrittore flcn_bl_dmem_desc_v1 in DMEM
const char *PascalPost::acrLoadB(const uint8_t *bl, uint32_t *bindStat) {
    // invalidazione TLB per il nuovo PDB (come chStart)
    waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
    wr32(NV_MMU_INV_PDB, (kAvPd3 >> 12) << 4);
    wr32(NV_MMU_INV_PDB_HI, 0);
    wr32(NV_MMU_INV_TRIGGER, 0x80000001);
    if (!waitReg(NV_MMU_CTRL, 0x00008000, true, 2000)) return "invalidazione TLB non finita";
    mask32(NV_SEC2 + 0x048, 0x1, 0x1);
    // gm200_flcn_bind_inst (target 0 = VRAM)
    mask32(NV_SEC2 + 0x604, 0x7, 0x0);
    wr32(NV_SEC2 + 0x054, (1u << 30) | (0u << 28) | (kAvInst >> 12));
    mask32(NV_SEC2 + 0x090, 0x10000, 0x10000);
    mask32(NV_SEC2 + 0x0a4, 0x8, 0x8);
    bool ok = false;
    for (uint32_t t = 0; t < 1000 && !ok; t++) {             // gm200_flcn_bind_stat(intr = true) == 5, max 10 ms
        ok = (rd32(NV_SEC2 + 0x008) & 0x8) && ((rd32(NV_SEC2 + 0x0dc) >> 12) & 7) == 5;
        if (!ok) IODelay(10);
    }
    *bindStat = rd32(NV_SEC2 + 0x0dc);
    if (!ok) return "bind del blocco istanza: stato 5 non raggiunto";
    mask32(NV_SEC2 + 0x004, 0x8, 0x8);
    mask32(NV_SEC2 + 0x058, 0x2, 0x2);
    ok = false;
    for (uint32_t t = 0; t < 1000 && !ok; t++) {             // bind_stat(false) == 0
        ok = ((rd32(NV_SEC2 + 0x0dc) >> 12) & 7) == 0;
        if (!ok) IODelay(10);
    }
    if (!ok) return "bind del blocco istanza: stato 0 non raggiunto";
    fBindFinal = rd32(NV_SEC2 + 0x0dc);                      // 0.46.0: bind-stat FINALE (stato 0) = prova che il bind completa
    // bootloader in cima alla IMEM (code.limit - boot_size), tag boot_addr >> 8, non sicuro
    wr32(NV_SEC2 + 0x180, (1u << 24) | (kSec2ImemLimit - kBlCodeSize));
    for (uint32_t b = 0; b < kBlCodeSize / 0x100; b++) {
        wr32(NV_SEC2 + 0x188, kBlTag + b);
        for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_SEC2 + 0x184, le32(bl, b * 0x100 + i));
    }
    const uint32_t iva = (fAcrCfg & 0x80) ? 0 : kAvImg;
    // gm200_acr_hsfw_load_bld: flcn_bl_dmem_desc_v1 (76 byte, __packed) a DMEM 0
    const uint32_t d[19] = { 0, 0, 0, 0, 0, 0, 0, 0,
                             1 /* FALCON_DMAIDX_VIRT */, iva, 0 /* code_dma_base */,
                             0x000 /* non_sec_code_off */, 0x100 /* non_sec_code_size */,
                             0x100 /* sec_code_off */, 0x2800 /* sec_code_size */, 0 /* code_entry_point */,
                             iva + kAcrDesc, 0 /* data_dma_base */, 0x1000 /* data_size */ };
    wr32(NV_SEC2 + 0x1c0, (1u << 24) | 0x000);
    for (uint32_t i = 0; i < 19; i++) wr32(NV_SEC2 + 0x1c4, d[i]);
    // rilettura del bootloader e del descrittore
    wr32(NV_SEC2 + 0x180, (1u << 25) | (kSec2ImemLimit - kBlCodeSize));
    for (uint32_t i = 0; i < kBlCodeSize; i += 4) if (rd32(NV_SEC2 + 0x184) != le32(bl, i)) return "rilettura del bootloader diversa";
    wr32(NV_SEC2 + 0x1c0, (1u << 25) | 0x000);
    for (uint32_t i = 0; i < 19; i++) if (rd32(NV_SEC2 + 0x1c4) != d[i]) return "rilettura del descrittore diversa";
    return nullptr;
}

// 0.36.0 (sera-28): carica l'ACR di RM (e2056) col MODELLO della variante B. Identico ad acrLoadB tranne il
// descrittore flcn_bl_dmem_desc_v1, che usa la GEOMETRIA e2056: non-sec 0/0x100 (= il bootloader proprio di e2056),
// sec 0x100/0xf00, entry 0 (si salta al bootloader e2056, che poi fa il suo setup + lcall 0x100), data 0x1000/0x800.
// Il bootloader generico `bl` (acr/bl.bin) DMA l'immagine e2056 dalla VMM bindata; niente PIO-preload => niente
// autoboot. (Q1 a Linux: confermare che bl.bin generico è il loader giusto anche per e2056.)
const char *PascalPost::acrLoadRm(const uint8_t *bl, uint32_t *bindStat) {
    waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
    wr32(NV_MMU_INV_PDB, (kAvPd3 >> 12) << 4);
    wr32(NV_MMU_INV_PDB_HI, 0);
    wr32(NV_MMU_INV_TRIGGER, 0x80000001);
    if (!waitReg(NV_MMU_CTRL, 0x00008000, true, 2000)) return "invalidazione TLB non finita";
    mask32(NV_SEC2 + 0x048, 0x1, 0x1);
    mask32(NV_SEC2 + 0x604, 0x7, 0x0);
    wr32(NV_SEC2 + 0x054, (1u << 30) | (0u << 28) | (kAvInst >> 12));
    mask32(NV_SEC2 + 0x090, 0x10000, 0x10000);
    mask32(NV_SEC2 + 0x0a4, 0x8, 0x8);
    bool ok = false;
    for (uint32_t t = 0; t < 1000 && !ok; t++) {
        ok = (rd32(NV_SEC2 + 0x008) & 0x8) && ((rd32(NV_SEC2 + 0x0dc) >> 12) & 7) == 5;
        if (!ok) IODelay(10);
    }
    *bindStat = rd32(NV_SEC2 + 0x0dc);
    if (!ok) return "bind del blocco istanza: stato 5 non raggiunto";
    mask32(NV_SEC2 + 0x004, 0x8, 0x8);
    mask32(NV_SEC2 + 0x058, 0x2, 0x2);
    ok = false;
    for (uint32_t t = 0; t < 1000 && !ok; t++) {
        ok = ((rd32(NV_SEC2 + 0x0dc) >> 12) & 7) == 0;
        if (!ok) IODelay(10);
    }
    if (!ok) return "bind del blocco istanza: stato 0 non raggiunto";
    fBindFinal = rd32(NV_SEC2 + 0x0dc);                      // 0.46.0: bind-stat FINALE (stato 0) = prova che il bind completa
    // bootloader generico in cima alla IMEM, tag kBlTag, non sicuro
    wr32(NV_SEC2 + 0x180, (1u << 24) | (kSec2ImemLimit - kBlCodeSize));
    for (uint32_t b = 0; b < kBlCodeSize / 0x100; b++) {
        wr32(NV_SEC2 + 0x188, kBlTag + b);
        for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_SEC2 + 0x184, le32(bl, b * 0x100 + i));
    }
    const uint32_t iva = (fAcrCfg & 0x80) ? 0 : kAvImg;
    // 0.44.0 (Linux sera-77): RM_FLCN_BL_DMEM_DESC = flcn_bl_dmem_desc_v2 (84 B, __packed) a DMEM 0.
    // DMA base = u64 (lo+hi, qui lo=iva, hi=0) + argc/argv in coda. Offset [0..18] identici alla v1; aggiunti [19]=argc,[20]=argv.
    const uint32_t d[21] = { 0, 0, 0, 0, 0, 0, 0, 0,          // reserved[4] (0x00) + signature[4] (0x10, firma HS patchata NELL'immagine a 0x1710)
                             1 /* ctx_dma = FALCON_DMAIDX_VIRT (0x20) */, iva, 0 /* code_dma_base u64 lo/hi (0x24) */,
                             0x000 /* non_sec_code_off (0x2c) */, 0x100 /* non_sec_code_size (0x30) */,
                             0x100 /* sec_code_off (0x34) */, kE2056SecSize /* sec_code_size 0xf00 (0x38) */, 0x100 /* code_entry_point (0x3c) = BL fa call 0x100 ed entra nell'HS; lo stub NS a 0x0 non gira su SEC2 production (Linux sera-132) */,
                             iva + kE2056DmemOff, 0 /* data_dma_base u64 lo/hi (0x40) */, kE2056DmemSz /* data_size 0x800 (0x48) */,
                             0 /* argc (0x4c) */, 0 /* argv (0x50) => 0x54 = 84 B */ };
    wr32(NV_SEC2 + 0x1c0, (1u << 24) | 0x000);
    for (uint32_t i = 0; i < 21; i++) wr32(NV_SEC2 + 0x1c4, d[i]);
    wr32(NV_SEC2 + 0x180, (1u << 25) | (kSec2ImemLimit - kBlCodeSize));
    for (uint32_t i = 0; i < kBlCodeSize; i += 4) if (rd32(NV_SEC2 + 0x184) != le32(bl, i)) return "rilettura del bootloader diversa";
    wr32(NV_SEC2 + 0x1c0, (1u << 25) | 0x000);
    for (uint32_t i = 0; i < 21; i++) if (rd32(NV_SEC2 + 0x1c4) != d[i]) return "rilettura del descrittore diversa";
    return nullptr;
}

// 0.17.0: come gm200_fb_init: pagina di flush in RAM (0x100c10), pagine fittizie per i fault MMU (0x100cc8/0x100ccc,
// in VRAM come gf100_fb_oneinit: 4 KiB ciascuna, azzerate), 0x100cc4 bit 18:17 = min(0x1000 >> 16, 2) = 0
static constexpr uint32_t kFbMmuWr = 0x02120000, kFbMmuRd = 0x02121000;
static constexpr uint32_t kFbMmuWrF = 0x02140000, kFbMmuRdF = 0x02160000;   // 0.18.0: 128 KiB ciascuna
void PascalPost::acrFbInit(bool full) {
    if (!fFlushPage) {
        fFlushPage = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
                         kIODirectionInOut | kIOMemoryPhysicallyContiguous, 0x1000, 0x000000FFFFFFF000ULL);
        if (fFlushPage && fFlushPage->prepare() != kIOReturnSuccess) OSSafeReleaseNULL(fFlushPage);
        if (fFlushPage) bzero(fFlushPage->getBytesNoCopy(), 0x1000);
    }
    if (fFlushPage) {
        uint64_t pa = fFlushPage->getPhysicalSegment(0, nullptr, kIOMemoryMapperNone);   // DisableIoMapper (ANALISI_10)
        wr32(0x100c10, (uint32_t)(pa >> 8));
        putK("acr", "flush-page", (uint32_t)(pa >> 8));
    }
    if (full) {     // traccia di nouveau (TEST_25): 100cc8, 100ccc, 100cc4, 100c14, 100c80
        for (uint32_t o = 0; o < 0x40000; o += 4) vW(kFbMmuWrF + o, 0);
        OSSynchronizeIO();
        wr32(0x100cc8, kFbMmuWrF >> 8);
        wr32(0x100ccc, kFbMmuRdF >> 8);
        mask32(0x100cc4, 0x00060000, 0x00040000);
        mask32(0x100c14, 0x00040000, 0);
        mask32(0x100c80, 0x00001800, 0x00001800);
        return;
    }
    for (uint32_t o = 0; o < 0x2000; o += 4) vW(kFbMmuWr + o, 0);
    OSSynchronizeIO();
    wr32(0x100cc8, kFbMmuWr >> 8);
    wr32(0x100ccc, kFbMmuRd >> 8);
    mask32(0x100cc4, 0x00060000, 0);
}

// 0.18.0: azzera le voci ZBC 1-15 come la traccia di nouveau (TEST_25)
void PascalPost::acrLtcInit() {
    for (uint32_t i = 1; i < 16; i++) {
        mask32(0x17e338, 0xf, i);
        for (uint32_t r = 0x17e33c; r <= 0x17e348; r += 4) wr32(r, 0);
    }
    for (uint32_t i = 1; i < 16; i++) {
        mask32(0x17e338, 0xf, i); wr32(0x17e34c, 0);
        mask32(0x17e338, 0xf, i); wr32(0x17e204, 0);
    }
}

// 0.17.0: TRACEPC del falcon SEC2 (gm200_flcn_tracepc) e registri di stato, letti dopo che l'ACR si è fermato
void PascalPost::acrDiag(const char *p) {
    uint32_t tidx = rd32(NV_SEC2 + 0x148);
    uint32_t nr = (tidx & 0xff0000) >> 16;
    if (nr > 32) nr = 32;   // 0.64.0 (Linux sera-130): e2056 ha 31 entry valide; il cap a 16 ne nascondeva 15
    char tr[32 * 9 + 24]; uint32_t pos = (uint32_t)snprintf(tr, sizeof tr, "tidx %08x:", tidx);
    for (uint32_t i = 0; i < nr; i++) {
        wr32(NV_SEC2 + 0x148, i);       // 0.18.0: sp, non sp << 8
        pos += (uint32_t)snprintf(tr + pos, sizeof tr - pos, " %05x", rd32(NV_SEC2 + 0x14c));
    }
    strK(p, "tracepc", tr);
    char st[160];
    snprintf(st, sizeof st, "irqstat %08x irqmask %08x exci %08x dmactl %08x curctx %08x os %08x mb1 %08x",
             rd32(NV_SEC2 + 0x008), rd32(NV_SEC2 + 0x018), rd32(NV_SEC2 + 0x16c), rd32(NV_SEC2 + 0x10c),
             rd32(NV_SEC2 + 0x050), rd32(NV_SEC2 + 0x080), rd32(NV_SEC2 + 0x044));
    strK(p, "falcon-state", st);
}

// 0.50.0 (Linux sera-95) TEST-beta: carica il micro-ucode NON-secure, lo avvia, verifica che la CPU del falcon
// abbia caricato IMEM[0] via DMA fisica dalla PA dell'immagine e2056 (gia' in fAcrRam). Nessun boot e2056, nessun clock.
void PascalPost::acrMicroDma(const char *p) {
    uint64_t pa  = fAcrRam ? fAcrRam->getPhysicalSegment(0, nullptr, kIOMemoryMapperNone) : 0;
    uint32_t pa8 = (uint32_t)(pa >> 8);
    // 0.55.0: tolto il reset 0x3c0 di troppo (era sospettato, NON era la causa: passo-A run01 mb1=0 anche col marker).
    // 0.56.0 (passo-A run01: mb1=0 ANCHE con l'ucode-marker minimo, load-verify=Yes) => non e' il reset ne' la DMA: il
    // falcon non esegue da BOOTVEC. Il percorso e2056 che FUNZIONA (BL gira) fa il BIND dell'instance-block (acrLoadRm)
    // prima di avviare; acrMicroDma lo saltava (acrVmmBuild prepara le tabelle/instance IN MEMORIA ma NON fa il bind
    // lato-falcon). Senza bind il contesto del falcon non e' armato e STARTCPU non esegue da bootvec. Aggiungo il bind
    // IDENTICO ad acrLoadRm (TLB-inv del PDB + gm200_flcn_bind_inst -> stato5 -> stato0). Solo bind, nessun clock.
    waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
    wr32(NV_MMU_INV_PDB, (kAvPd3 >> 12) << 4);
    wr32(NV_MMU_INV_PDB_HI, 0);
    wr32(NV_MMU_INV_TRIGGER, 0x80000001);
    waitReg(NV_MMU_CTRL, 0x00008000, true, 2000);
    mask32(NV_SEC2 + 0x048, 0x1, 0x1);
    mask32(NV_SEC2 + 0x604, 0x7, 0x0);
    wr32(NV_SEC2 + 0x054, (1u << 30) | (0u << 28) | (kAvInst >> 12));
    mask32(NV_SEC2 + 0x090, 0x10000, 0x10000);
    mask32(NV_SEC2 + 0x0a4, 0x8, 0x8);
    bool bok = false;
    for (uint32_t t = 0; t < 1000 && !bok; t++) { bok = (rd32(NV_SEC2 + 0x008) & 0x8) && ((rd32(NV_SEC2 + 0x0dc) >> 12) & 7) == 5; if (!bok) IODelay(10); }
    mask32(NV_SEC2 + 0x004, 0x8, 0x8);
    mask32(NV_SEC2 + 0x058, 0x2, 0x2);
    for (uint32_t t = 0; t < 1000; t++) { if (((rd32(NV_SEC2 + 0x0dc) >> 12) & 7) == 0) break; IODelay(10); }
    uint32_t bindFin = rd32(NV_SEC2 + 0x0dc);
    bool scrubOk = !(rd32(NV_SEC2 + 0x10c) & 0x6);    // scrub gia' idle (dalla sequenza principale), nessun reset qui
    // 0.55.0 passo-A (guida utente): se acr-cfg ha anche il bit 0x400 -> ucode MINIMO di marker (nessuna DMA, non patchato),
    // per isolare caricamento/BOOTVEC/entry dalla DMA. Altrimenti (solo 0x200) -> micro-ucode v2 completo (con DMA), che va
    // patchato all'offset 0x34 (4B little-endian) = PA>>8 (0.54.0 v2: era 0x1e).
    const bool mark = (fAcrCfg & 0x400) != 0;
    const uint8_t *src = mark ? kMicroMark : kMicroDma;
    const uint32_t slen = mark ? kMicroMarkLen : kMicroDmaLen;
    uint8_t uc[104];                              // 102 (v2) arrotondato a multiplo di 4
    for (uint32_t i = 0; i < slen; i++) uc[i] = src[i];
    for (uint32_t i = slen; i < 104; i++) uc[i] = 0;
    if (!mark) { uc[0x34] = (uint8_t)(pa8);        uc[0x35] = (uint8_t)(pa8 >> 8);
                 uc[0x36] = (uint8_t)(pa8 >> 16);  uc[0x37] = (uint8_t)(pa8 >> 24); }
    // 0.57.0 (passo-A run02 kext 0.56.0: bind COMPLETO -> bind-ok=Yes, bind-stat campo[14:12]=0, MA mb1=0 e tracepc parte
    // da PC 0x00000): il falcon NON esegue dal mio BOOTVEC=0x400, parte da 0 (a 0x0 trova zeri -> deraglia). Quindi il
    // marker va caricato a IMEM 0x0 con bootvec 0. La v2-DMA resta a 0x400 (il suo xcld scrive IMEM[0], non deve toccarsi).
    // 0.58.0 (passo-B): il BL genuino di acrLoadRm GIRA (arriva a PC 0x100) caricato PIO/non-sec in CIMA alla IMEM a
    // fisico 0xfe00 con tag 0xfd e bootvec 0xfd00 (virtuale = tag<<8). Il marker con tag 0 (sia blocco 0 in 0.57, sia
    // 0x400 in 0.56) NON esegue -> tag 0/blocco 0 sospetto riservato. Carico il marker ESATTAMENTE dove gira il BL
    // genuino (stesso fisico/tag/bootvec), cambiano solo i byte di codice. Il marker non ha salti assoluti: gira ovunque.
    const uint32_t ldaddr = mark ? 0xfe00u : 0x400u;  // fisico in IMEM: marker come il BL genuino (0xfe00); v2-DMA blocco 4
    const uint32_t ldtag  = mark ? 0xfdu   : 4u;      // tag (blocco virtuale): marker come il BL genuino (0xfd)
    const uint32_t bootv  = mark ? 0xfd00u : 0x400u;  // BOOTVEC = virtuale = tag<<8 (marker 0xfd00); v2-DMA = fisico 0x400
    // carica in IMEM, NON-secure (IMEMC bit28=0)
    wr32(NV_SEC2 + 0x180, (1u << 24) | ldaddr);  // IMEMC: AINCW
    wr32(NV_SEC2 + 0x188, ldtag);                 // IMEMT: tag blocco
    for (uint32_t i = 0; i < 104; i += 4) wr32(NV_SEC2 + 0x184, le32(uc, i));
    // verifica rilettura del load dell'ucode
    uint32_t vok = 1;
    wr32(NV_SEC2 + 0x180, (1u << 25) | ldaddr);  // IMEMC: AINCR (lettura)
    for (uint32_t i = 0; i < 104; i += 4) if (rd32(NV_SEC2 + 0x184) != le32(uc, i)) vok = 0;
    // 0.53.0 (TEST_89 run03: dmactl=0x1 nonostante il micro-ucode scriva DMACTL=0): snapshot PRIMA dello STARTCPU
    // dei registri FBIF/DMA che il micro-ucode poi scrive -> confronto col post-halt per capire se le sue scritture
    // sono rimaste (writes stuck -> problema nella xcld) o no (scartate -> privilegio del falcon NS). Sole letture.
    uint32_t fbifPre = rd32(NV_SEC2 + 0x624), dmactlPre = rd32(NV_SEC2 + 0x10c), transcfgPre = rd32(NV_SEC2 + 0x610);
    // avvio
    wr32(NV_SEC2 + 0x040, 0);                     // MAILBOX0 = 0 (azzera)
    wr32(NV_SEC2 + 0x044, 0);                     // 0.54.0: MAILBOX1 = 0 (azzera, per i marcatori di progresso dell'ucode v2)
    // 0.59.0 (passo-B': l'UNICA differenza col percorso genuino che GIRA era l'arm HS pre-STARTCPU). Il boot genuino
    // (riga ~2816) scrive reg falcon 0x164=0x102ff PRIMA di STARTCPU: "arm pre-ingresso-sicuro HS famiglia-A, lo
    // scrive l'HOST". Senza, cpuctl=0x00 (falcon non armato, STARTCPU no-op). Lo aggiungo e rileggo.
    wr32(NV_SEC2 + 0x164, 0x102ff);               // arm HS pre-STARTCPU (come il boot e2056 genuino)
    uint32_t arm164 = rd32(NV_SEC2 + 0x164);
    wr32(NV_SEC2 + 0x104, bootv);                 // BOOTVEC (marker: 0xfd00 come il BL genuino; v2-DMA: 0x400)
    wr32(NV_SEC2 + 0x100, 0x2);                   // CPUCTL = STARTCPU
    uint32_t mb = 0; bool done = false;
    for (uint32_t t = 0; t < 50000; t++) { mb = rd32(NV_SEC2 + 0x040); if (mb == 0xd1) { done = true; break; } IODelay(100); }
    uint32_t cpu = rd32(NV_SEC2 + 0x100), sm = rd32(NV_SEC2 + 0x240) & 0x3;
    // rileggi IMEM[0..0x10] (atteso w0 = 0x004000d0 = prima istruzione dello stub e2056)
    wr32(NV_SEC2 + 0x180, (1u << 25) | (mark ? ldaddr : 0x000u));   // AINCR: marker rilegge da dove l'ha caricato
    uint32_t w0 = rd32(NV_SEC2 + 0x184), w1 = rd32(NV_SEC2 + 0x184),
             w2 = rd32(NV_SEC2 + 0x184), w3 = rd32(NV_SEC2 + 0x184);
    strK(p, "microdma-mode", mark ? "marker" : "dma");     // 0.55.0: quale ucode e' girato (passo-A marker vs v2 DMA)
    putK(p, "microdma-arm164", arm164);                     // 0.59.0: readback dell'arm HS 0x164 (atteso 0x102ff)
    putK(p, "microdma-bind-stat", bindFin);                 // 0.56.0: bind-stat finale (atteso campo[14:12]=0 = bind completo)
    strK(p, "microdma-bind-ok", bok ? "Yes" : "No");        // 0.56.0: stato5 raggiunto durante il bind
    putK(p, "microdma-pa8", pa8);
    putK(p, "microdma-img-ram-page", (uint32_t)(pa >> 12));
    strK(p, "microdma-scrub-ok", scrubOk ? "Yes" : "No");   // 0.51.0: fine scrub IMEM/DMEM prima del load
    strK(p, "microdma-load-verify", vok ? "Yes" : "No");
    strK(p, "microdma-done", done ? "Yes" : "No");
    putK(p, "microdma-mbox0", mb);
    putK(p, "microdma-cpuctl", cpu);
    putK(p, "microdma-sec-mode", sm);
    putK(p, "microdma-w0", w0); putK(p, "microdma-w1", w1);
    putK(p, "microdma-w2", w2); putK(p, "microdma-w3", w3);
    // 0.52.0 (TEST_89 run02: done=No, cpuctl=0x12 halt a meta'): localizza DOVE/PERCHE' si ferma il micro-ucode.
    // exci (0x16c) = causa eccezione del falcon; acrDiag emette tracepc (PC recenti da 0x148/0x14c) + falcon-state
    // (irqstat/irqmask/exci/dmactl/curctx/os/mb1). La CPU e' in halt => trace congelato, sola lettura, nessun clock.
    putK(p, "microdma-exci", rd32(NV_SEC2 + 0x16c));
    // 0.53.0: post-halt dei 3 registri (atteso se le scritture del micro-ucode sono rimaste: fbif=0x80, dmactl=0, transcfg=5)
    putK(p, "microdma-fbif-pre", fbifPre);      putK(p, "microdma-fbif-post", rd32(NV_SEC2 + 0x624));
    putK(p, "microdma-dmactl-pre", dmactlPre);  putK(p, "microdma-dmactl-post", rd32(NV_SEC2 + 0x10c));
    putK(p, "microdma-transcfg-pre", transcfgPre); putK(p, "microdma-transcfg-post", rd32(NV_SEC2 + 0x610));
    acrDiag(p);
}

void PascalPost::acrTest(volatile uint8_t *bar1, bool cmpOk) {
    const char *P = "acr";
    bool pio = testEnabled("-ppostacrpio");                 // variante A (0.15.0); altrimenti variante B
    bool rm  = testEnabled("-ppostacrrm");                  // 0.35.0: ACR di RM e2056 (proprio bootloader, caric. PIO, bootvec 0)
    fMt = testEnabled("-ppostmt");
    fOpening = testEnabled("-ppostcpopen");
    bool cp = fMt || fOpening || testEnabled("-ppostcp");
    bool grch = cp || testEnabled("-ppostgrch");
    bool golden = grch || testEnabled("-ppostgolden");
    bool fecs = golden || testEnabled("-ppostfecs");
    bool pmuDry = testEnabled("-ppostpmudry");               // 0.31.0 (ANALISI_43): prova a vuoto bootstrap PMU
    if (!testEnabled("-ppostacr") && !pio && !fecs && !pmuDry && !rm) { if (!fCmdFlag) setProperty("PS-acr-enabled", "No"); return; }
    setProperty("PS-acr-enabled", "Yes");
    strK(P, "variant", rm ? "RM (e2056, BL-RM k2195, desc84 v2)" : pio ? "A (PIO)" : (fAcrCfg & 0x80000) ? "TEST 98 Ramo B (i) + FIX-transcfg(6): come TEST 97 + dump loader_config_v1 @DMEM0/FBIF e wr SEC2 FBIF_TRANSCFG(6)=0x4 & FBIF_CTL bit7 PRIMA di STARTCPU, per sbloccare la DMA del codice LS dalla WPR (Linux sera-158)" : (fAcrCfg & 0x40000) ? "TEST 97 Ramo B (i): WPR 3-LSF valido FIX-CMAC (GR lazy=1) + STARTCPU RTOS SEC2 senza args + INIT msgq + BOOTSTRAP_FALCON FECS(2)/GPCCS(3) -> LSMODE (Linux sera-156)" : (fAcrCfg & 0x10000) ? ((fAcrCfg & 0x20000) ? "Stadio B-lazy FIX-CMAC (WPR 3-LSF, FECS data_size=0xb00 corretto sera-151; GR lazy=1 per isolare il CMAC dal bootstrap: atteso mbox0=0, SEC2 LS)" : "Stadio B-lazy (WPR 3-LSF SEC2+FECS+GPCCS, lazy=0, HS ACR bootstrappa i GR al load, no STARTCPU/msgq - Linux sera-149)") : (fAcrCfg & 0x8000) ? "Stadio B (A1 WPR 1-LSF + STARTCPU RTOS SEC2 + INIT msgq EMEM)" : (fAcrCfg & 0x4000) ? "A1 (nouveau ucode_load, WPR + 1 LSF SEC2 RTOS)" : (fAcrCfg & 0x2000) ? "A0 (nouveau ucode_load, WPR minima, mbox0=0)" : "B (bootloader + DMA)");
    int blSlot = fwSlot("nvidia/gp102/acr/bl.bin");
    const uint8_t *blf = (blSlot >= 0 && fFw[blSlot]) ? (const uint8_t *)fFw[blSlot]->getBytesNoCopy() : nullptr;
    fV = (volatile uint32_t *)bar1;
    // 0.34.0 (indirizzo-tollerante): l'ombra resta FISSA a fAcrBase (allineata 1 MiB, vincolo finestra PRAMIN); la
    // WPR la DICHIARA il blob (code_dma_base nei descrittori), non piu' un'euristica sulla dimensione del pacchetto.
    // aWpr e aHalf vengono ricavati dal 1o falcon nel blocco di precheck sotto (aHalf = aWpr - aSh, tra 0x40000 e
    // 0x80000) e validati. Cosi' funzionano sia i blob a aSh+0x40000 sia a aSh+0x80000, senza regressioni.
    // (0.32.0 sceglieva aHalf dalla dimensione: sbagliava col PMU reale, piccolo ma costruito per aSh+0x80000.)
    fAcrBase = (fAcrCfg & 0x40) ? 0xFFE00000u : kAcrShadow;
    const uint32_t aSh = fAcrBase;
    uint32_t aWpr = 0, aHalf = 0;
    const char *fail = nullptr;
    int slot = fwSlot("nvidia/gp102/acr/ucode_load.bin");
    const uint8_t *fw = (slot >= 0 && fFw[slot]) ? (const uint8_t *)fFw[slot]->getBytesNoCopy() : nullptr;
    // 0.70.0 (Linux sera-139/143, Stadio A1): WPR con UN LSF reale = il SEC2 RTOS. Firmware aggiuntivi gp102/sec2:
    //   image.bin (99072B, RTOS) a WPR 0x1000 + sig.bin (192B, firma LSF) dentro lsb_header a WPR 0x300.
    int a1ImgSlot = (fAcrCfg & 0x14000) ? fwSlot("nvidia/gp102/sec2/image.bin") : -1;   // 0.73.0: anche B-lazy (0x10000) usa il LSF SEC2
    const uint8_t *a1Img = (a1ImgSlot >= 0 && fFw[a1ImgSlot]) ? (const uint8_t *)fFw[a1ImgSlot]->getBytesNoCopy() : nullptr;
    int a1SigSlot = (fAcrCfg & 0x14000) ? fwSlot("nvidia/gp102/sec2/sig.bin") : -1;
    const uint8_t *a1Sig = (a1SigSlot >= 0 && fFw[a1SigSlot]) ? (const uint8_t *)fFw[a1SigSlot]->getBytesNoCopy() : nullptr;
    // 0.73.0 Stadio B-lazy (Linux sera-149): WPR con 3 LSF = SEC2(id7)+FECS(id2)+GPCCS(id3), tutti lazy_bootstrap=0.
    //   FECS/GPCCS img costruite da bl+inst+data (gp107/gr/*). L'HS ACR (ucode_load) li bootstrappa al load.
    const bool bLazy = (fAcrCfg & 0x10000) != 0;
    int fecsBlSlot   = bLazy ? fwSlot("nvidia/gp107/gr/fecs_bl.bin")   : -1;
    int fecsInstSlot = bLazy ? fwSlot("nvidia/gp107/gr/fecs_inst.bin") : -1;
    int fecsDataSlot = bLazy ? fwSlot("nvidia/gp107/gr/fecs_data.bin") : -1;
    int fecsSigSlot  = bLazy ? fwSlot("nvidia/gp107/gr/fecs_sig.bin")  : -1;
    int gpccsBlSlot  = bLazy ? fwSlot("nvidia/gp107/gr/gpccs_bl.bin")  : -1;
    int gpccsInstSlot= bLazy ? fwSlot("nvidia/gp107/gr/gpccs_inst.bin"): -1;
    int gpccsDataSlot= bLazy ? fwSlot("nvidia/gp107/gr/gpccs_data.bin"): -1;
    int gpccsSigSlot = bLazy ? fwSlot("nvidia/gp107/gr/gpccs_sig.bin") : -1;
    const uint8_t *fecsBl  = (fecsBlSlot  >= 0 && fFw[fecsBlSlot])  ? (const uint8_t *)fFw[fecsBlSlot]->getBytesNoCopy()  : nullptr;
    const uint8_t *fecsInst= (fecsInstSlot>= 0 && fFw[fecsInstSlot])? (const uint8_t *)fFw[fecsInstSlot]->getBytesNoCopy(): nullptr;
    const uint8_t *fecsData= (fecsDataSlot>= 0 && fFw[fecsDataSlot])? (const uint8_t *)fFw[fecsDataSlot]->getBytesNoCopy(): nullptr;
    const uint8_t *fecsSig = (fecsSigSlot >= 0 && fFw[fecsSigSlot]) ? (const uint8_t *)fFw[fecsSigSlot]->getBytesNoCopy() : nullptr;
    const uint8_t *gpccsBl  = (gpccsBlSlot  >= 0 && fFw[gpccsBlSlot])  ? (const uint8_t *)fFw[gpccsBlSlot]->getBytesNoCopy()  : nullptr;
    const uint8_t *gpccsInst= (gpccsInstSlot>= 0 && fFw[gpccsInstSlot])? (const uint8_t *)fFw[gpccsInstSlot]->getBytesNoCopy(): nullptr;
    const uint8_t *gpccsData= (gpccsDataSlot>= 0 && fFw[gpccsDataSlot])? (const uint8_t *)fFw[gpccsDataSlot]->getBytesNoCopy(): nullptr;
    const uint8_t *gpccsSig = (gpccsSigSlot >= 0 && fFw[gpccsSigSlot]) ? (const uint8_t *)fFw[gpccsSigSlot]->getBytesNoCopy() : nullptr;
    int slotRm = rm ? fwSlot("nvidia/gp107/acr_rm/e2056.bin") : -1;   // 0.35.0: immagine RAW dell'ACR di RM
    const uint8_t *fwRm = (slotRm >= 0 && fFw[slotRm]) ? (const uint8_t *)fFw[slotRm]->getBytesNoCopy() : nullptr;
    int slotBlRm = rm ? fwSlot("nvidia/gp107/acr_rm/bl_rm.bin") : -1;   // 0.44.0: bootloader SEC2-HS di RM (bl_imgk2195, Linux sera-77)
    const uint8_t *blRm = (slotBlRm >= 0 && fFw[slotBlRm]) ? (const uint8_t *)fFw[slotBlRm]->getBytesNoCopy() : nullptr;
    uint32_t pmc = rd32(NV_PMC_ENABLE), vprSaved = rd32(NV_PFB_VPR_INFO), ws = 0, wl = 0;
    wprRange(&ws, &wl);
    putK(P, "wpr-start-before", ws); putK(P, "wpr-end-before", wl);
    if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) fail = "POST non fatto";
    else if (!cmpOk) fail = "confronto BAR1/PRAMIN non 6/6";
    else if (rm && (!fwRm || fFw[slotRm]->getLength() != kE2056Img || le32(fwRm, 0x100) != 0x3dfc30f4u))
        fail = "e2056 (ACR di RM) non caricato o inatteso (pascalctl fw-tutti)";   // stub HS f430fc3d.. @0x100 (LE 0x3dfc30f4)
    else if (!rm && (!fw || fFw[slot]->getLength() != 17152 || le32(fw, 0) != 0x000010de)) fail = "acr/ucode_load non caricato (pascalctl fw-tutti)";
    else if (!fWpr && !(fAcrCfg & 0x16000)) fail = "pacchetto WPR non caricato (pascalctl wpr)";   // 0.69.0 (Linux sera-138, Stadio A0): bit 0x2000 costruisce una WPR MINIMA in-kext (solo terminatore 0xFFFFFFFF, zero LSF) -> non serve il pacchetto WPR. 0.70.0 (Stadio A1, bit 0x4000): WPR + 1 LSF SEC2. 0.73.0 (Stadio B-lazy, bit 0x10000): WPR + 3 LSF, tutto in-kext.
    else if ((fAcrCfg & 0x14000) && (!a1Img || fFw[a1ImgSlot]->getLength() != 99072 || !a1Sig || fFw[a1SigSlot]->getLength() != 192))
        fail = "sec2 image.bin/sig.bin non caricati (pascalctl fw-tutti)";   // 0.70.0 Stadio A1 / 0.73.0 B-lazy: LSF SEC2 RTOS
    else if (bLazy && (!fecsBl || fFw[fecsBlSlot]->getLength() != 576 || !fecsInst || fFw[fecsInstSlot]->getLength() != 22879 ||
                       !fecsData || fFw[fecsDataSlot]->getLength() != 2756 || !fecsSig || fFw[fecsSigSlot]->getLength() != 192 ||
                       !gpccsBl || fFw[gpccsBlSlot]->getLength() != 576 || !gpccsInst || fFw[gpccsInstSlot]->getLength() != 12587 ||
                       !gpccsData || fFw[gpccsDataSlot]->getLength() != 2100 || !gpccsSig || fFw[gpccsSigSlot]->getLength() != 192))
        fail = "firmware gr fecs/gpccs (bl/inst/data/sig) non caricati (pascalctl fw-tutti)";   // 0.73.0 Stadio B-lazy: LSF FECS(id2)+GPCCS(id3)
    else if (!pio && !rm && (!blf || fFw[blSlot]->getLength() != 1280 || le32(blf, 0) != 0x000010de ||
                      le32(blf, 0x100) != kBlTag || le32(blf, 0x10c) != kBlCodeSize || le32(blf, 0x108) != 0))
        fail = "acr/bl non caricato o inatteso (pascalctl fw-tutti)";   // variante B (nouveau): bl.bin generico
    else if (rm && kRm36_VIAVMM && (!blRm || fFw[slotBlRm]->getLength() != 768 || le32(blRm, 0) != 0x004000d0u))
        fail = "bl_rm (bootloader SEC2-HS di RM) non caricato o inatteso (pascalctl fw-tutti)";   // 0.44.0: BL di RM, magic falcon d0004000
    else if (pmc & kSec2Pmc) fail = "SEC2 già acceso (serve pascalctl reset)";
    else if (ws < wl) fail = "WPR già configurata (serve pascalctl reset)";
    else if (vprScrubRequired()) fail = "VPR bloccata (prima pascalctl test scrub)";
    wr32(NV_PFB_VPR_INFO, vprSaved);
    if (!fail && (fAcrCfg & 0x16000)) {   // 0.69.0 A0 / 0.70.0 A1 / 0.73.0 B-lazy: WPR costruita in-kext -> indirizzo FISSATO (ombra a aSh, WPR a aSh+0x40000), nessuna derivazione dal blob
        aHalf = kAcrHalf; aWpr = aSh + aHalf;
    } else if (!fail) {    // 0.34.0: la WPR la dichiara il blob. Ricavo aWpr/aHalf dal 1o falcon, poi verifico che TUTTI coincidano.
        const uint8_t *w = (const uint8_t *)fWpr->getBytesNoCopy();
        uint32_t wn = fWpr->getLength();
        // primo falcon: code_dma_base -> indirizzo WPR dichiarato. L'ombra e' fissa a aSh; la WPR sta un 'aHalf' sopra
        // (aWpr = aSh + aHalf), con aHalf 0x40000 (256 KiB) o 0x80000 (512 KiB) per tenere aSh allineata a 1 MiB.
        if (wn < 24 || le32(w, 0) == 0xffffffffu) fail = "pacchetto WPR vuoto";
        else {
            uint32_t lsb0 = le32(w, 4), bo0 = lsb0 + 240 <= wn ? le32(w, lsb0 + 212) : wn;
            if (bo0 > wn || wn - bo0 < 76) fail = "pacchetto WPR incoerente";
            else {
                uint32_t cb0 = le32(w, bo0 + 0x24);
                for (uint32_t h = kAcrHalf; h <= 0x80000u && !aHalf; h <<= 1)
                    if ((cb0 & ~(h - 1)) == aSh + h) { aHalf = h; aWpr = aSh + h; }
                if (!aHalf) fail = "indirizzo WPR del blob non gestito (atteso aSh+0x40000 o aSh+0x80000)";
                else if (wn > aHalf) fail = "pacchetto WPR piu' grande della meta' WPR";
            }
        }
        for (uint32_t o = 0; !fail && o + 24 <= wn && le32(w, o) != 0xffffffffu; o += 24) {
            uint32_t lsb = le32(w, o + 4), bo = lsb + 240 <= wn ? le32(w, lsb + 212) : wn;
            if (bo > wn || wn - bo < 76) { fail = "pacchetto WPR incoerente"; break; }
            uint32_t cb = le32(w, bo + 0x24), db = le32(w, bo + 0x24 + 28);
            if ((cb & ~(aHalf - 1)) != aWpr || (db & ~(aHalf - 1)) != aWpr) { fail = "pacchetto WPR per un altro indirizzo"; break; }
        }
    }

    // intestazioni HS (come scrubTest, valori attesi da analizza_hs_01.py). Per rm (e2056) l'immagine e' RAW: niente header nvfw.
    uint32_t dataOff = 0, sigProd = 0, loc = 0;
    if (!fail && !rm) {
        uint32_t hdrOff = le32(fw, 12); dataOff = le32(fw, 16);
        uint32_t lh = le32(fw, hdrOff + 24);
        loc = le32(fw, le32(fw, hdrOff + 16));
        sigProd = le32(fw, hdrOff + 8) + le32(fw, le32(fw, hdrOff + 20));
        if (hdrOff != 0x100 || dataOff != 0x200 || le32(fw, 20) != kAcrImg || le32(fw, hdrOff + 12) != 16 ||
            loc != 0x3820 || sigProd + 16 > 17152 || le32(fw, lh) != 0 || le32(fw, lh + 4) != 0x100 ||
            le32(fw, lh + 8) != kAcrDesc || le32(fw, lh + 12) != 0x1000 || le32(fw, lh + 16) != 1 ||
            le32(fw, lh + 20) != 0x100 || le32(fw, lh + 24) != 0x2800) fail = "intestazione ACR inattesa";
    }
    if (!fail && (fecs || pmuDry) && (fAcrCfg & 0x18) != 0x18) fail = "test fecs/pmu-dry richiede acr-cfg 0x1f8";
    if (fail) {
        strK(P, "precheck", fail); strK(P, "result", "non eseguito"); PSLOG("ACR: %s", fail);
        if (fecs) strK("fecs", "result", "non eseguito (ACR)");
        if (golden) strK("golden", "result", "non eseguito (ACR)");
        if (grch) strK("grch", "result", "non eseguito (ACR)");
        if (cp) strK(fMt ? "mt" : "cp", "result", "non eseguito (ACR)");
        if (pmuDry) strK("pmu", "result", "non eseguito (ACR)");
        return;
    }
    strK(P, "precheck", "ok");

    uint32_t imgSz   = rm ? kE2056Img : kAcrImg;
    uint32_t descBase = rm ? kE2056DescBase : kAcrDesc;     // 0.64.0: rm base 0x1000 -> wpr_region_id a DMEM 0x210 = img 0x1210 (fix sera-129)
    uint8_t *img = (uint8_t *)IOMalloc(imgSz);
    if (!img) { strK(P, "result", "memoria"); return; }
    if (rm) {
        for (uint32_t i = 0; i < kE2056Img; i++) img[i] = fwRm[i];                       // immagine RAW di e2056
        for (uint32_t i = 0; i < 16; i++) img[kE2056SigPatchLoc + i] = kE2056SigProd[i]; // (A) patch_loc 0x1710 + (B) firma PROD tag 0x3d (correzione 0.43.0/sera-69)
    } else {
        for (uint32_t i = 0; i < kAcrImg; i++) img[i] = fw[dataOff + i];
        for (uint32_t i = 0; i < 16; i++) img[loc + i] = fw[sigProd + i];           // firma di produzione (Test 17)
    }
    // gp102_acr_load_setup: descrittore flcn_acr_desc_v1 nella DMEM (campi identici; per rm cambia solo la base)
    wrLe32(img, descBase + 0x210, 1);                       // wpr_region_id
    wrLe32(img, descBase + 0x21c, 2);                       // regions.no_regions
    wrLe32(img, descBase + 0x220, aWpr >> 8);            // region_props[0].start_addr
    wrLe32(img, descBase + 0x224, (aWpr + aHalf) >> 8);
    wrLe32(img, descBase + 0x228, 1);                       // region_id
    wrLe32(img, descBase + 0x22c, 0xf);                     // read_mask
    wrLe32(img, descBase + 0x230, 0xc);                     // write_mask
    wrLe32(img, descBase + 0x234, 0x2);                     // client_mask
    wrLe32(img, descBase + 0x238, aSh >> 8);         // shadow_mem_start_addr
    if (fAcrCfg & 0x1) {   // nvgpu gp106_acr_patch_wpr_info_to_ucode: 1 regione, maschere non impostate, blob
        wrLe32(img, descBase + 0x21c, 1);
        wrLe32(img, descBase + 0x22c, 0); wrLe32(img, descBase + 0x230, 0); wrLe32(img, descBase + 0x234, 0);
        wrLe32(img, descBase + 0x214, 0);                   // wpr_offset
    }
    if (fAcrCfg & 0x3) {   // nonwpr_ucode_blob_size / _start (= ucode_blob_size / ucode_blob_base)
        wrLe32(img, descBase + 0x258, aHalf);
        wrLe32(img, descBase + 0x260, aSh); wrLe32(img, descBase + 0x264, 0);
    }
    put32("PS-acr-cfg-used", fAcrCfg);

    // §5.2 ombra e WPR in VRAM (memoria azzerata come nvkm_memory_new(..., zero = true))
    if (fAcrCfg & 0x40) praminWindow(aSh);                  // 512 KiB dentro una finestra da 1 MiB
    bool shadowOk = true;
    if (fAcrCfg & 0x4000) {   // 0.70.0 Stadio A1 (Linux sera-139/143): WPR con UN LSF reale = il SEC2 RTOS.
        // Layout (gp102_acr_wpr_layout, offset rel. a wpr_start; costruito all'OMBRA aSh, l'HS copia ombra->WPR):
        //   0x00000 wpr_header_v1[0] (SEC2, 24B) | 0x00018 wpr_header_v1[1] = terminatore 0xFFFFFFFF
        //   0x00300 lsb_header_v1 = sig.bin(192B) + lsb_header_tail(48B) | 0x01000 image.bin(99072B)
        //   0x19300 bld loader_config_v1 (56B, code/data/overlay_dma_base ASSOLUTI = aWpr+off, Linux sera-162: immagine v0)
        for (uint32_t o = 0; o < 2 * aHalf; o += 4) sW(aSh + o, 0);          // azzera tutto (nvkm_memory zero=true)
        // wpr_header_v1[0] @0x000 (6xu32): SEC2 id7, lsb 0x300, owner7, lazy0, bin_version1, status1(COPY)
        sW(aSh + 0x00, 7); sW(aSh + 0x04, 0x300); sW(aSh + 0x08, 7);
        sW(aSh + 0x0c, 0); sW(aSh + 0x10, 1);     sW(aSh + 0x14, 1);
        sW(aSh + 0x18, 0xffffffffu);                                          // wpr_header_v1[1] = terminatore
        // lsb_header_v1 @0x300: 192B di sig.bin verbatim (lsf_signature_v1, contiene id7@+0x48, ver1@+0x50)
        for (uint32_t i = 0; i < 192; i += 4) sW(aSh + 0x300 + i, le32(a1Sig, i));
        // lsb_header_tail @0x3C0 (12xu32), valori da desc.bin + formule lsfw.c (Linux sera-139 §3c)
        uint32_t lt = aSh + 0x3C0;
        sW(lt + 0x00, 0x1000);  sW(lt + 0x04, 0x5400);  sW(lt + 0x08, 0x12F00); sW(lt + 0x0c, 0x200);
        sW(lt + 0x10, 0xfe00);  sW(lt + 0x14, 0x19300); sW(lt + 0x18, 0x100);   sW(lt + 0x1c, 0x800);
        sW(lt + 0x20, 0x1d38);  sW(lt + 0x24, 0x5400);  sW(lt + 0x28, 0x5420);  sW(lt + 0x2c, 0);
        // image.bin @0x1000 (99072B = 0x18300) verbatim
        for (uint32_t i = 0; i < 99072; i += 4) sW(aSh + 0x1000 + i, le32(a1Img, i));
        // 0.79.0 (Linux sera-162): l'immagine SEC2 e' v0 (bootloader @0xfe00) -> pretende loader_config_v1 (56B),
        // NON flcn_bl_dmem_desc_v2 (84B). Scrivendo 84B il bootloader v0 leggeva dma_idx@+0x04 e code_dma_base@+0x08
        // dai byte 'reserved' (=0) -> DMA base 0/idx 0 -> fault 0x04c=0x3 -> spin 0xff1a (TEST 98).
        // bld loader_config_v1 @0x19300 (56B __packed). reserved[0x00] gia' 0.
        uint32_t bd = aSh + 0x19300;
        sW(bd + 0x04, 6);                    // dma_idx = FALCON_SEC2_DMAIDX_UCODE (aperture VRAM fisica)
        sW(bd + 0x08, aWpr + 0x1200); sW(bd + 0x0c, 0);   // code_dma_base u64 = ASSOLUTO aWpr+0x1200
        sW(bd + 0x10, 0x18100);              // code_size_total (app_size v0)
        sW(bd + 0x14, 0x1d38);               // code_size_to_load (non_sec_code_size v0)
        sW(bd + 0x18, 0x600);                // code_entry_point (app_imem_entry v0)
        sW(bd + 0x1c, aWpr + 0x6400); sW(bd + 0x20, 0);   // data_dma_base u64 = ASSOLUTO aWpr+0x6400
        sW(bd + 0x24, 0x5420);               // data_size
        sW(bd + 0x28, aWpr + 0x1200); sW(bd + 0x2c, 0);   // overlay_dma_base u64 = code_dma_base
        sW(bd + 0x30, 1);                    // argc
        sW(bd + 0x34, 0x01000000u);          // argv = emem_addr SEC2 (costante HW, NON patchato)
        OSSynchronizeIO();
        shadowOk = (sR(aSh) == 7 && sR(aSh + 0x18) == 0xffffffffu && sR(aSh + 0x1000) == le32(a1Img, 0)
                    && sR(bd + 0x08) == aWpr + 0x1200);
    } else if (fAcrCfg & 0x10000) {   // 0.73.0 Stadio B-lazy (Linux sera-149): WPR con 3 LSF (SEC2 id7 + FECS id2 + GPCCS id3),
        // tutti lazy_bootstrap=0 -> l'HS ACR bootstrappa FECS/GPCCS al load (niente SEC2-RTOS/STARTCPU/msgq).
        // Layout gp102_acr_wpr_layout (offset rel. wpr_start; costruito all'OMBRA aSh, l'HS copia ombra->WPR):
        //   headers 0x000 SEC2 | 0x018 FECS | 0x030 GPCCS | 0x048 terminatore 0xFFFFFFFF
        //   SEC2  lsb 0x00300  img 0x01000(99072)  bld 0x19300 (loader_config_v1 56B, immagine v0, sera-162)
        //   FECS  lsb 0x19400  img 0x1a000(0x6600) bld 0x20600 (flcn_bl_dmem_desc_v1 76B)
        //   GPCCS lsb 0x20700  img 0x21000(0x3c00) bld 0x24c00 (flcn_bl_dmem_desc_v1 76B)
        for (uint32_t o = 0; o < 2 * aHalf; o += 4) sW(aSh + o, 0);          // azzera tutto (nvkm_memory zero=true)
        // 0.74.0 CONTROLLO (sera-149-reply): bit modificatore 0x20000 -> lazy_bootstrap=1 sui SOLI header FECS/GPCCS
        // (SEC2 resta lazy=0, come nouveau). 0x10000 da solo = grLazy 0 = comportamento 0.73.0 (lazy=0 su tutti).
        // lazy=1 -> l'HS ACR NON tenta di eager-bootstrappare i GR (verifica che l'errore 11 sparisca).
        const uint32_t grLazy = (fAcrCfg & 0x20000) ? 1u : 0u;
        // 3x wpr_header_v1 (6xu32) + terminatore. lazy_bootstrap(+0x0c): SEC2=0, FECS/GPCCS=grLazy
        sW(aSh+0x00, 7); sW(aSh+0x04, 0x300);    sW(aSh+0x08, 7); sW(aSh+0x0c, 0);      sW(aSh+0x10, 1); sW(aSh+0x14, 1);  // SEC2 id7 status1
        sW(aSh+0x18, 2); sW(aSh+0x1c, 0x19400); sW(aSh+0x20, 7); sW(aSh+0x24, grLazy); sW(aSh+0x28, 2); sW(aSh+0x2c, 1);  // FECS id2 status1
        sW(aSh+0x30, 3); sW(aSh+0x34, 0x20700); sW(aSh+0x38, 7); sW(aSh+0x3c, grLazy); sW(aSh+0x40, 2); sW(aSh+0x44, 1);  // GPCCS id3 status1
        sW(aSh+0x48, 0xffffffffu);                                           // terminatore
        // --- SEC2 LSF (= A1) ---
        for (uint32_t i = 0; i < 192; i += 4) sW(aSh + 0x300 + i, le32(a1Sig, i));
        { uint32_t lt = aSh + 0x3C0;
          sW(lt+0x00,0x1000); sW(lt+0x04,0x5400); sW(lt+0x08,0x12F00); sW(lt+0x0c,0x200);
          sW(lt+0x10,0xfe00); sW(lt+0x14,0x19300); sW(lt+0x18,0x100);  sW(lt+0x1c,0x800);
          sW(lt+0x20,0x1d38); sW(lt+0x24,0x5400); sW(lt+0x28,0x5420);  sW(lt+0x2c,0); }
        for (uint32_t i = 0; i < 99072; i += 4) sW(aSh + 0x1000 + i, le32(a1Img, i));
        { uint32_t bd = aSh + 0x19300;                        // 0.79.0 loader_config_v1 (56B, immagine v0, Linux sera-162)
          sW(bd+0x04, 6);                                     // dma_idx SEC2 = 6
          sW(bd+0x08, aWpr + 0x1200); sW(bd+0x0c, 0);         // code_dma_base ASSOLUTO
          sW(bd+0x10, 0x18100); sW(bd+0x14, 0x1d38); sW(bd+0x18, 0x600);   // code_size_total / to_load / entry
          sW(bd+0x1c, aWpr + 0x6400); sW(bd+0x20, 0);         // data_dma_base ASSOLUTO
          sW(bd+0x24, 0x5420);                                // data_size
          sW(bd+0x28, aWpr + 0x1200); sW(bd+0x2c, 0);         // overlay_dma_base = code_dma_base
          sW(bd+0x30, 1); sW(bd+0x34, 0x01000000u); }         // argc / argv
        // --- FECS/GPCCS img costruite (bl[0x40:0x140] + inst + data) in un buffer azzerato, poi a word nell'ombra ---
        bool grOk = true;
        { uint8_t *fi = (uint8_t *)IOMalloc(0x6600);          // FECS img
          if (!fi) grOk = false; else {
            memset(fi, 0, 0x6600);
            memcpy(fi + 0x0000, fecsBl + 0x40, 0x100);        // bl code (0x40..0x140)
            memcpy(fi + 0x0100, fecsInst, 22879);             // inst
            memcpy(fi + 0x5b00, fecsData, 2756);              // data
            for (uint32_t i = 0; i < 0x6600; i += 4) sW(aSh + 0x1a000 + i, le32(fi, i));
            IOFree(fi, 0x6600); } }
        { uint8_t *gi = (uint8_t *)IOMalloc(0x3c00);          // GPCCS img
          if (!gi) grOk = false; else {
            memset(gi, 0, 0x3c00);
            memcpy(gi + 0x0000, gpccsBl + 0x40, 0x100);
            memcpy(gi + 0x0100, gpccsInst, 12587);
            memcpy(gi + 0x3300, gpccsData, 2100);
            for (uint32_t i = 0; i < 0x3c00; i += 4) sW(aSh + 0x21000 + i, le32(gi, i));
            IOFree(gi, 0x3c00); } }
        // FECS lsb (sig 192B @0x19400 + tail @0x194C0), flags=0
        // 0.75.0 FIX (Linux sera-151 audit §2b/§2c): data_size (tail+0x08) = app_size+bootloader_size-ucode_size
        //   = 0x6500+0x100-0x5b00 = 0xb00 (era 0xa00, mancava +bootloader_size). Il CMAC DATA dell'HS usa data_size:
        //   con 0xa00 validava 0x100B in meno -> ACR_ERROR_LS_SIG_VERIF_FAIL (mbox0=0x0b). GPCCS era gia' 0x900 corretto.
        for (uint32_t i = 0; i < 192; i += 4) sW(aSh + 0x19400 + i, le32(fecsSig, i));
        { uint32_t lt = aSh + 0x194C0;
          sW(lt+0x00,0x1a000); sW(lt+0x04,0x5b00); sW(lt+0x08,0xb00);  sW(lt+0x0c,0x100);
          sW(lt+0x10,0x5c00);  sW(lt+0x14,0x20600); sW(lt+0x18,0x100); sW(lt+0x1c,0x100);
          sW(lt+0x20,0x5a00);  sW(lt+0x24,0x5b00);  sW(lt+0x28,0xb00); sW(lt+0x2c,0); }
        // GPCCS lsb (sig 192B @0x20700 + tail @0x207C0), flags=0x08 FORCE_PRIV_LOAD
        for (uint32_t i = 0; i < 192; i += 4) sW(aSh + 0x20700 + i, le32(gpccsSig, i));
        { uint32_t lt = aSh + 0x207C0;
          sW(lt+0x00,0x21000); sW(lt+0x04,0x3300); sW(lt+0x08,0x900);  sW(lt+0x0c,0x100);
          sW(lt+0x10,0x3400);  sW(lt+0x14,0x24c00); sW(lt+0x18,0x100); sW(lt+0x1c,0x100);
          sW(lt+0x20,0x3200);  sW(lt+0x24,0x3300);  sW(lt+0x28,0x900); sW(lt+0x2c,0x08); }
        // FECS bld @0x20600 flcn_bl_dmem_desc_v1 (76B): ctx_dma=0 (UCODE), dma_base ASSOLUTI, niente argc/argv
        { uint32_t bd = aSh + 0x20600;
          sW(bd+0x20, 0);
          sW(bd+0x24, aWpr + 0x1a100); sW(bd+0x28, 0);
          sW(bd+0x2c, 0); sW(bd+0x30, 0x5a00); sW(bd+0x34, 0); sW(bd+0x38, 0);
          sW(bd+0x3c, 0);
          sW(bd+0x40, aWpr + 0x1fb00); sW(bd+0x44, 0);
          sW(bd+0x48, 0xb00); }
        // GPCCS bld @0x24c00
        { uint32_t bd = aSh + 0x24c00;
          sW(bd+0x20, 0);
          sW(bd+0x24, aWpr + 0x21100); sW(bd+0x28, 0);
          sW(bd+0x2c, 0); sW(bd+0x30, 0x3200); sW(bd+0x34, 0); sW(bd+0x38, 0);
          sW(bd+0x3c, 0);
          sW(bd+0x40, aWpr + 0x24300); sW(bd+0x44, 0);
          sW(bd+0x48, 0x900); }
        OSSynchronizeIO();
        shadowOk = grOk && sR(aSh) == 7 && sR(aSh+0x18) == 2 && sR(aSh+0x30) == 3 && sR(aSh+0x48) == 0xffffffffu
                   && sR(aSh+0x1000) == le32(a1Img,0) && sR(aSh+0x1a000) == le32(fecsBl,0x40)
                   && sR(aSh+0x21000) == le32(gpccsBl,0x40) && sR(aSh+0x20600+0x24) == aWpr + 0x1a100;
    } else if (fAcrCfg & 0x2000) {   // 0.69.0 Stadio A0 (Linux sera-138): WPR MINIMA. Il driver scrive l'intestazione WPR
        // all'OMBRA (aSh+0) = una sola voce wpr_header_v1 con falcon_id = 0xFFFFFFFF (INVALID) = terminatore => ZERO LSF.
        // Resto azzerato. L'HS nouveau deve comunque partire e programmare la regione WPR (test di host-driving).
        for (uint32_t o = 0; o < 2 * aHalf; o += 4) sW(aSh + o, o == 0 ? 0xffffffffu : 0);
        OSSynchronizeIO();
        shadowOk = (sR(aSh) == 0xffffffffu);
    } else {
        const uint8_t *blob = (const uint8_t *)fWpr->getBytesNoCopy();
        uint32_t blen = fWpr->getLength();
        for (uint32_t o = 0; o < 2 * aHalf; o += 4) sW(aSh + o, o < blen ? le32(blob, o) : 0);
        OSSynchronizeIO();
        for (uint32_t o = 0; o < blen; o += 4) if (sR(aSh + o) != le32(blob, o)) { shadowOk = false; break; }
    }
    strK(P, "shadow-verify", shadowOk ? "Yes" : "No");
    if (!shadowOk) fail = "ombra rilettura diversa";

    if (!fail && (fAcrCfg & 0x8)) { wr32(NV_PMC_ENABLE, 0xffffffff); (void)rd32(NV_PMC_ENABLE); IODelay(100); }
    if (!fail && (fAcrCfg & 0x14)) acrFbInit((fAcrCfg & 0x10) != 0);
    if (!fail && (fAcrCfg & 0x20)) acrLtcInit();
    putK(P, "pmc-env", rd32(NV_PMC_ENABLE));
    {
        char fb[120];
        snprintf(fb, sizeof fb, "100c10 %08x 100cc4 %08x 100cc8 %08x 100ccc %08x 100c80 %08x",
                 rd32(0x100c10), rd32(0x100cc4), rd32(0x100cc8), rd32(0x100ccc), rd32(0x100c80));
        strK(P, "fb-regs", fb);
    }
    // §5.4 SEC2: accensione, reset del motore (gp102_flcn_reset_eng), caricamento PIO (variante A)
    bool loadOk = false, halted = false;
    uint32_t mbox0 = 0, mbox1 = 0, ms = 0;
    if (!fail) {
        if (fAcrCfg & 0x8) { mask32(NV_PMC_ENABLE, kSec2Pmc, 0); (void)rd32(NV_PMC_ENABLE); IODelay(20); }
        mask32(NV_PMC_ENABLE, kSec2Pmc, kSec2Pmc);
        (void)rd32(NV_PMC_ENABLE);
        bool memOk = waitReg(NV_SEC2 + 0x10c, 0x6, false, 10000);
        mask32(NV_SEC2 + 0x3c0, 0x1, 0x1); IODelay(10); mask32(NV_SEC2 + 0x3c0, 0x1, 0x0);
        memOk = waitReg(NV_SEC2 + 0x10c, 0x6, false, 10000) && memOk;
        wr32(NV_SEC2 + 0x084, rd32(NV_PMC_BOOT_0));
        if (fAcrCfg & 0x100) wr32(NV_SEC2 + 0x014, 0xffffffff);
        uint32_t dbg = rd32(NV_SEC2 + 0x408);
        putK(P, "sec2-debug", dbg);
        // 0.45.0 (Linux sera-79 disc.1): FALCON_HWCFG1 (0x12c), campo secret [5:4]. Se 0, la BROM/falcon SCARTA le
        // scritture con tag secure ("writing with secure tag on a non-secure falcon") -> spiegherebbe l'halt 0x100
        // identico tra PIO e VMM. Sola lettura, nessun write nuovo.
        uint32_t hwcfg1 = rd32(NV_SEC2 + 0x12c);
        putK(P, "sec2-hwcfg1", hwcfg1);
        putK(P, "sec2-secret", (hwcfg1 >> 4) & 0x3);
        if (!memOk) fail = "scrubbing della memoria di SEC2 non finito";
        else if (dbg & 0x00100000) fail = "SEC2 di debug: servirebbe l'altra firma";
    }
    uint32_t bindStat = 0;
    bool rmViaVmm = rm && kRm36_VIAVMM;
    if (!fail && ((!pio && !rm) || rmViaVmm)) {
        // nouveau (variante B) e, da 0.36.0, e2056 (rmViaVmm) condividono: VMM nostra + bootloader generico bl.bin
        // che DMA l'immagine dalla VMM. Differenza: immagine/lunghezza e descrittore (geometria) => acrLoadRm per e2056.
        if (!acrVmmBuild(img, rmViaVmm ? kE2056Img : kAcrImg)) fail = "immagine o tabelle dell'ACR rilette diverse";
        else if (rmViaVmm && (fAcrCfg & 0x200)) {   // 0.50.0 TEST-beta (Linux sera-95): micro-ucode al posto del boot e2056
            acrMicroDma(P);                          // usa l'immagine gia' in fAcrRam (acrVmmBuild) per la PA
            fail = "micro-dma eseguito (nessun boot e2056; vedi PS-acr-microdma-*)";  // sentinella: salta load/bind/boot normale
        }
        else fail = rmViaVmm ? acrLoadRm(blRm, &bindStat) : acrLoadB(blf + 0x200, &bindStat);   // 0.44.0: rm usa il BL di RM (img[0:0x200]), non il bl.bin generico
        putK(P, "bind-stat", bindStat);
        putK(P, "bind-stat-final", fBindFinal);                 // 0.46.0: campo [14:12] atteso = 0 => bind COMPLETO (risposta a Linux sera-81)
        loadOk = !fail;
        strK(P, "load-verify", loadOk ? "Yes" : "No");
    }
    if (!fail && (pio || (rm && !kRm36_VIAVMM))) {
        // Caricamento PIO. Per rm (e2056): codice sicuro 0xf00 (img 0x100..0x1000) + DMEM 0x800 (img 0x1000..0x1800,
        // descrittore a DMEM 0x200). e2056 ha il PROPRIO bootloader non-sec (img 0:0x100): BOOTVEC=0 lo fa partire.
        uint32_t secSz = rm ? kE2056SecSize : 0x2800;        // codice sicuro: byte
        uint32_t dmBase = rm ? kE2056DmemOff : kAcrDesc;     // sorgente DMEM nell'immagine
        uint32_t dmSize = rm ? kE2056DmemSz : 0x1000;        // DMEM: byte
        mask32(NV_SEC2 + 0x624, 0x80, 0x80);
        wr32(NV_SEC2 + 0x10c, 0);
        wr32(NV_SEC2 + 0x180, (1u << 24) | 0x000);
        wr32(NV_SEC2 + 0x188, 0);
        for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_SEC2 + 0x184, le32(img, i));
        wr32(NV_SEC2 + 0x180, (1u << 28) | (1u << 24) | 0x100);
        for (uint32_t b = 0; b < secSz / 0x100; b++) {
            wr32(NV_SEC2 + 0x188, 1 + b);
            for (uint32_t i = 0; i < 0x100; i += 4) wr32(NV_SEC2 + 0x184, le32(img, 0x100 + b * 0x100 + i));
        }
        wr32(NV_SEC2 + 0x1c0, (1u << 24) | 0x000);
        for (uint32_t i = 0; i < dmSize; i += 4) wr32(NV_SEC2 + 0x1c4, le32(img, dmBase + i));
        loadOk = true;
        wr32(NV_SEC2 + 0x180, (1u << 25) | 0x000);
        for (uint32_t i = 0; i < 0x100; i += 4) if (rd32(NV_SEC2 + 0x184) != le32(img, i)) loadOk = false;
        wr32(NV_SEC2 + 0x1c0, (1u << 25) | 0x000);
        for (uint32_t i = 0; i < dmSize; i += 4) if (rd32(NV_SEC2 + 0x1c4) != le32(img, dmBase + i)) loadOk = false;
        strK(P, "load-verify", loadOk ? "Yes" : "No");
        if (!loadOk) fail = "rilettura IMEM/DMEM diversa";
    }
    IOFree(img, imgSz);
    if (!fail) {
        // 0.48.0 (Linux sera-94): SONDA DMA PULITA. TEST_86 ha mostrato che (1) la DMA host a CPU ferma NON parte
        // (dmaok=No, IDLE mai alto) e (2) la sonda, lasciando i registri DMA cambiati, perturbava il boot vero
        // (BL->entry0->garbage). Qui la sonda: (a) gira SOLO con acr-cfg bit 0x400 (run dedicato 0x5f8), cosi' il
        // boot normale (cfg 0x1f8) resta pristino (baseline halt-0x100); (b) salva e RIPRISTINA DMACTL/FBIF/
        // TRANSCFG[IDX], cosi' il boot che segue torna al baseline anche nel run-sonda (un run = sonda + baseline);
        // (c) cattura irqstat(0x008)/exci(0x16c) dopo ogni DMA e ritenta in NONCOH (0x6), per distinguere
        // "DMA faulted" da "DMA mai eseguita (serve la CPU del falcon)".
        if ((fAcrCfg & 0x400) && rm && rmViaVmm && fAcrRam) {
            uint64_t imgPA = fAcrRam->getPhysicalSegment(0, nullptr, kIOMemoryMapperNone);
            const uint32_t IDX = 3;                           // indice ctx libero per la sonda fisica
            uint32_t pa8 = (uint32_t)(imgPA >> 8);
            uint32_t pa8hi = (uint32_t)(((imgPA >> 8) >> 32) & 0x1ff);
            // salva lo stato DMA che toccheremo, per ripristinarlo e non perturbare il boot
            uint32_t sv_dmactl = rd32(NV_SEC2 + 0x10c);
            uint32_t sv_fbif   = rd32(NV_SEC2 + 0x624);
            uint32_t sv_tc     = rd32(NV_SEC2 + 0x600 + IDX * 4);
            putK(P, "dma-probe-pa8", pa8);
            putK(P, "dma-probe-exp0", le32(fwRm, 0));
            // due tentativi: att0 = COHERENT_SYSMEM (0x5) -> DMEM 0x400 ; att1 = NONCOHERENT (0x6) -> DMEM 0x500
            for (uint32_t att = 0; att < 2; att++) {
                uint32_t tcfg  = att ? 0x6 : 0x5;
                uint32_t moffs = att ? 0x500 : 0x400;
                wr32(NV_SEC2 + 0x600 + IDX * 4, tcfg);        // TRANSCFG[IDX] = PHYSICAL | (COHERENT/NONCOH)
                mask32(NV_SEC2 + 0x624, 0x80, 0x80);          // FBIF_CTL.ALLOW_PHYS_NO_CTX
                wr32(NV_SEC2 + 0x10c, 0);                     // DMACTL.REQUIRE_CTX off
                wr32(NV_SEC2 + 0x110, pa8);                   // DMATRFBASE  = PA>>8 (low 32)
                wr32(NV_SEC2 + 0x128, pa8hi);                 // DMATRFBASE1 = PA>>8 (bit 40:32)
                wr32(NV_SEC2 + 0x11c, 0);                     // DMATRFFBOFFS = 0 (inizio immagine)
                wr32(NV_SEC2 + 0x114, moffs);                 // DMATRFMOFFS  = DMEM scratch
                wr32(NV_SEC2 + 0x118, (IDX << 12) | 0x600);   // DMATRFCMD: DMEM | SIZE_256B(6<<8) | CTXDMA=IDX | load
                bool dmaOk = false;
                for (uint32_t t = 0; t < 2000 && !dmaOk; t++) {
                    uint32_t c = rd32(NV_SEC2 + 0x118);
                    if (!(c & 0x1) && (c & 0x2)) dmaOk = true; else IODelay(10);   // FULL sceso + IDLE alto
                }
                uint32_t cmdAfter = rd32(NV_SEC2 + 0x118);
                uint32_t irq  = rd32(NV_SEC2 + 0x008);        // IRQSTAT dopo la DMA (fault?)
                uint32_t exci = rd32(NV_SEC2 + 0x16c);        // EXCI: causa di eccezione del falcon
                wr32(NV_SEC2 + 0x1c0, (1u << 25) | moffs);    // DMEMC(0): AINCR, offset scratch
                uint32_t nmatch = 0, w0 = 0;
                for (uint32_t i = 0; i < 64; i++) {
                    uint32_t v = rd32(NV_SEC2 + 0x1c4);
                    if (i == 0) w0 = v;
                    if (v == le32(fwRm, i * 4)) nmatch++;     // att. zeri-su-zeri: decisivo e' w0 vs exp0
                }
                char k[32];
                snprintf(k, sizeof k, "dma-probe%u-tcfg", att);        putK(P, k, tcfg);
                snprintf(k, sizeof k, "dma-probe%u-dmaok", att);       strK(P, k, dmaOk ? "Yes" : "No");
                snprintf(k, sizeof k, "dma-probe%u-cmd-after", att);   putK(P, k, cmdAfter);
                snprintf(k, sizeof k, "dma-probe%u-match-of-64", att); putK(P, k, nmatch);
                snprintf(k, sizeof k, "dma-probe%u-w0", att);          putK(P, k, w0);
                snprintf(k, sizeof k, "dma-probe%u-irqstat", att);     putK(P, k, irq);
                snprintf(k, sizeof k, "dma-probe%u-exci", att);        putK(P, k, exci);
            }
            // ripristina lo stato DMA -> il boot che segue torna al baseline (halt 0x100), niente perturbazione
            wr32(NV_SEC2 + 0x600 + IDX * 4, sv_tc);
            wr32(NV_SEC2 + 0x624, sv_fbif);
            wr32(NV_SEC2 + 0x10c, sv_dmactl);
        }
        // 0.63.0: registra il bootvec e i registri IRQ prima dello START iniziale, senza cambiare la sequenza.
        uint32_t bootvecInitialWrite = 0, bootvecInitialRb = 0;
        uint32_t cpuctlInitialBefore = 0, irqstatInitialBefore = 0;
        uint32_t irqmodeInitialBefore = 0, irqmaskInitialBefore = 0, irqdestInitialBefore = 0;
        // gm200_flcn_fw_boot (boot_mbox0 = 0, intr_clear = 0x10)
        // 0.44.0 (Linux sera-77): RM imposta MAILBOX0=0xfe come sentinella d'avvio del BL di RM; nouveau/variante B resta 0xcafebeef.
        wr32(NV_SEC2 + 0x040, rm ? 0xfe : (fAcrCfg & 0x16000) ? 0u : 0xcafebeef);   // 0.69.0 A0 / 0.70.0 A1 / 0.73.0 B-lazy: gm200_flcn_fw_boot boot_mbox0 = 0 (successo HS nouveau => mbox0 = 0)
        // 0.38.0 (Linux sera-33): e2056 e' HS "famiglia A" -> arm pre-ingresso-sicuro = reg falcon 0x164=0x102ff
        // (nouveau = famiglia B, reg 0x1000=1). L'arm di nouveau lo fa il suo bootloader a runtime; il bootloader
        // non-sec di e2056 NON gira nel nostro flusso (mbox0 resta 0xcafebeef) -> lo scrive l'HOST prima di STARTCPU.
        uint32_t arm164rb = 0;
        if (rm) { wr32(NV_SEC2 + 0x164, 0x102ff); arm164rb = rd32(NV_SEC2 + 0x164); }
        bootvecInitialWrite = (pio || (rm && !kRm36_VIAVMM)) ? kE2056Bootvec : (kBlTag << 8);
        wr32(NV_SEC2 + 0x104, bootvecInitialWrite);  // pio/rm-PIO: BOOTVEC 0; variante B e rm-VIAVMM: boot_addr del bootloader generico
        bootvecInitialRb = rd32(NV_SEC2 + 0x104);
        cpuctlInitialBefore = rd32(NV_SEC2 + 0x100);
        irqstatInitialBefore = rd32(NV_SEC2 + 0x008);
        irqmodeInitialBefore = rd32(NV_SEC2 + 0x00c);
        irqmaskInitialBefore = rd32(NV_SEC2 + 0x018);
        irqdestInitialBefore = rd32(NV_SEC2 + 0x048);
        wr32(NV_SEC2 + 0x100, 0x2);
        uint64_t t0 = nowNs();
        for (uint32_t t = 0; t < 50000; t++) {
            if (rd32(NV_SEC2 + 0x100) & 0x10) { halted = true; break; }
            IODelay(100);
        }
        ms = (uint32_t)((nowNs() - t0) / 1000000);
        mbox0 = rd32(NV_SEC2 + 0x040); mbox1 = rd32(NV_SEC2 + 0x044);
        mask32(NV_SEC2 + 0x004, 0x10, 0x10);
        putK(P, "acr-ms", ms); strK(P, "acr-halted", halted ? "Yes" : "No");
        putK(P, "acr-mbox0", mbox0); putK(P, "acr-mbox1", mbox1);
        putK(P, "acr-bootvec-initial-write", bootvecInitialWrite);
        putK(P, "acr-bootvec-initial-rb", bootvecInitialRb);
        putK(P, "acr-cpuctl-initial-before-start", cpuctlInitialBefore);
        putK(P, "acr-cpuctl-initial-alias-en", (cpuctlInitialBefore >> 6) & 1);
        putK(P, "acr-irqstat-initial-before-start", irqstatInitialBefore);
        putK(P, "acr-irqmode-initial-before-start", irqmodeInitialBefore);
        putK(P, "acr-irqmask-initial-before-start", irqmaskInitialBefore);
        putK(P, "acr-irqdest-initial-before-start", irqdestInitialBefore);
        putK(P, "acr-arm164-rb", arm164rb);  // 0.38.0: readback di I[0x164] subito dopo l'arm host (atteso 0x102ff se host-scrivibile)
        putK(P, "acr-sctl", rd32(NV_SEC2 + 0x240)); putK(P, "acr-cpuctl", rd32(NV_SEC2 + 0x100));
        putK(P, "acr-sctl-lsmode", rd32(NV_SEC2 + 0x240) & 1); // 0.46.0: bit0 LSMODE (nouveau), 0 = non in modo secure LS all'halt
        putK(P, "acr-sec-mode", rd32(NV_SEC2 + 0x240) & 0x3);  // 0.47.0 (Linux sera-93): SEC_MODE 0x240 b[1:0] NS=0 LS=1 HS=2
        // DIAGNOSTICO 0.37.0: readback post-halt di IMEM[0..0x10] e DMEM[0x200..0x210].
        // Obiettivo: capire se il DMA del bl generico ha portato in IMEM 0 il bootloader non-sec e2056
        // (primi byte attesi d0 00 40 00 ... => le32 word0 = 0x004000d0) e il flcn_acr_desc a DMEM 0x200.
        // Mirror del pattern read-mode (bit25) usato dal verify sopra: la lettura auto-incrementa l'indirizzo.
        {
            wr32(NV_SEC2 + 0x180, (1u << 25) | 0x000);
            for (uint32_t i = 0; i < 4; i++) {
                char k[24]; snprintf(k, sizeof k, "acr-imem0-%u", i);
                putK(P, k, rd32(NV_SEC2 + 0x184));
            }
            wr32(NV_SEC2 + 0x1c0, (1u << 25) | 0x200);
            for (uint32_t i = 0; i < 4; i++) {
                char k[24]; snprintf(k, sizeof k, "acr-dmem200-%u", i);
                putK(P, k, rd32(NV_SEC2 + 0x1c4));
            }
        }
        // 0.60.0 (Linux sera-100, MISURA 2): OPCODE_ERR nell'array CRYPT (SEC2 + 0x800 + 0x98 = 0x898);
        // bit16 = SIG_NOT_AUTH. Dice se l'auth HS di e2056 e' PASSATA (bit16=0) o RIGETTATA (bit16=1).
        // + exci (0x16c) esplicito. Sola lettura su CPU in halt, nessun clock.
        {
            uint32_t opcodeErr = rd32(NV_SEC2 + 0x898);
            putK(P, "acr-opcode-err", opcodeErr);
            putK(P, "acr-sig-not-auth", (opcodeErr >> 16) & 1);
            putK(P, "acr-exci", rd32(NV_SEC2 + 0x16c));
        }
        // 0.63.0 (Linux sera-109): confronta il readback del bootvec pre-start col post-auth-halt; acquisisce
        // anche i registri di stato/alias IRQ. Mantiene un solo secondo STARTCPU, senza clear-HALT o ACK aggiuntivi.
        if (rm && halted) {
            putK(P, "acr2-bootvec-before", rd32(NV_SEC2 + 0x104));
            putK(P, "acr2-cpuctl-before", rd32(NV_SEC2 + 0x100));
            putK(P, "acr2-cpuctl-alias-en", (rd32(NV_SEC2 + 0x100) >> 6) & 1);
            putK(P, "acr2-start-reg-offset", 0x100);
            putK(P, "acr2-irqstat-before", rd32(NV_SEC2 + 0x008));
            putK(P, "acr2-irqmode-before", rd32(NV_SEC2 + 0x00c));
            putK(P, "acr2-irqmask-before", rd32(NV_SEC2 + 0x018));
            putK(P, "acr2-irqdest-before", rd32(NV_SEC2 + 0x048));
            wr32(NV_SEC2 + 0x104, 0x0);          // BOOTVEC = 0 (stub NS)
            putK(P, "acr2-bootvec-write-rb", rd32(NV_SEC2 + 0x104));
            putK(P, "acr2-irqstat-before-start", rd32(NV_SEC2 + 0x008));
            wr32(NV_SEC2 + 0x100, 0x2);          // 2o STARTCPU (bit1)
            uint32_t cpuFirst = rd32(NV_SEC2 + 0x100);
            uint32_t cpuLast = cpuFirst;
            bool sawRunning = (cpuFirst & 0x10) == 0;
            uint32_t firstRunningSample = sawRunning ? 0u : 0xffffffffu;
            putK(P, "acr2-cpuctl-immediate", cpuFirst);
            putK(P, "acr2-irqstat-immediate", rd32(NV_SEC2 + 0x008));
            uint64_t t0b = nowNs();
            for (uint32_t t = 0; t < 10000; t++) {
                cpuLast = rd32(NV_SEC2 + 0x100);
                if ((cpuLast & 0x10) == 0 && !sawRunning) {
                    sawRunning = true;
                    firstRunningSample = t + 1;
                }
            }
            for (uint32_t t = 0; t < 50000; t++) {
                cpuLast = rd32(NV_SEC2 + 0x100);
                if ((cpuLast & 0x10) == 0 && !sawRunning) {
                    sawRunning = true;
                    firstRunningSample = 10000 + t + 1;
                }
                IODelay(100);
            }
            uint32_t ms2 = (uint32_t)((nowNs() - t0b) / 1000000);
            putK(P, "acr2-ms", ms2);
            strK(P, "acr2-saw-running", sawRunning ? "Yes" : "No");
            putK(P, "acr2-first-running-sample", firstRunningSample);
            strK(P, "acr2-halted", (cpuLast & 0x10) ? "Yes" : "No");
            putK(P, "acr2-bootvec-final", rd32(NV_SEC2 + 0x104));
            putK(P, "acr2-cpuctl-final", cpuLast);
            putK(P, "acr2-irqstat-final", rd32(NV_SEC2 + 0x008));
            putK(P, "acr2-irqmode-final", rd32(NV_SEC2 + 0x00c));
            putK(P, "acr2-irqmask-final", rd32(NV_SEC2 + 0x018));
            putK(P, "acr2-irqdest-final", rd32(NV_SEC2 + 0x048));
            putK(P, "acr2-mbox0", rd32(NV_SEC2 + 0x040));   // atteso != 0xfe se lo stub NS e' partito
            putK(P, "acr2-mbox1", rd32(NV_SEC2 + 0x044));
            putK(P, "acr2-sec-mode", rd32(NV_SEC2 + 0x240) & 0x3);
            putK(P, "acr2-exci", rd32(NV_SEC2 + 0x16c));
            mask32(NV_SEC2 + 0x004, 0x10, 0x10);            // ack IRQ, come nel primo start
            putK(P, "acr2-irqstat-after-ack", rd32(NV_SEC2 + 0x008));
        }
        acrDiag(P);
    }

    // stato delle intestazioni WPR nell'ombra (falcon_id:status), per capire fin dove è arrivato l'ACR
    {
        char st[96]; uint32_t pos = 0;
        for (uint32_t i = 0; i < 4; i++)
            pos += (uint32_t)snprintf(st + pos, sizeof st - pos, "%s%x:%x", i ? " " : "",
                                      sR(aSh + i * 24), sR(aSh + i * 24 + 20));
        strK(P, "shadow-status", st);
    }
    // §5.5 WPR configurata come previsto?
    wprRange(&ws, &wl);
    putK(P, "wpr-start", ws); putK(P, "wpr-end", wl);
    bool wprOk = ws == aWpr && wl == aWpr + aHalf;
    strK(P, "wpr-ok", wprOk ? "Yes" : "No");

    // 0.70.0 Stadio A1: dopo l'halt dell'HS rileggo wpr_header_v1[0].status (6o u32 = +0x14). Criterio PASS (Linux
    // sera-143 R3): status 4 (VALIDATION_DONE) o 6 (BOOTSTRAP_READY) = firma del LSF SEC2 autenticata. Leggo sia dalla
    // WPR (aWpr+0x14; potrebbe essere protetta post-halt) sia dall'ombra (aSh+0x14, dove avevamo scritto 1=COPY).
    uint32_t a1WprStatus = 0, a1ShStatus = 0;
    if (fAcrCfg & 0x4000) {
        if (fAcrCfg & 0x40) praminWindow(aSh);          // finestra PRAMIN su aSh (aWpr = aSh+0x40000, dentro 1 MiB)
        a1WprStatus = sR(aWpr + 0x14);
        a1ShStatus  = sR(aSh + 0x14);
        putK(P, "a1-wpr-status", a1WprStatus);
        putK(P, "a1-shadow-status", a1ShStatus);
        putK(P, "a1-wpr-hdr-id", sR(aWpr + 0x00));      // deve restare 7 (SEC2) se la WPR e' leggibile
    }

    // 0.73.0 Stadio B-lazy (Linux sera-149 §2d): dopo l'halt dell'HS ACR leggo SCTL/CPUCTL/MAILBOX di FECS e GPCCS.
    // PASS = SCTL in LS (LSMODE, (SCTL&0x3)==1) => l'HS li ha bootstrappati al load (lazy=0 onorato) -> SEC2-RTOS non serve.
    // FAIL = restano NS ((SCTL&0x3)==0) => serve il SEC2-RTOS (manderemo il dump IMEM 0xfe00-0xff20 a Linux).
    bool blFecsLs = false, blGpccsLs = false;
    uint32_t fecsSctl = 0, gpccsSctl = 0;
    if ((fAcrCfg & 0x10000) && !fail && halted) {
        putK(P, "bl-pmc", rd32(NV_PMC_ENABLE));                       // PGRAPH acceso? (l'HS deve poter raggiungere i GR)
        fecsSctl  = rd32(NV_FECS + 0x240);  gpccsSctl = rd32(NV_GPCCS + 0x240);
        putK(P, "bl-fecs-sctl", fecsSctl);
        putK(P, "bl-fecs-cpuctl", rd32(NV_FECS + 0x100));
        putK(P, "bl-fecs-mbox0", rd32(NV_FECS + 0x040));
        putK(P, "bl-fecs-mbox1", rd32(NV_FECS + 0x044));
        putK(P, "bl-fecs-exci", rd32(NV_FECS + 0x16c));
        putK(P, "bl-fecs-irqstat", rd32(NV_FECS + 0x008));
        putK(P, "bl-gpccs-sctl", gpccsSctl);
        putK(P, "bl-gpccs-cpuctl", rd32(NV_GPCCS + 0x100));
        putK(P, "bl-gpccs-mbox0", rd32(NV_GPCCS + 0x040));
        putK(P, "bl-gpccs-mbox1", rd32(NV_GPCCS + 0x044));
        putK(P, "bl-gpccs-exci", rd32(NV_GPCCS + 0x16c));
        putK(P, "bl-gpccs-irqstat", rd32(NV_GPCCS + 0x008));
        blFecsLs  = (fecsSctl  & 0x3) == 1;
        blGpccsLs = (gpccsSctl & 0x3) == 1;
        strK(P, "bl-fecs-ls",  blFecsLs  ? "Yes (LSMODE)" : "No (NS)");
        strK(P, "bl-gpccs-ls", blGpccsLs ? "Yes (LSMODE)" : "No (NS)");
    }

    // 0.71.0 Stadio B (Linux sera-147): dal SEC2 in LS-halted di A1 avvia il RTOS (nvkm_sec2_init: IRQMSET + STARTCPU)
    // e leggi l'INIT dalla msgq EMEM. NON resettare, NON riscrivere BOOTVEC/args (l'ACR li ha gia' impostati). Solo
    // IRQMSET(0x014) + STARTCPU (alias 0x130 se ALIAS_EN) + poll msgq head(0xa30)!=tail(0xa34) o IRQSTAT(0x008)&0x40.
    bool bGot = false;
    uint32_t qCmdBase = 0, qCmdSize = 0, qMsgBase = 0, qMsgSize = 0; bool qParsed = false;   // 0.76.0: code riportate dall'INIT
    if ((fAcrCfg & 0x48000) && !fail && halted && mbox0 == 0) {   // 0.71.0 bit 0x8000 (A1 1-LSF); 0.76.0 bit 0x40000 (TEST 97, 3-LSF valido)
        putK(P, "b-sec-mode-pre", rd32(NV_SEC2 + 0x240) & 0x3);   // atteso 1 (LS) ereditato da A1
        putK(P, "b-cpuctl-pre", rd32(NV_SEC2 + 0x100));           // atteso 0x50 (ALIAS_EN|HALTED)
        putK(P, "b-bootvec-pre", rd32(NV_SEC2 + 0x104));          // impostato dall'ACR -> da NON toccare
        putK(P, "b-msgq-head-pre", rd32(NV_SEC2 + 0xa30));
        putK(P, "b-msgq-tail-pre", rd32(NV_SEC2 + 0xa34));
        // 0.78.0 TEST 98 (Linux sera-158): dump del descrittore loader_config_v1 @DMEM[0] e delle aperture FBIF del SEC2,
        // PRIMA di STARTCPU. Lo spin del bootloader LS (PC 0xfe7d-0xfeb4) e' nella DMA del CODICE dalla WPR: catturo lo
        // stato ORIGINALE di transcfg(6)/FBIF_CTL/DMACTL e del descrittore, poi (bit 0x80000) applico il fix-assicurazione.
        {
            uint32_t dm[16];
            wr32(NV_SEC2 + 0x1c0, (1u << 25) | 0x000);            // DMEMC rd-autoincr @0 (gp102_flcn_pio_dmem_rd)
            for (uint32_t i = 0; i < 16; i++) dm[i] = rd32(NV_SEC2 + 0x1c4);
            char dmp[16 * 9 + 1]; uint32_t pos = 0;
            for (uint32_t i = 0; i < 16; i++) pos += (uint32_t)snprintf(dmp + pos, sizeof dmp - pos, "%s%08x", i ? " " : "", dm[i]);
            strK(P, "t98-dmem0", dmp);                            // loader_config_v1 0x38B (sera-158 §2)
            putK(P, "t98-desc-dmaidx", dm[1]);                    // +0x04 dma_idx atteso 0x6
            putK(P, "t98-desc-codebase-lo", dm[2]);               // +0x08 code_dma_base u64 (FB assoluto in WPR)
            putK(P, "t98-desc-codebase-hi", dm[3]);
            putK(P, "t98-desc-entry", dm[6]);                     // +0x18 code_entry_point atteso 0x600
            putK(P, "t98-desc-database-lo", dm[7]);               // +0x1c data_dma_base u64
            putK(P, "t98-desc-database-hi", dm[8]);
            putK(P, "t98-desc-argc", dm[12]);                     // +0x30 argc atteso 1
            putK(P, "t98-desc-argv", dm[13]);                     // +0x34 argv atteso 0x01000000
            putK(P, "t98-transcfg6-pre", rd32(NV_SEC2 + 0x618));  // FBIF_TRANSCFG(6) atteso 0x4 (LOCAL_FB fisico)
            putK(P, "t98-fbifctl-pre", rd32(NV_SEC2 + 0x624));    // FBIF_CTL (bit7 atteso)
            putK(P, "t98-dmactl", rd32(NV_SEC2 + 0x0a4));
            putK(P, "t98-dmaidx-cfg", rd32(NV_SEC2 + 0x604));
        }
        if (fAcrCfg & 0x80000) {   // 0.78.0 TEST 98 FIX-ASSICURAZIONE (sera-158 §6b): transcfg(6)=LOCAL_FB fisico + FBIF_CTL bit7, PRIMA di STARTCPU
            wr32(NV_SEC2 + 0x618, 0x00000004);                    // FBIF_TRANSCFG(6) = TARGET LOCAL_FB(0) | MEM_TYPE PHYSICAL(bit2)
            mask32(NV_SEC2 + 0x624, 0x00000080, 0x00000080);      // FBIF_CTL bit7 (nouveau mask 0x624,0x80,0x80)
            putK(P, "t98-transcfg6-post", rd32(NV_SEC2 + 0x618)); // conferma fix applicato
            putK(P, "t98-fbifctl-post", rd32(NV_SEC2 + 0x624));
            strK(P, "t98-fix", "applicato (transcfg6=0x4, fbifctl bit7)");
        } else {
            strK(P, "t98-fix", "non richiesto (bit 0x80000 assente)");
        }
        // Fase 2a: IRQMSET + STARTCPU, NESSUN reset, NESSUNA riscrittura di BOOTVEC/args
        wr32(NV_SEC2 + 0x014, 0xffffffff);                        // IRQMSET
        uint32_t cpre = rd32(NV_SEC2 + 0x100);
        if (cpre & (1u << 6)) wr32(NV_SEC2 + 0x130, 0x2); else wr32(NV_SEC2 + 0x100, 0x2);  // STARTCPU (alias 0x130 se ALIAS_EN)
        uint32_t irqB = 0, tailB = 0, headB = 0;
        uint64_t t0c = nowNs();
        for (uint32_t t = 0; t < 60000 && !bGot; t++) {           // ~ fino a 6 ms di busy + 100us/iter
            headB = rd32(NV_SEC2 + 0xa30); tailB = rd32(NV_SEC2 + 0xa34);
            irqB = rd32(NV_SEC2 + 0x008);
            if (headB != tailB || (irqB & 0x40)) { bGot = true; break; }
            IODelay(100);
        }
        uint32_t msB = (uint32_t)((nowNs() - t0c) / 1000000);
        headB = rd32(NV_SEC2 + 0xa30); tailB = rd32(NV_SEC2 + 0xa34);
        putK(P, "b-ms", msB);
        strK(P, "b-gotmsg", bGot ? "Yes" : "No");
        putK(P, "b-cpuctl-post", rd32(NV_SEC2 + 0x100));
        putK(P, "b-sec-mode-post", rd32(NV_SEC2 + 0x240) & 0x3);
        putK(P, "b-mbox0-post", rd32(NV_SEC2 + 0x040));
        putK(P, "b-mbox1-post", rd32(NV_SEC2 + 0x044));
        putK(P, "b-irqstat-post", rd32(NV_SEC2 + 0x008));
        putK(P, "b-msgq-head-post", headB);
        putK(P, "b-msgq-tail-post", tailB);
        putK(P, "b-exci", rd32(NV_SEC2 + 0x16c));
        putK(P, "b-curctx", rd32(NV_SEC2 + 0x050));
        // tracepc post-start (gm200_flcn_tracepc): dove sta il PC, utile sia se parte sia se si ferma
        {
            uint32_t tidx = rd32(NV_SEC2 + 0x148);
            uint32_t nr = (tidx & 0xff0000) >> 16; if (nr > 32) nr = 32;
            char tr[32 * 9 + 24]; uint32_t pos = (uint32_t)snprintf(tr, sizeof tr, "tidx %08x:", tidx);
            for (uint32_t i = 0; i < nr; i++) { wr32(NV_SEC2 + 0x148, i); pos += (uint32_t)snprintf(tr + pos, sizeof tr - pos, " %05x", rd32(NV_SEC2 + 0x14c)); }
            strK(P, "b-tracepc", tr);
        }
        // 0.78.0 TEST 98 (sera-158 §3): 2a lettura del PC a ~1ms per vedere se avanza (DMA finita) o cicla nel loop DMA
        // del codice (0xfe7d-0xfeb4); + CPUCTL e registri di DMA fault/status del SEC2.
        IODelay(1000);
        {
            uint32_t tidx = rd32(NV_SEC2 + 0x148);
            uint32_t nr = (tidx & 0xff0000) >> 16; if (nr > 32) nr = 32;
            char tr[32 * 9 + 24]; uint32_t pos = (uint32_t)snprintf(tr, sizeof tr, "tidx %08x:", tidx);
            for (uint32_t i = 0; i < nr; i++) { wr32(NV_SEC2 + 0x148, i); pos += (uint32_t)snprintf(tr + pos, sizeof tr - pos, " %05x", rd32(NV_SEC2 + 0x14c)); }
            strK(P, "t98-tracepc-2", tr);
        }
        putK(P, "t98-cpuctl-2", rd32(NV_SEC2 + 0x100));
        putK(P, "t98-dmafault-04c", rd32(NV_SEC2 + 0x04c));
        putK(P, "t98-dmafault-0a8", rd32(NV_SEC2 + 0x0a8));
        // Fase 2b: leggi l'INIT dalla msgq EMEM (gp102_flcn_pio_emem_rd). offset reale = tail - kSec2Emem(0x01000000)
        if (bGot) {
            uint32_t w[16];
            if (tailB >= kSec2Emem) {
                wr32(NV_SEC2 + 0xac0, (1u << 25) | (tailB - kSec2Emem));   // EMEMC rd-autoincr (BIT25)
                for (uint32_t i = 0; i < 16; i++) w[i] = rd32(NV_SEC2 + 0xac4);   // EMEMD
            } else {
                wr32(NV_SEC2 + 0x1c0, (1u << 25) | tailB);                 // fallback DMEM
                for (uint32_t i = 0; i < 16; i++) w[i] = rd32(NV_SEC2 + 0x1c4);
            }
            char raw[16 * 9 + 1]; uint32_t pos = 0;
            for (uint32_t i = 0; i < 16; i++) pos += (uint32_t)snprintf(raw + pos, sizeof raw - pos, "%s%08x", i ? " " : "", w[i]);
            strK(P, "b-initmsg-raw", raw);
            // nvfw_falcon_msg (unit_id, size, ctrl_flags, seq_id) + nv_sec2_init_msg (queue_info[2])
            char dec[220];
            snprintf(dec, sizeof dec, "unit 0x%02x size %u msg_type %u num_queues %u | q0 off 0x%08x size %u idx %u id %u | q1 off 0x%08x size %u idx %u id %u",
                     w[0] & 0xff, (w[0] >> 8) & 0xff, w[1] & 0xff, (w[1] >> 8) & 0xff,
                     w[2], w[3] & 0xffff, (w[3] >> 16) & 0xff, w[3] >> 24, w[4], w[5] & 0xffff, (w[5] >> 16) & 0xff, w[5] >> 24);
            strK(P, "b-initmsg", dec);
            // 0.76.0: estraggo le code dall'INIT (id==0 -> CMDQ, id==1 -> MSGQ). offset EMEM: se relativo, normalizzo a kSec2Emem
            uint32_t qoff[2] = { w[2], w[4] }, qsz[2] = { w[3] & 0xffff, w[5] & 0xffff }, qid[2] = { w[3] >> 24, w[5] >> 24 };
            for (uint32_t q = 0; q < 2; q++) {
                uint32_t off = qoff[q] < kSec2Emem ? qoff[q] + kSec2Emem : qoff[q];
                if (qid[q] == 0) { qCmdBase = off; qCmdSize = qsz[q]; }
                else if (qid[q] == 1) { qMsgBase = off; qMsgSize = qsz[q]; }
            }
            qParsed = qCmdSize && qMsgSize;
        }
    }

    // 0.76.0 TEST 97 (Linux sera-156, Ramo B opzione (i)): dallo stato 3-LSF valido (CMAC OK, SEC2 in LS, mbox0=0) ho
    // avviato il RTOS senza args (blocco sopra, bit 0x40000); se l'INIT e' arrivato uso le code riportate dall'INIT per
    // lanciare BOOTSTRAP_FALCON su FECS(id=2) e poi GPCCS(id=3), quindi verifico LSMODE (SCTL bit0). Nessun reset di SEC2,
    // nessuna scrittura al clock-tree, nessun args: solo comandi sulla CMDQ. Il reboot resta all'utente.
    bool t97FecsLs = false, t97GpccsLs = false;
    if ((fAcrCfg & 0x40000) && bGot) {
        strK(P, "t97-queues", qParsed ? "INIT" : "default");
        uint32_t cmdB = qParsed ? qCmdBase : kSec2Emem,        cmdS = qParsed ? qCmdSize : 0x80;
        uint32_t msgB = qParsed ? qMsgBase : kSec2Emem + 0x80, msgS = qParsed ? qMsgSize : 0x80;
        putK(P, "t97-cmdq-base", cmdB); putK(P, "t97-cmdq-size", cmdS);
        putK(P, "t97-msgq-base", msgB); putK(P, "t97-msgq-size", msgS);
        // consumo l'INIT prima di inviare comandi (avanzo la coda messaggi alla testa + ack IRQ)
        wr32(NV_SEC2 + 0xa34, rd32(NV_SEC2 + 0xa30));
        wr32(NV_SEC2 + 0x004, 0x40);
        const char *eF = sec2BootstrapB(2, "t97-fecs", P, cmdB, cmdS, msgB, msgS);
        strK(P, "t97-fecs-boot", eF ? eF : "OK");
        uint32_t fSctl = rd32(NV_FECS + 0x240);
        putK(P, "t97-fecs-sctl", fSctl);
        putK(P, "t97-fecs-cpuctl", rd32(NV_FECS + 0x100));
        putK(P, "t97-fecs-mbox0", rd32(NV_FECS + 0x040));
        t97FecsLs = (fSctl & 0x3) == 1;
        const char *eG = sec2BootstrapB(3, "t97-gpccs", P, cmdB, cmdS, msgB, msgS);
        strK(P, "t97-gpccs-boot", eG ? eG : "OK");
        uint32_t gSctl = rd32(NV_GPCCS + 0x240);
        putK(P, "t97-gpccs-sctl", gSctl);
        putK(P, "t97-gpccs-cpuctl", rd32(NV_GPCCS + 0x100));
        putK(P, "t97-gpccs-mbox0", rd32(NV_GPCCS + 0x040));
        t97GpccsLs = (gSctl & 0x3) == 1;
        strK(P, "t97-fecs-ls", t97FecsLs ? "Yes" : "No");
        strK(P, "t97-gpccs-ls", t97GpccsLs ? "Yes" : "No");
        // 0.80.0 TEST 100 (Linux sera-164): col bit 0x200, se FECS+GPCCS sono gia' in LS (da sec2BootstrapB qui sopra),
        // CONTINUO la pipeline COMPUTE senza re-bootstrap ne' reset GR: letture §4 gratis + FASE A (init PGRAPH) +
        // FASE B (falcon_start + poll 0x409800&1) + metodi FECS (discover_image_size, milestone != 0). Esiti in "PS-t100-*".
        if ((fAcrCfg & 0x200) && t97FecsLs && t97GpccsLs) grUpRamoB();
        else if (fAcrCfg & 0x200) strK("t100", "result", "non eseguito (FECS/GPCCS non in LS)");
    }

    // §5.6 avvio dell'RTOS di SEC2 (nvkm_sec2_init + nvkm_falcon_v1_start) e messaggio di init
    bool gotMsg = false;
    if (!fail && halted && mbox0 == 0 && wprOk && !(fAcrCfg & 0x16000)) {   // 0.69.0: A0 ha ZERO LSF; 0.70.0: A1 lascia il bring-up del RTOS (msgq) allo Stadio B; 0.73.0: B-lazy NON avvia il SEC2 (l'HS bootstrappa i GR da solo) -> salto l'avvio e il 2o STARTCPU per una lettura pulita dello status
        wr32(NV_SEC2 + 0x014, 0xffffffff);
        uint32_t c = rd32(NV_SEC2 + 0x100);
        if (c & (1u << 6)) wr32(NV_SEC2 + 0x130, 0x2); else wr32(NV_SEC2 + 0x100, 0x2);
        for (uint32_t t = 0; t < 10000 && !gotMsg; t++) {
            if (rd32(NV_SEC2 + 0xa30) != rd32(NV_SEC2 + 0xa34)) gotMsg = true; else IODelay(100);
        }
        uint32_t head = rd32(NV_SEC2 + 0xa30), tail = rd32(NV_SEC2 + 0xa34);
        putK(P, "sec2-cpuctl", rd32(NV_SEC2 + 0x100));
        putK(P, "msgq-head", head); putK(P, "msgq-tail", tail);
        putK(P, "sec2-mbox0", rd32(NV_SEC2 + 0x040));
        if (gotMsg) {
            uint32_t w[16];
            if (tail >= kSec2Emem) {   // gp102_flcn_pio_emem_rd
                wr32(NV_SEC2 + 0xac0, (1u << 25) | (tail - kSec2Emem));
                for (uint32_t i = 0; i < 16; i++) w[i] = rd32(NV_SEC2 + 0xac4);
            } else {
                wr32(NV_SEC2 + 0x1c0, (1u << 25) | tail);
                for (uint32_t i = 0; i < 16; i++) w[i] = rd32(NV_SEC2 + 0x1c4);
            }
            char raw[16 * 9 + 1]; uint32_t pos = 0;
            for (uint32_t i = 0; i < 16; i++) pos += (uint32_t)snprintf(raw + pos, sizeof raw - pos, "%s%08x", i ? " " : "", w[i]);
            strK(P, "initmsg-raw", raw);
            // nvfw_falcon_msg (unit_id, size, ctrl_flags, seq_id) + nvfw_sec2_msg_init
            char dec[200];
            snprintf(dec, sizeof dec, "unit 0x%02x size %u msg_type %u num_queues %u | q0 off 0x%08x size %u idx %u id %u"
                     " | q1 off 0x%08x size %u idx %u id %u", w[0] & 0xff, (w[0] >> 8) & 0xff, w[1] & 0xff, (w[1] >> 8) & 0xff,
                     w[2], w[3] & 0xffff, (w[3] >> 16) & 0xff, w[3] >> 24, w[4], w[5] & 0xffff, (w[5] >> 16) & 0xff, w[5] >> 24);
            strK(P, "initmsg", dec);
        }
    }
    putK(P, "pmc", rd32(NV_PMC_ENABLE));
    const char *r = fail ? fail :
                    !halted ? "ACR: falcon non fermato" :
                    (fAcrCfg & 0x80000) ? (!bGot ? "0.78.0 TEST 98 (Ramo B i + FIX transcfg(6)): ancora nessun INIT -> confronta t98-tracepc-2 (se ancora 0xfe7d-0xfeb4 la DMA codice WPR e' ferma pur col transcfg: causa #2 descrittore o #3 WPR non leggibile; vedi t98-dmem0/t98-desc-*/t98-dmafault-*) vs t98-transcfg6-pre/post" :
                                           (t97FecsLs && t97GpccsLs) ? "0.78.0 TEST 98: FIX transcfg(6) ha SBLOCCATO la DMA! RTOS INIT + FECS+GPCCS in LS (LSMODE=1) via BOOTSTRAP_FALCON -> via COMPUTE aperta!" :
                                           (t97FecsLs || t97GpccsLs) ? "0.78.0 TEST 98: DMA sbloccata (INIT ricevuto) ma solo UNO dei due GR in LS (vedi t97-fecs-ls/t97-gpccs-ls)" :
                                                                       "0.78.0 TEST 98: FIX transcfg(6) -> RTOS INIT RICEVUTO (DMA WPR sbloccata!); BOOTSTRAP_FALCON non ha messo i GR in LS (vedi t97-fecs-boot/t97-gpccs-boot)") :
                    (fAcrCfg & 0x40000) ? (!bGot ? "0.79.0 TEST 99 (Ramo B i, descrittore FIX loader_config_v1 56B, sera-162): se t98-tracepc-2 ora SUPERA 0xff1f (entra app @0x600) e t98-dmafault 0x04c=0 -> il bootloader v0 ha letto idx=6/base=aWpr+0x1200 e la DMA codice e' partita; se ancora 0xff1a + 0x04c=0x3 rileggere t98-desc-dmaidx(atteso 6)/t98-desc-codebase-lo. Nessun INIT msgq: vedi b-tracepc/b-cpuctl-post/b-mbox0-post" :
                                           (t97FecsLs && t97GpccsLs) ? "0.76.0 TEST 97 (Ramo B i): FECS+GPCCS in LS (LSMODE=1) via SEC2-RTOS BOOTSTRAP_FALCON -> GR bootstrappati, via COMPUTE aperta!" :
                                           (t97FecsLs || t97GpccsLs) ? "0.76.0 TEST 97 (Ramo B i): solo UNO dei due GR in LS (vedi t97-fecs-ls/t97-gpccs-ls e t97-fecs-boot/t97-gpccs-boot)" :
                                                                       "0.76.0 TEST 97 (Ramo B i): RTOS vivo (INIT ricevuto) ma BOOTSTRAP_FALCON non ha messo i GR in LS (vedi t97-fecs-boot/t97-gpccs-boot/error_code)") :
                    (fAcrCfg & 0x20000) ? (mbox0 == 0x0b ? "0.75.0 FIX-CMAC (GR lazy=1): errore 11 PERSISTE (mbox0=0x0b) -> il fix FECS data_size 0xb00 NON basta; resta un 2o mismatch (GPCCS? byte immagine?) - mandare a Linux acr-sctl/sec-mode + dump WPR" :
                                           mbox0 == 0 ? "0.75.0 FIX-CMAC (GR lazy=1): errore 11 SPARITO (mbox0=0) -> CONFERMATO: FECS data_size 0xa00->0xb00 era la causa del CMAC-fail; con lazy=1 i GR restano NS (attesi, li fara' il SEC2-RTOS) - verifica acr-sec-mode=1 LS" :
                                                          "0.75.0 FIX-CMAC (GR lazy=1): mbox0 inatteso (vedi acr-mbox0/acr-sctl/sec-mode/tracepc)") :
                    (fAcrCfg & 0x10000) ? ((blFecsLs && blGpccsLs) ? "B-lazy: FECS+GPCCS in LS (LSMODE) dall'HS ACR al load (lazy=0 onorato) -> SEC2-RTOS NON serve, via COMPUTE GR aperta" :
                                           (blFecsLs || blGpccsLs) ? "B-lazy: solo UNO dei due GR in LS (vedi bl-fecs-ls/bl-gpccs-ls e bl-*-sctl)" :
                                                                     "B-lazy: FECS/GPCCS restano NS (lazy=0 non onorato da AcrLoad gp102 -> serve SEC2-RTOS; mandare dump IMEM a Linux)") :
                    (fAcrCfg & 0x8000) ? (bGot ? "B: SEC2 RTOS avviato e INIT ricevuto sulla msgq (A1 confermato al 100%, RTOS vivo -> Fase 2c FECS/GPCCS)" :
                                          "B: STARTCPU dato dallo stato LS-halted ma nessun INIT su msgq (vedi b-tracepc/b-cpuctl-post/b-mbox0-post)") :
                    (fAcrCfg & 0x4000) ? (!wprOk ? "A1: HS fermato ma WPR non programmata (vedi tracepc/mbox0)" :
                                          (a1WprStatus == 6 || a1WprStatus == 4) ? "A1: LSF SEC2 VALIDATO (status DONE/READY) -> RTOS bootstrappabile (Stadio B)" :
                                          (a1WprStatus == 2 || a1WprStatus == 3) ? "A1: HS ha girato e letto la WPR ma validazione firma FALLITA (status CODE/DATA_FAILED)" :
                                          mbox0 != 0 ? "A1: HS fermato, mbox0 != 0 (codice ACR)" :
                                                       "A1: HS eseguito (mbox0=0, WPR programmata) ma status LSF non DONE (vedi a1-wpr-status/a1-shadow-status)") :
                    (fAcrCfg & 0x2000) ? (wprOk ? "A0: HS nouveau ESEGUITO e WPR programmata (host-driving SBLOCCATO -> Stadio A1/B)" :
                                          mbox0 != 0 ? "A0: HS fermato, mbox0 != 0 (codice ACR; HS gira ma WPR non programmata)" :
                                                       "A0: fermato ma WPR non programmata, mbox0=0 (vedi tracepc/sec-mode: HS forse non partito)") :
                    mbox0 != 0 ? "ACR: mailbox errata" :
                    !wprOk ? "WPR non configurata" :
                    !gotMsg ? "SEC2 senza messaggio" : "ACR eseguito, SEC2 avviato";
    strK(P, "result", r);
    PSLOG("ACR: %s (%u ms, mbox 0x%08x 0x%08x, WPR 0x%08x-0x%08x)", r, ms, mbox0, mbox1, ws, wl);
    if (fecs) {
        bool up = fecsTest(!fail && halted && mbox0 == 0 && wprOk && gotMsg);
        bool gold = false;
        if (golden && up) gold = goldenTest();
        else if (golden) strK("golden", "result", "non eseguito (FECS)");
        if (grch && gold) grchTest(cp);
        else if (grch) strK("grch", "result", "non eseguito (golden)");
        if (cp && !gold) strK(fMt ? "mt" : "cp", "result", "non eseguito (golden o FECS)");
    }
    // 0.31.0 (ANALISI_43): ACR-1 = prova a vuoto del bootstrap del PMU (falcon id 0). Nessun GR, nessun clock.
    // Esito in PS-pmu-* : "boot-msg" (le 4 parole di risposta) decide. Un "errore di firma" = la via meccanica è aperta.
    if (pmuDry) {
        const char *P2 = "pmu";
        bool acrOk = !fail && halted && mbox0 == 0 && wprOk && gotMsg;
        if (!acrOk) { strK(P2, "result", "non eseguito (ACR)"); }
        else {
            wr32(NV_SEC2 + 0xa34, rd32(NV_SEC2 + 0xa30));   // consuma il messaggio init di SEC2 (come fecsTest)
            wr32(NV_SEC2 + 0x004, 0x40);
            const char *e = sec2Bootstrap(0, "boot", P2);   // scrive pmu/boot-us e pmu/boot-msg
            if (e) strK(P2, "result", e);                   // es. "SEC2: errore nel bootstrap" = raggiunto il controllo firma
            else   strK(P2, "result", "PMU bootstrap: nessun errore (firma accettata?!)");
        }
    }
    // 0.66.0 (Linux sera-134 TEST 2): sonda READ-ONLY FECS/GPCCS per la viabilita' del pivot compute.
    // Abilita PGRAPH (PMC_ENABLE bit12 = kGrPmc, unico write, reversibile), poi legge i registri falcon gr
    // (CPUCTL/MAILBOX0) e un registro clock priv-gated (GPCPLL_CFG 0x137000, GPC2CLK_OUT 0x137250) prima/dopo.
    // Valori falcon plausibili (CPUCTL 0x0/0x10/0x40, MAILBOX qualunque) => gr accessibili senza secure-boot => pivot vivo.
    // Readback 0xbadf.... => decode-trap/priv-gate => stesso ostacolo => pivot da ripensare.
    // Dietro acr-cfg bit 0x800 (run 0x9f8), cosi' il boot e2056 (0x1f8) resta pristino. Gira DOPO tutti i readout TEST 1.
    if (fAcrCfg & 0x800) {
        const char *G = "gr";
        uint32_t pmcB = rd32(NV_PMC_ENABLE);
        putK(G, "pmc-before", pmcB);
        putK(G, "pgraph-bit12-before", (pmcB >> 12) & 1);
        putK(G, "gate-gpcpll-cfg-before", rd32(0x137000));     // priv-gated: era 0xbadf5040 in TEST_78/79
        putK(G, "gate-gpc2clk-out-before", rd32(0x137250));
        mask32(NV_PMC_ENABLE, kGrPmc, kGrPmc);                 // abilita PGRAPH (bit12)
        (void)rd32(NV_PMC_ENABLE);
        IODelay(20);
        uint32_t pmcA = rd32(NV_PMC_ENABLE);
        putK(G, "pmc-after", pmcA);
        strK(G, "pgraph-enabled", (pmcA & kGrPmc) ? "Yes" : "No");
        putK(G, "fecs-cpuctl", rd32(0x409100));                // FECS base 0x409000
        putK(G, "fecs-mailbox0", rd32(0x409040));
        putK(G, "fecs-irq", rd32(0x409400));
        putK(G, "fecs-cpuctl-alias", rd32(0x409104));
        putK(G, "gpccs-cpuctl", rd32(0x41a100));               // GPCCS base 0x41A000
        putK(G, "gpccs-mailbox0", rd32(0x41a040));
        putK(G, "gate-gpcpll-cfg-after", rd32(0x137000));      // cambia il gating dopo l'enable PGRAPH?
        putK(G, "gate-gpc2clk-out-after", rd32(0x137250));
        mask32(NV_PMC_ENABLE, kGrPmc, pmcB & kGrPmc);          // ripristina bit12 com'era (reversibile)
        (void)rd32(NV_PMC_ENABLE);
        putK(G, "pmc-restored", rd32(NV_PMC_ENABLE));
    }
    // 0.68.0 (sera-135 esperimento B, pivot compute): un falcon PGRAPH (FECS/GPCCS) esegue codice NS arbitrario?
    // SEC2 NO (radice HS BROM, secret=3: TEST-beta ha provato che un marker NS non parte). FECS/GPCCS NON hanno quella
    // radice HS: e' l'intera premessa del pivot compute. Test decisivo = stesso schema di TEST-beta ma sul falcon gr:
    // carico il marker NS minimo kMicroMark (iowr I[]: MAILBOX1=0xAA, MAILBOX0=0xD1, exit) in IMEM a offset 0, tag 0,
    // NON-secure; BOOTVEC=0; STARTCPU; leggo MAILBOX. iowr I[] e' interno al falcon che gira => il marker e' portabile
    // da SEC2 a FECS/GPCCS senza modifiche. Offset 0/tag 0/bootvec 0 = convenzione legacy gf100 (fecs non-secure).
    //   stub-run=Yes (mb0=0xd1, mb1=0xaa) => il falcon gr ESEGUE codice NS => pivot compute APERTO senza ACR/SEC2
    //     (prossimo passo: caricare il ctxsw ucode vero fecs_inst/fecs_data).
    //   stub-run=No (mb0=0, halt) => anche il gr blocca il codice NS => pivot via host chiuso come SEC2.
    // Reversibile: reset PGRAPH a fine blocco cancella le IMEM scritte. Nessuna scrittura clock/secure, nessuna DMA.
    // Dietro acr-cfg bit 0x1000 (run 0x11f8 = e2056 0x1f8 + gr-ns-stub). Gira DOPO tutti i readout e2056/0x800.
    if (fAcrCfg & 0x1000) {
        const char *G = "grs";
        uint8_t mk[32];                                        // kMicroMark (22B) zero-pad a multiplo di 4 (le32 legge 4B)
        for (uint32_t i = 0; i < kMicroMarkLen; i++) mk[i] = kMicroMark[i];
        for (uint32_t i = kMicroMarkLen; i < 32; i++) mk[i] = 0;
        uint32_t pmcB = rd32(NV_PMC_ENABLE);
        putK(G, "pmc-before", pmcB);
        mask32(NV_PMC_ENABLE, kGrPmc, kGrPmc);                 // abilita PGRAPH (bit12)
        (void)rd32(NV_PMC_ENABLE);
        bool memOk = waitReg(NV_FECS + 0x10c, 0x6, false, 10000);   // fine scrub memoria falcon (gm200_flcn_reset_wait_mem)
        strK(G, "fecs-scrub-ok", memOk ? "Yes" : "No");
        static const struct { const char *n; uint32_t base; } grf[] = {
            { "fecs", NV_FECS }, { "gpccs", NV_GPCCS },
        };
        for (const auto &f : grf) {
            char k[48];
            snprintf(k, sizeof k, "%s-hwcfg", f.n);        putK(G, k, rd32(f.base + 0x108));
            snprintf(k, sizeof k, "%s-sctl-before", f.n);  putK(G, k, rd32(f.base + 0x240));
            wr32(f.base + 0x040, 0);                       // MAILBOX0 = 0
            wr32(f.base + 0x044, 0);                       // MAILBOX1 = 0
            wr32(f.base + 0x10c, 0);                       // DMACTL = 0 (nessuna DMA)
            wr32(f.base + 0x180, (1u << 24) | 0x000);      // IMEMC: AINCW, offset 0
            wr32(f.base + 0x188, 0);                       // IMEMT: tag 0
            for (uint32_t i = 0; i < 0x100; i += 4) wr32(f.base + 0x184, i < 32 ? le32(mk, i) : 0);  // marker + pad a 256
            uint32_t vok = 1;                              // readback-verify delle parole del marker
            wr32(f.base + 0x180, (1u << 25) | 0x000);      // IMEMC: AINCR (lettura)
            for (uint32_t i = 0; i < 24; i += 4) if (rd32(f.base + 0x184) != le32(mk, i)) vok = 0;
            snprintf(k, sizeof k, "%s-load-ok", f.n);      strK(G, k, vok ? "Yes" : "No");
            wr32(f.base + 0x104, 0);                       // BOOTVEC = 0
            wr32(f.base + 0x100, 0x2);                     // CPUCTL = STARTCPU
            bool grHalt = false; uint32_t mb0 = 0;
            for (uint32_t t = 0; t < 50000; t++) {
                mb0 = rd32(f.base + 0x040);
                if (mb0 == 0xd1) { grHalt = true; break; }
                if (rd32(f.base + 0x100) & 0x10) { grHalt = true; break; }
                IODelay(100);
            }
            mb0 = rd32(f.base + 0x040);
            uint32_t mb1 = rd32(f.base + 0x044), cc = rd32(f.base + 0x100);
            snprintf(k, sizeof k, "%s-stub-mb0", f.n);     putK(G, k, mb0);
            snprintf(k, sizeof k, "%s-stub-mb1", f.n);     putK(G, k, mb1);
            snprintf(k, sizeof k, "%s-stub-cpuctl", f.n);  putK(G, k, cc);
            snprintf(k, sizeof k, "%s-sctl-after", f.n);   putK(G, k, rd32(f.base + 0x240));
            snprintf(k, sizeof k, "%s-exci", f.n);         putK(G, k, rd32(f.base + 0x16c));
            snprintf(k, sizeof k, "%s-halted", f.n);       strK(G, k, grHalt ? "Yes" : "No");
            snprintf(k, sizeof k, "%s-stub-run", f.n);     strK(G, k, (mb0 == 0xd1 && mb1 == 0xaa) ? "Yes" : "No");
        }
        mask32(NV_PMC_ENABLE, kGrPmc, 0);                  // spegni PGRAPH (reset: cancella IMEM scritte)
        (void)rd32(NV_PMC_ENABLE);
        IODelay(20);
        mask32(NV_PMC_ENABLE, kGrPmc, pmcB & kGrPmc);      // ripristina bit12 com'era
        (void)rd32(NV_PMC_ENABLE);
        putK(G, "pmc-restored", rd32(NV_PMC_ENABLE));
    }
}

// ===== 0.19.0 (ANALISI_18): FECS e GPCCS =====
#include "gr_init_01.h"      // generato da acr/genera_grinit_01.py: kGrInit

const char *PascalPost::grInitTrace() {
    for (const auto &e : kGrInit) {
        if (e[0] == 0xffffffffu) {                          // gf100_gr_wait_idle
            bool idle = false;
            for (uint32_t t = 0; t < 20000 && !idle; t++) {
                (void)rd32(0x400700);
                idle = !(rd32(0x40060c) & 1);
                if (!idle) IODelay(100);
            }
            if (!idle) return "GR occupato dopo l'init";
            continue;
        }
        uint32_t v = e[1];
        if (e[0] == 0x4188b4) v = kFbMmuWrF >> 8;
        if (e[0] == 0x4188b8) v = kFbMmuRdF >> 8;
        wr32(e[0], v);
    }
    return nullptr;
}

// gp102_sec2_acr_bootstrap_falcon sulla coda 0 (0x01000000, 128 byte); risposta sulla coda messaggi (0x01000080, 128 byte)
const char *PascalPost::sec2Bootstrap(uint32_t id, const char *name, const char *domain) {
    const char *P = domain;
    char key[48];
    uint32_t head = rd32(NV_SEC2 + 0xa00), tail = rd32(NV_SEC2 + 0xa04);
    if (head != tail || head < kSec2Emem || head + 0x10 > kSec2Emem + 0x80 || (head & 3)) return "coda comandi in stato inatteso";
    uint32_t mt = rd32(NV_SEC2 + 0xa34);
    if (rd32(NV_SEC2 + 0xa30) != mt || mt < kSec2Emem + 0x80 || mt + 0x10 > kSec2Emem + 0x100) return "coda messaggi in stato inatteso";
    wr32(NV_SEC2 + 0xac0, (1u << 24) | (head - kSec2Emem));
    wr32(NV_SEC2 + 0xac4, 0x00031008);                      // unità ACR, 16 byte, STATUS | INTR, sequenza 0
    wr32(NV_SEC2 + 0xac4, 0);                               // BOOTSTRAP_FALCON
    wr32(NV_SEC2 + 0xac4, 0);                               // RESET_YES
    wr32(NV_SEC2 + 0xac4, id);
    wr32(NV_SEC2 + 0xa00, head + 0x10);
    uint64_t t0 = nowNs();
    bool got = false;
    for (uint32_t t = 0; t < 20000 && !got; t++) {
        got = rd32(NV_SEC2 + 0xa30) != mt;
        if (!got) IODelay(100);
    }
    snprintf(key, sizeof key, "%s-us", name); putK(P, key, (uint32_t)((nowNs() - t0) / 1000));
    if (!got) return "SEC2 non risponde al comando";
    uint32_t w[4];
    wr32(NV_SEC2 + 0xac0, (1u << 25) | (mt - kSec2Emem));
    for (uint32_t i = 0; i < 4; i++) w[i] = rd32(NV_SEC2 + 0xac4);
    char raw[48]; snprintf(raw, sizeof raw, "%08x %08x %08x %08x", w[0], w[1], w[2], w[3]);
    snprintf(key, sizeof key, "%s-msg", name); strK(P, key, raw);
    wr32(NV_SEC2 + 0xa34, mt + 0x10);
    wr32(NV_SEC2 + 0x004, 0x40);
    if ((w[0] & 0xffff) != 0x1008 || (w[1] & 0xff) != 0) return "messaggio di SEC2 inatteso";
    if (w[2] != 0) return "SEC2: errore nel bootstrap";
    if (w[3] != id) return "SEC2: falcon diverso nella risposta";
    return nullptr;
}

// 0.76.0 TEST 97 (Linux sera-156, Ramo B opzione (i)): BOOTSTRAP_FALCON sulle code CMDQ/MSGQ rilocate dall'INIT del
// RTOS, con l'encoding 16 byte byte-esatto di sera-156 §5.1 (hdr unit_id=0x08/size=0x10/ctrl_flags=0x00/seq_id=0x00,
// cmd_type=0x00, flags=0x00000000 RESET_YES, falcon_id). Gestisce il wrap della ring. Lascio sec2Bootstrap() intatto
// (code a offset fisso, collaudato per pmuDry). Protocollo code identico: CMDQ 0xa00/0xa04, MSGQ 0xa30/0xa34; EMEM via
// EMEMC(0xac0)/EMEMD(0xac4), BIT24 autoincr-wr, BIT25 autoincr-rd; offset reale = indirizzo coda - kSec2Emem.
const char *PascalPost::sec2BootstrapB(uint32_t id, const char *name, const char *domain,
                                       uint32_t cmdBase, uint32_t cmdSize, uint32_t msgBase, uint32_t msgSize) {
    const char *P = domain;
    char key[48];
    uint32_t head = rd32(NV_SEC2 + 0xa00), tail = rd32(NV_SEC2 + 0xa04);
    if (head != tail || head < cmdBase || head + 0x10 > cmdBase + cmdSize || (head & 3)) return "coda comandi in stato inatteso";
    uint32_t mt = rd32(NV_SEC2 + 0xa34);
    if (rd32(NV_SEC2 + 0xa30) != mt || mt < msgBase || mt + 0x10 > msgBase + msgSize) return "coda messaggi in stato inatteso";
    // scrivo i 16 byte del comando in EMEM all'offset della testa CMDQ (gp102_flcn_pio_emem_wr)
    wr32(NV_SEC2 + 0xac0, (1u << 24) | (head - kSec2Emem));
    wr32(NV_SEC2 + 0xac4, 0x00001008);                      // hdr: unit_id=0x08 (ACR), size=0x10, ctrl_flags=0x00, seq_id=0x00
    wr32(NV_SEC2 + 0xac4, 0);                               // cmd_type=0x00 (BOOTSTRAP_FALCON) + padding
    wr32(NV_SEC2 + 0xac4, 0);                               // flags=0x00000000 (RESET_YES: resetta il target prima del bootstrap)
    wr32(NV_SEC2 + 0xac4, id);                              // falcon_id (FECS=2, GPCCS=3)
    uint32_t nh = head + 0x10; if (nh + 0x10 > cmdBase + cmdSize) nh = cmdBase;   // avanzo la testa CMDQ, wrap entro la ring
    wr32(NV_SEC2 + 0xa00, nh);
    uint64_t t0 = nowNs();
    bool got = false;
    for (uint32_t t = 0; t < 50000 && !got; t++) {          // ~ fino a 5+ ms (bootstrap FECS/GPCCS puo' richiedere ms)
        got = rd32(NV_SEC2 + 0xa30) != mt;
        if (!got) IODelay(100);
    }
    snprintf(key, sizeof key, "%s-us", name); putK(P, key, (uint32_t)((nowNs() - t0) / 1000));
    if (!got) return "SEC2 non risponde al comando";
    // risposta nv_sec2_acr_bootstrap_falcon_msg: w[0]=hdr, w[1]=msg_type, w[2]=error_code, w[3]=falcon_id
    uint32_t w[4];
    wr32(NV_SEC2 + 0xac0, (1u << 25) | (mt - kSec2Emem));
    for (uint32_t i = 0; i < 4; i++) w[i] = rd32(NV_SEC2 + 0xac4);
    char raw[48]; snprintf(raw, sizeof raw, "%08x %08x %08x %08x", w[0], w[1], w[2], w[3]);
    snprintf(key, sizeof key, "%s-msg", name); strK(P, key, raw);
    uint32_t nt = mt + 0x10; if (nt + 0x10 > msgBase + msgSize) nt = msgBase;    // avanzo la coda messaggi, wrap entro la ring
    wr32(NV_SEC2 + 0xa34, nt);
    wr32(NV_SEC2 + 0x004, 0x40);                            // ack IRQ
    if ((w[0] & 0xffff) != 0x1008) return "messaggio di SEC2 inatteso";
    if (w[2] != 0) return "SEC2: error_code != 0 nel bootstrap";
    if (w[3] != id) return "SEC2: falcon diverso nella risposta";
    return nullptr;
}

uint32_t PascalPost::fecsAsk(uint32_t data, uint32_t mthd, uint32_t timeoutUs) {
    wr32(0x409800, 0); wr32(0x409500, data); wr32(0x409504, mthd);
    if (!timeoutUs) return 0;
    for (uint32_t t = 0; t < timeoutUs; t += 10) {
        uint32_t v = rd32(0x409800);
        if (v) return v;
        IODelay(10);
    }
    return 0;
}

bool PascalPost::fecsTest(bool acrOk) {
    const char *P = "fecs", *fail = nullptr, *stage = "ACR";
    uint32_t sCtx = 0, sZcull = 0, sPm = 0;
    if (!acrOk) fail = "ACR non riuscito";
    if (!fail) {                                            // il messaggio di init va consumato (traccia: 0xa34 = 0x010000a0)
        stage = "coda";
        wr32(NV_SEC2 + 0xa34, rd32(NV_SEC2 + 0xa30));
        wr32(NV_SEC2 + 0x004, 0x40);
    }
    if (!fail) {                                            // reset di GR via PMC
        stage = "reset GR";
        mask32(NV_PMC_ENABLE, kGrPmc, 0); (void)rd32(NV_PMC_ENABLE); IODelay(20);
        mask32(NV_PMC_ENABLE, kGrPmc, kGrPmc);
        putK(P, "pmc", rd32(NV_PMC_ENABLE));
        IODelay(100);
        char t[80];
        snprintf(t, sizeof t, "409604 %08x 502608 %08x 50a608 %08x", rd32(0x409604), rd32(0x502608), rd32(0x50a608));
        strK(P, "gr-topologia", t);
        if (rd32(0x409604) != 0x02020002) fail = "topologia GR diversa dalla traccia";
    }
    if (!fail) { stage = "init GR"; fail = grInitTrace(); putK(P, "400700", rd32(0x400700)); }
    if (!fail) { stage = "bootstrap FECS"; fail = sec2Bootstrap(2, "fecs-boot"); }
    if (!fail) { stage = "bootstrap GPCCS"; fail = sec2Bootstrap(3, "gpccs-boot"); }
    if (!fail) {
        stage = "avvio";
        wr32(0x409800, 0); wr32(0x41a10c, 0); wr32(0x40910c, 0);
        uint32_t g = rd32(0x41a100), f = rd32(0x409100);
        putK(P, "gpccs-cpuctl", g); putK(P, "fecs-cpuctl", f);
        wr32((g & 0x40) ? 0x41a130 : 0x41a100, 2);
        wr32((f & 0x40) ? 0x409130 : 0x409100, 2);
        bool up = false;
        for (uint32_t t = 0; t < 20000 && !up; t++) { up = rd32(0x409800) & 1; if (!up) IODelay(100); }
        putK(P, "409800", rd32(0x409800));
        putK(P, "fecs-cpuctl-dopo", rd32(0x409100)); putK(P, "gpccs-cpuctl-dopo", rd32(0x41a100));
        if (!up) fail = "FECS non pronto";
    }
    if (!fail) {
        stage = "domande";
        (void)fecsAsk(0x7fffffff, 0x21, 0);
        sCtx = fecsAsk(0, 0x10, 2000000);
        sZcull = fecsAsk(0, 0x16, 2000000);
        sPm = fecsAsk(0, 0x25, 2000000);
        putK(P, "size-ctx", sCtx); putK(P, "size-zcull", sZcull); putK(P, "size-pm", sPm);
        if (!sCtx || !sZcull || !sPm) fail = "FECS non risponde";
    }
    bool same = sCtx == 0x62400 && sZcull == 0x50400 && sPm == 0x1d00;
    strK(P, "same-as-nouveau", same ? "Yes" : "No");
    strK(P, "stage", stage);
    const char *r = fail ? fail : same ? "FECS e GPCCS avviati" : "FECS risponde, valori diversi dalla traccia";
    strK(P, "result", r);
    PSLOG("FECS: %s (%s; ctx 0x%x zcull 0x%x pm 0x%x)", r, stage, sCtx, sZcull, sPm);
    return !fail && same;
}

// 0.80.0 TEST 100 (Linux sera-164): CONTINUAZIONE della pipeline COMPUTE dallo stato Ramo B (i) gia' valido
// (FECS+GPCCS in LS via SEC2-RTOS BOOTSTRAP_FALCON, dall'INIT del descrittore-fix 56B di 0.79.0). Il messaggio di
// init e' gia' stato consumato (t97), i falcon gr sono gia' bootstrappati: NON ri-bootstrappo e NON resetto GR via
// PMC (quel reset farebbe decadere lo stato LS). Faccio solo: §4 letture gratis (clock ex-0xbadf5040 ora che il
// secure-boot e' fatto + floorsweeping + topologia), FASE A grInitTrace() (init PGRAPH, MMIO pack nouveau), FASE B
// falcon_start (CPUCTL=2 su FECS/GPCCS, gestendo l'alias 0x40) + poll 0x409800&1, e i metodi FECS (watchdog 0x21,
// discover_image_size 0x10, zcull 0x16, pm 0x25). Milestone: sCtx != 0 = FECS vivo e risponde ai metodi.
void PascalPost::grUpRamoB() {
    const char *P = "t100", *fail = nullptr, *stage = "letture";
    // §4 letture gratis (sola lettura, nessuna scrittura): Linux ha chiesto di ri-sondare questi registri ora che
    // FECS/GPCCS sono in LS (nel TEST 78/79 0x137000 era 0xbadf5040 priv-gated).
    char clk[120];
    snprintf(clk, sizeof clk, "137000 %08x 137004 %08x 13701c %08x 13702c %08x 13703c %08x 137250 %08x",
             rd32(0x137000), rd32(0x137004), rd32(0x13701c), rd32(0x13702c), rd32(0x13703c), rd32(0x137250));
    strK(P, "clock", clk);
    char vfs[96];
    snprintf(vfs, sizeof vfs, "vid 020340 %08x 020344 %08x | fs 022430 %08x 022438 %08x",
             rd32(0x020340), rd32(0x020344), rd32(0x022430), rd32(0x022438));
    strK(P, "vid-floorsweep", vfs);
    char top[80];
    snprintf(top, sizeof top, "409604 %08x 502608 %08x 50a608 %08x", rd32(0x409604), rd32(0x502608), rd32(0x50a608));
    strK(P, "gr-topologia", top);
    putK(P, "topologia-ok", rd32(0x409604) == 0x02020002 ? 1 : 0);   // atteso 2 GPC su GP107; non blocca (nessun reset)
    // FASE A: init PGRAPH (MMIO pack nouveau gf100_gr_init). Nessun reset PMC: i falcon restano in LS.
    stage = "init GR";
    fail = grInitTrace();
    putK(P, "400700", rd32(0x400700));
    // FASE B: avvio dei falcon ctxsw (STARTCPU). I falcon sono in LS, caricati dall'ACR, ancora halted.
    if (!fail) {
        stage = "avvio";
        wr32(0x409800, 0); wr32(0x41a10c, 0); wr32(0x40910c, 0);
        uint32_t g = rd32(0x41a100), f = rd32(0x409100);
        putK(P, "gpccs-cpuctl", g); putK(P, "fecs-cpuctl", f);
        wr32((g & 0x40) ? 0x41a130 : 0x41a100, 2);
        wr32((f & 0x40) ? 0x409130 : 0x409100, 2);
        bool up = false;
        for (uint32_t t = 0; t < 20000 && !up; t++) { up = rd32(0x409800) & 1; if (!up) IODelay(100); }
        putK(P, "409800", rd32(0x409800));
        putK(P, "fecs-cpuctl-dopo", rd32(0x409100)); putK(P, "gpccs-cpuctl-dopo", rd32(0x41a100));
        if (!up) fail = "FECS non pronto (0x409800 bit0=0 dopo falcon_start)";
    }
    // Metodi FECS (mailbox): watchdog, poi le tre discovery di dimensione. sCtx != 0 = traguardo TEST 100.
    uint32_t sCtx = 0, sZcull = 0, sPm = 0;
    if (!fail) {
        stage = "domande";
        (void)fecsAsk(0x7fffffff, 0x21, 0);                 // set_watchdog (fire-and-forget)
        sCtx = fecsAsk(0, 0x10, 2000000);                   // discover_image_size (atteso 0x62400)
        sZcull = fecsAsk(0, 0x16, 2000000);                 // zcull size (atteso 0x50400)
        sPm = fecsAsk(0, 0x25, 2000000);                    // pm size (atteso 0x1d00)
        putK(P, "size-ctx", sCtx); putK(P, "size-zcull", sZcull); putK(P, "size-pm", sPm);
        if (!sCtx) fail = "FECS non risponde al metodo discover_image_size (0x10)";
    }
    bool same = sCtx == 0x62400 && sZcull == 0x50400 && sPm == 0x1d00;
    strK(P, "same-as-nouveau", same ? "Yes" : "No");
    strK(P, "stage", stage);
    const char *r = fail ? fail :
                    same ? "*** TEST 100 RISOLUTIVO: FECS+GPCCS avviati e discovery = traccia nouveau (ctx 0x62400/zcull 0x50400/pm 0x1d00). Pipeline COMPUTE viva. ***" :
                           "TEST 100: FECS risponde ai metodi (sCtx != 0) ma le dimensioni differiscono dalla traccia (vedi PS-t100-size-*)";
    strK(P, "result", r);
    PSLOG("TEST 100: %s (%s; ctx 0x%x zcull 0x%x pm 0x%x)", r, stage, sCtx, sZcull, sPm);
    // 0.81.0 (Linux sera-166): se bit 0x400, diagnostica Q-clock/Q-floorsweep a SOLE LETTURE (nessuna scrittura, LS preservato).
    if (fAcrCfg & 0x400) clockGateDiag();
}

// 0.81.0 (Linux sera-166 §3): il poison 0xbadf5040 su 0x137xxx NON dipende dal secure-boot (confermato TEST 100): e' il
// PRIV ring. Dump fault-capture del privring + init privring (ipotesi Linux n.1: init host-side mancante) + PPC mask per GPC
// (Q-floorsweep: il kext non modella i PPC, il dato va letto da HW). TUTTE LETTURE: nessun wr32, LS intatto.
void PascalPost::clockGateDiag() {
    const char *P = "t101";
    putK(P, "137000-ri", rd32(0x137000));                  // riletto subito prima dei fault (atteso 0xbadf5040)
    char b[112];
    snprintf(b, sizeof b, "121c58 %08x 121c5c %08x", rd32(0x121c58), rd32(0x121c5c));
    strK(P, "privring-intr", b);                           // intr0 / intr1
    snprintf(b, sizeof b, "121c70 %08x 121c74 %08x 121c78 %08x", rd32(0x121c70), rd32(0x121c74), rd32(0x121c78));
    strK(P, "privring-nr", b);                             // hubnr / ropnr / gpcnr
    snprintf(b, sizeof b, "122120 %08x 122124 %08x 122128 %08x", rd32(0x122120), rd32(0x122124), rd32(0x122128));
    strK(P, "hub0-fault", b);                              // addr / data / stat  <-- il piu' probabile (sera-166 §3)
    snprintf(b, sizeof b, "128120 %08x 128124 %08x 128128 %08x", rd32(0x128120), rd32(0x128124), rd32(0x128128));
    strK(P, "gpc0-fault", b);                              // addr / data / stat GPC0
    snprintf(b, sizeof b, "122310 %08x 12232c %08x 122330 %08x 122334 %08x 122348 %08x",
             rd32(0x122310), rd32(0x12232c), rd32(0x122330), rd32(0x122334), rd32(0x122348));
    strK(P, "privring-init", b);                           // ipotesi n.1: se != valori gf100_privring_init, init mancante
    snprintf(b, sizeof b, "500c08 %08x 508c08 %08x", rd32(0x500c08), rd32(0x508c08));
    strK(P, "ppc-mask", b);                                // GPC_UNIT base 0x500000 stride 0x8000: ppc_mask GPC0 / GPC1
    PSLOG("Q-clock diag: 137000=%08x hub0-fault(addr/data/stat) via PS-t101-hub0-fault", rd32(0x137000));
}

// ===== 0.20.0 (ANALISI_27): contesto GR golden =====
#include "gr_golden_01.h"    // generato da acr/genera_golden_01.py: kGolden, kGoldenRef
static constexpr uint32_t kGdBase = 0x03000000;             // VRAM fisica, libera da ogni altra prova
static constexpr uint32_t kGdInst = kGdBase, kGdPd3 = kGdBase + 0x1000, kGdPd2 = kGdBase + 0x2000, kGdPd1 = kGdBase + 0x3000;
static constexpr uint32_t kGdPd0 = kGdBase + 0x4000, kGdPt = kGdBase + 0x5000;   // tre tabelle da 4 KiB
static constexpr uint32_t kGdBundle = kGdBase + 0x10000, kGdPool = kGdBase + 0x20000;
static constexpr uint32_t kGdAttrib = kGdBase + 0x40000, kGdCtx = kGdBase + 0x170000;
static constexpr uint32_t kGdEnd = kGdBase + 0x253000;
static constexpr uint32_t kGdCtxVa = 0x377000, kGdReserved = 0x80000;
static const struct { uint32_t va, pa, size, flags; } kGdMap[] = {   // VA e dimensioni della traccia di nouveau
    { 0x016000, kGdBundle, 0x3000, 0x21 }, { 0x230000, kGdPool, 0x20000, 0x21 },
    { 0x250000, kGdAttrib, 0x127000, 0x21 }, { kGdCtxVa, kGdCtx, 0xe3000, 0x01 },
};

bool PascalPost::grWaitIdle() {
    for (uint32_t t = 0; t < 20000; t++) {
        (void)rd32(0x400700);
        (void)rd32(0x002640);
        if (!(rd32(0x40060c) & 1)) return true;
        IODelay(100);
    }
    return false;
}

bool PascalPost::goldenMem() {
    if (!fBar1 || fBar1->getLength() < kGdEnd) return false;
    for (uint32_t a = kGdBase; a < kGdEnd; a += 4) vW(a, 0);
    vW(kGdPd3, gp100Pde(kGdPd2));
    vW(kGdPd2, gp100Pde(kGdPd1));
    vW(kGdPd1, gp100Pde(kGdPd0));
    for (uint32_t i = 0; i < 3; i++) vW(kGdPd0 + i * 16 + 8, gp100Pde(kGdPt + i * 0x1000));
    for (const auto &m : kGdMap)
        for (uint32_t o = 0; o < m.size; o += 0x1000) ptSet(kGdPt, (m.va + o) >> 12, m.pa + o, m.flags);
    vW(kGdInst + 0x200, kGdPd3 | (1u << 10) | (1u << 11));
    vW(kGdInst + 0x208, 0xffffffffu);
    vW(kGdInst + 0x20c, 0x0001ffffu);
    vW(kGdInst + 0x210, (kGdCtxVa + kGdReserved) | 4);
    vW(kGdInst + 0x214, 0);
    OSSynchronizeIO();
    if (vR(kGdInst + 0x200) != (kGdPd3 | (1u << 10) | (1u << 11)) || vR(kGdInst + 0x210) != 0x3f7004) return false;
    for (const auto &m : kGdMap)
        for (uint32_t o = 0; o < m.size; o += 0x1000)
            if (vR(kGdPt + ((m.va + o) >> 12) * 8) != (((m.pa + o) >> 4) | m.flags)) return false;
    waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
    wr32(NV_MMU_INV_PDB, (kGdPd3 >> 12) << 4);
    wr32(NV_MMU_INV_PDB_HI, 0);
    wr32(NV_MMU_INV_TRIGGER, 0x80000001);
    return waitReg(NV_MMU_CTRL, 0x00008000, true, 2000);
}

bool PascalPost::fecsWait(uint32_t okBit, uint32_t errBit, const char *name) {
    uint32_t v = 0; bool ok = false;
    for (uint32_t t = 0; t < 200000; t++) {
        v = rd32(0x409800);
        if (v & errBit) break;
        if (v & okBit) { ok = true; break; }
        IODelay(10);
    }
    putK("golden", name, v);
    return ok;
}

bool PascalPost::goldenTest() {
    const char *P = "golden", *fail = nullptr, *stage = "memoria";
    uint32_t diff = 0, nonZero = 0, done = 0;
    bool head = false, bound = false;
    strK(P, "result", "in corso");
    uint64_t t0 = nowNs();
    if (!goldenMem()) fail = "memoria, tabelle o TLB";
    if (!fail) {                                            // gf100_grctx_generate: FE_PWR_MODE e reset di FECS
        stage = "reset FECS";
        wr32(0x404170, 0x12);
        bool ok = waitReg(0x404170, 0x10, false, 2000000);
        wr32(0x409614, 0x70); IODelay(10);
        mask32(0x409614, 0x700, 0x700); IODelay(10); (void)rd32(0x409614);
        wr32(0x404170, 0x10);
        ok = waitReg(0x404170, 0x10, false, 2000000) && ok;
        wr32(0x40802c, 1);
        if (!ok) fail = "0x404170 non torna pronto";
    }
    if (!fail) {
        stage = "bind (metodo 3)";
        mask32(0x409800, 0x30, 0);
        wr32(0x409500, 0x80000000u | (kGdInst >> 12));
        wr32(0x409504, 3);
        bound = fecsWait(0x10, 0x20, "409800-bind");
        if (!bound) fail = "FECS rifiuta il contesto (metodo 3)";
    }
    if (!fail) {
        stage = "scritture";
        vW(kGdCtx + 0x1c, 1); vW(kGdCtx + 0x20, 0); vW(kGdCtx + 0x28, 0); vW(kGdCtx + 0x2c, 0);
        OSSynchronizeIO(); (void)vR(kGdCtx + 0x1c);
        for (const auto &e : kGolden) {
            if (e[0] == 0xffffffffu) { if (!grWaitIdle()) { fail = "GR occupato"; break; } }
            else {
                wr32(e[0], e[1]);
                if (e[0] == 0x400200 && !waitReg(0x400700, 0x4, false, 2000000)) { fail = "icmd non finito (0x400700)"; break; }
            }
            done++;
        }
        putK(P, "ops-done", done);
        putK(P, "ops-total", (uint32_t)(sizeof kGolden / sizeof kGolden[0]));
    }
    if (!fail) {
        stage = "salvataggio (metodo 9)";
        mask32(0x409800, 0x3, 0);
        wr32(0x409500, 0x80000000u | (kGdInst >> 12));
        wr32(0x409504, 9);
        if (!fecsWait(0x1, 0x2, "409800-save")) fail = "FECS non salva il contesto (metodo 9)";
        else {
            putK(P, "409b00", rd32(0x409b00));
            mask32(0x409b00, 0x80000000, 0);
        }
    }
    {
        char d[160];
        snprintf(d, sizeof d, "400100 %08x 400108 %08x 409c18 %08x 400700 %08x 40060c %08x 002640 %08x 00259c %08x",
                 rd32(0x400100), rd32(0x400108), rd32(0x409c18), rd32(0x400700), rd32(0x40060c), rd32(0x002640), rd32(0x00259c));
        strK(P, "gr-state", d);
        snprintf(d, sizeof d, "2800 %08x %08x %08x %08x", rd32(0x2800), rd32(0x2804), rd32(0x2808), rd32(0x280c));
        strK(P, "mmu-gr", d);
    }
    if (!fail) {
        stage = "confronto";
        Sha256 sh; uint8_t h[32]; char hex[65], list[2][20 * 25 + 8]; uint32_t lp[2] = { 0, 0 }, k = 0, w0[14] = {};
        list[0][0] = list[1][0] = 0;
        sha256Init(&sh);
        for (uint32_t i = 0; i < kGoldenRefWords; i++) {
            uint32_t v = vR(kGdCtx + kGdReserved + i * 4);
            uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
            sha256Update(&sh, b, 4);
            if (i < 14) w0[i] = v;
            uint32_t ref = 0;
            if (k < sizeof kGoldenRef / sizeof kGoldenRef[0] && kGoldenRef[k][0] == i) ref = kGoldenRef[k++][1];
            if (v) nonZero++;
            if (v != ref) {
                if (diff < 40) {
                    uint32_t h2 = diff / 20;
                    lp[h2] += (uint32_t)snprintf(list[h2] + lp[h2], sizeof list[h2] - lp[h2], "%s%05x:%08x/%08x", lp[h2] ? " " : "", i * 4, v, ref);
                }
                diff++;
            }
        }
        sha256Final(&sh, h);
        for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
        strK(P, "sha256", hex); putK(P, "non-zero", nonZero); putK(P, "diff-words", diff);
        strK(P, "diff-list", list[0]); strK(P, "diff-list2", list[1]);
        head = w0[0] == 0 && w0[1] == 0x31d00 && w0[2] == 2 && w0[9] == 0x50400 && w0[12] == 0x1d00 && w0[13] == 2;
        strK(P, "header-ok", head ? "Yes" : "No");
        vW(kGdInst + 0x210, 0); vW(kGdInst + 0x214, 0);
        OSSynchronizeIO();
    }
    putK(P, "ms", (uint32_t)((nowNs() - t0) / 1000000));
    strK(P, "stage", stage);
    const char *r = fail ? fail : !head ? "immagine salvata, intestazione diversa" :
                    diff ? "golden salvato, parole diverse da nouveau" : "golden identico a nouveau";
    strK(P, "result", r);
    PSLOG("golden: %s (%s; diff %u, non zero %u)", r, stage, diff, nonZero);
    return !fail && head;
}

// ===== 0.21.0 (ANALISI_28): primo canale sul motore GR, runlist 0 =====
#include "gr_mmio_01.h"      // generato da acr/genera_mmio_01.py: kGrMmio
static constexpr uint32_t kGcRl = kGdBase + 0x8000, kGcUserd = kGdBase + 0x9000, kGcGpfifo = kGdBase + 0xa000;
static constexpr uint32_t kGcPb = kGdBase + 0xb000, kGcSem = kGdBase + 0xc000, kGcMmio = kGdBase + 0xd000;
static constexpr uint32_t kGcGpfifoVa = 0x500000, kGcPbVa = 0x501000, kGcSemVa = 0x502000, kGcMmioVa = 0x19000;
static constexpr uint32_t kGcChid = 0, kGcTsg = 0, kGcRunl = 0, kGcClass = 0xc1c0, kGcSubc = 1;
static constexpr uint32_t kGcPay0 = 0x47520000u, kGcPay1 = 0x47520001u, kGcPay2 = 0x47520002u, kGcPay3 = 0x47520003u;

// ===== 0.22.0 (ANALISI_29): primo programma compute =====
#include "gr_mt_01.h"        // generato da acr/genera_mt_01.py: kMtProg, kMtQmd, kMtA/B/R, kMtN
#include "gr_compute_01.h"   // generato da acr/genera_compute_01.py: kCpProg, kCpQmd, kCpResultVa, kCpValue
static constexpr uint32_t kCpRes = kGdBase + 0x260000, kCpCode = kGdBase + 0x261000, kCpQmdPa = kGdBase + 0x263000;
static constexpr uint32_t kCpSlm = kGdBase + 0x300000, kCpSlmSize = 0x100000;
static constexpr uint32_t kCpCodeVa = 0x504000, kCpQmdVa = 0x506000, kCpSlmVa = 0x100000, kCpFill = 0xDEADBEEFu;
static_assert(kCpResultVa == 0x503000, "VA del risultato");
static constexpr uint32_t kMtPa = kGdBase + 0x400000, kMtBytes = kMtN * 4;      // A, B, R + pagina di guardia
static constexpr uint32_t kMtPaA = kMtPa, kMtPaB = kMtPa + 0x10000, kMtPaR = kMtPa + 0x20000;
static_assert(kMtBytes == 0x10000 && kMtA == 0x520000 && kMtB == 0x530000 && kMtR == 0x540000, "buffer di ANALISI_30");

// bit IEEE 754 di un intero (esatto sotto 2^24), senza FPU
static uint32_t floatBits(uint32_t v) {
    if (!v) return 0;
    uint32_t e = 31 - (uint32_t)__builtin_clz(v);
    return ((127 + e) << 23) | ((v << (23 - e)) & 0x7fffff);
}
static uint32_t mtB(uint32_t i) { return i % 7 + 1; }

// --- 0.24.0: memoria dei lavori (ANALISI_31 §4). Solo VRAM: nessuna PTE di sistema in questa VMM
static constexpr uint32_t kJbBase = 0x04000000, kJbPt = kJbBase, kJbCode = kJbBase + 0x10000, kJbPar = kJbBase + 0x20000, kJbQmd = kJbBase + 0x21000;
static constexpr uint32_t kJbPt2 = kJbBase + 0x30000;             // 32 tabelle: VA 0x1000000-0x4FFFFFF
static constexpr uint32_t kJbData = 0x08000000, kJbEnd = kJbData + 0x4000000;
static constexpr uint32_t kJbCodeVa = 0x800000, kJbParVa = 0x810000, kJbQmdVa = 0x812000, kJbDataVa = 0xa00000, kJbDataVa2 = 0x1000000;
static_assert((kJbDataVa2 >> 21) == 8, "tabelle della versione 2");
static constexpr uint32_t kJbCodeMax = 0x10000, kJbDataMax = 0x4000000, kJbDataMax1 = 0x400000, kJbHdr = 128, kJbParMax = 0x1000;

void PascalPost::jobMem() {
    for (uint32_t o = 0; o < 0x3000; o += 4) vW(kJbPt + o, 0);                     // tre tabelle: VA 8-10, 10-12 e 12-14 MiB
    for (uint32_t o = 0; o < 0x1000; o += 4) vW(kJbQmd + o, 0);
    for (uint32_t i = 0; i < 3; i++) vW(kGdPd0 + (4 + i) * 16 + 8, gp100Pde(kJbPt + i * 0x1000));
    auto map = [&](uint32_t va, uint32_t pa, uint32_t size, uint32_t flags) {
        for (uint32_t o = 0; o < size; o += 0x1000)
            ptSet(kJbPt + ((((va + o) >> 21) - 4) << 12), ((va + o) >> 12) & 0x1ff, pa + o, flags);
    };
    map(kJbCodeVa, kJbCode, kJbCodeMax, 0x41);              // codice in sola lettura
    map(kJbParVa, kJbPar, kJbParMax, 0x41);                 // 0.25.0: parametri in sola lettura
    map(kJbQmdVa, kJbQmd, 0x1000, 0x1);                     // SKED può aggiornarlo; riscritto a ogni lavoro
    map(kJbDataVa, kJbData, kJbDataMax1, 0x1);              // lavori versione 1: primi 4 MiB
    for (uint32_t o = 0; o < 0x20000; o += 4) vW(kJbPt2 + o, 0);
    for (uint32_t i = 0; i < 32; i++) vW(kGdPd0 + (8 + i) * 16 + 8, gp100Pde(kJbPt2 + i * 0x1000));
    for (uint32_t o = 0; o < kJbDataMax; o += 0x1000) ptSet(kJbPt2, o >> 12, kJbData + o, 0x1);   // versione 2
    ptSet(kGdPt, kGcGpfifoVa >> 12, kGcGpfifo, 0x41);       // GPFIFO e pushbuffer in sola lettura per i programmi
    ptSet(kGdPt, kGcPbVa >> 12, kGcPb, 0x41);
    OSSynchronizeIO();
}

void PascalPost::cpMem() {
    for (uint32_t o = 0; o < 0x1000; o += 4) vW(kCpRes + o, kCpFill);
    for (uint32_t o = 0; o < 0x2000; o += 4) vW(kCpCode + o, 0);
    const uint64_t *prog = fMt ? kMtProg : kCpProg; const uint32_t *qmd = fMt ? kMtQmd : kCpQmd;
    for (uint32_t i = 0; i < (fMt ? kMtWords : 8); i++) { vW(kCpCode + i * 8, (uint32_t)prog[i]); vW(kCpCode + i * 8 + 4, (uint32_t)(prog[i] >> 32)); }
    for (uint32_t o = 0; o < 0x1000; o += 4) vW(kCpQmdPa + o, o < 256 ? qmd[o / 4] : 0);
    if (fMt) {
        for (uint32_t i = 0; i < kMtN; i++) { vW(kMtPaA + i * 4, floatBits(i)); vW(kMtPaB + i * 4, floatBits(mtB(i))); }
        for (uint32_t o = 0; o < 0x11000; o += 4) vW(kMtPaR + o, kCpFill);
        for (uint32_t o = 0; o < 0x10000; o += 0x1000) {
            ptSet(kGdPt, (kMtA + o) >> 12, kMtPaA + o, 1);
            ptSet(kGdPt, (kMtB + o) >> 12, kMtPaB + o, 1);
        }
        for (uint32_t o = 0; o < 0x11000; o += 0x1000) ptSet(kGdPt, (kMtR + o) >> 12, kMtPaR + o, 1);
    }
    for (uint32_t o = 0; o < kCpSlmSize; o += 4) vW(kCpSlm + o, 0);
    ptSet(kGdPt, kCpResultVa >> 12, kCpRes, 1);
    ptSet(kGdPt, kCpCodeVa >> 12, kCpCode, 1); ptSet(kGdPt, (kCpCodeVa >> 12) + 1, kCpCode + 0x1000, 1);
    ptSet(kGdPt, kCpQmdVa >> 12, kCpQmdPa, 1);
    for (uint32_t o = 0; o < kCpSlmSize; o += 0x1000) ptSet(kGdPt, (kCpSlmVa + o) >> 12, kCpSlm + o, 1);
    OSSynchronizeIO();
}
bool PascalPost::cpMemOk() {
    const uint64_t *prog = fMt ? kMtProg : kCpProg; const uint32_t *qmd = fMt ? kMtQmd : kCpQmd;
    for (uint32_t i = 0; i < (fMt ? kMtWords : 8); i++)
        if (vR(kCpCode + i * 8) != (uint32_t)prog[i] || vR(kCpCode + i * 8 + 4) != (uint32_t)(prog[i] >> 32)) return false;
    for (uint32_t i = 0; i < 64; i++) if (vR(kCpQmdPa + i * 4) != qmd[i]) return false;
    if (fMt) {
        for (uint32_t i = 0; i < kMtN; i++) if (vR(kMtPaA + i * 4) != floatBits(i) || vR(kMtPaB + i * 4) != floatBits(mtB(i))) return false;
        for (uint32_t o = 0; o < 0x11000; o += 4) if (vR(kMtPaR + o) != kCpFill) return false;
        if (vR(kGdPt + (kMtR >> 12) * 8) != ((kMtPaR >> 4) | 1) || vR(kGdPt + (kMtA >> 12) * 8) != ((kMtPaA >> 4) | 1)) return false;
    }
    for (uint32_t o = 0; o < 0x1000; o += 4) if (vR(kCpRes + o) != kCpFill) return false;
    return vR(kGdPt + (kCpQmdVa >> 12) * 8) == ((kCpQmdPa >> 4) | 1) && vR(kGdPt + (kCpResultVa >> 12) * 8) == ((kCpRes >> 4) | 1) &&
           vR(kGdPt + (kCpCodeVa >> 12) * 8) == ((kCpCode >> 4) | 1) && vR(kGdPt + (kCpSlmVa >> 12) * 8) == ((kCpSlm >> 4) | 1);
}
// errori di GPC, TPC e SM (2 GPC: 2 e 3 TPC), risultato del programma
void PascalPost::cpReport(const char *fail, const char *stage, bool launched) {
    const char *P = fMt ? "mt" : "cp";
    char t[220]; uint32_t p = 0;
    static const uint32_t tpcs[2] = { 2, 3 };
    t[0] = 0;
    for (uint32_t g = 0; g < 2; g++) {
        p += (uint32_t)snprintf(t + p, sizeof t - p, "%sG%u %08x", p ? " " : "", g, rd32(0x500000 + g * 0x8000 + 0x2c90));
        for (uint32_t k = 0; k < tpcs[g]; k++) {
            uint32_t u = 0x504000 + g * 0x8000 + k * 0x800;
            p += (uint32_t)snprintf(t + p, sizeof t - p, " T%u %x/%x/%x", k, rd32(u + 0x508), rd32(u + 0x648), rd32(u + 0x650));
        }
    }
    strK(P, "gpc-tpc-sm", t);
    snprintf(t, sizeof t, "400108 %08x 400118 %08x 400100 %08x 400700 %08x 407020 %08x 404000 %08x 404600 %08x",
             rd32(0x400108), rd32(0x400118), rd32(0x400100), rd32(0x400700), rd32(0x407020), rd32(0x404000), rd32(0x404600));
    strK(P, "gr-traps", t);
    if (fMt) { strK(P, "launched", launched ? "Yes" : "No"); strK(P, "stage", stage); mtReport(fail, launched); return; }
    uint32_t v = vR(kCpRes), other = 0;
    for (uint32_t o = 4; o < 0x1000; o += 4) if (vR(kCpRes + o) != kCpFill) other++;
    putK(P, "value", v); putK(P, "neighbours-changed", other);
    strK(P, "launched", launched ? "Yes" : "No"); strK(P, "stage", stage);
    bool good = launched && v == kCpValue && other == 0;
    strK(P, "result", fail ? fail : good ? "programma compute eseguito: valore scritto" :
              v == kCpFill ? "lancio finito ma valore non scritto" : "valore inatteso");
    PSLOG("cp: valore 0x%08x, vicini cambiati %u, %s", v, other, stage);
}

void PascalPost::mtReport(const char *fail, bool launched) {
    const char *P = "mt";
    uint32_t good = 0, bad = 0, unwritten = 0, guard = 0, inBad = 0, pos = 0;
    char l[200]; l[0] = 0;
    for (uint32_t i = 0; i < kMtN; i++) {
        uint32_t v = vR(kMtPaR + i * 4), want = floatBits(i * mtB(i) + 1);
        if (v == want) good++;
        else {
            if (v == kCpFill) unwritten++;
            if (bad < 4) pos += (uint32_t)snprintf(l + pos, sizeof l - pos, "%s%u:%08x/%08x", pos ? " " : "", i, v, want);
            bad++;
        }
        if (vR(kMtPaA + i * 4) != floatBits(i) || vR(kMtPaB + i * 4) != floatBits(mtB(i))) inBad++;
    }
    for (uint32_t o = 0x10000; o < 0x11000; o += 4) if (vR(kMtPaR + o) != kCpFill) guard++;
    putK(P, "threads", kMtN); putK(P, "good", good); putK(P, "bad", bad); putK(P, "unwritten", unwritten);
    putK(P, "guard-changed", guard); putK(P, "inputs-changed", inBad);
    strK(P, "first-bad", l);
    uint64_t ta = (uint64_t)vR(kGcSem + 0x38) | ((uint64_t)vR(kGcSem + 0x3c) << 32);
    uint64_t tb = (uint64_t)vR(kGcSem + 0x28) | ((uint64_t)vR(kGcSem + 0x2c) << 32);
    bool tok = launched && vR(kGcSem + 0x30) == kGcPay3 && tb > ta && tb - ta < 0xffffffffull;
    putK(P, "gpu-ns", tok ? (uint32_t)(tb - ta) : 0);
    bool ok = launched && good == kMtN && guard == 0 && inBad == 0;
    strK(P, "result", fail ? fail : ok ? "tutti i risultati giusti" :
              unwritten == kMtN ? "lancio finito ma nessun valore scritto" : "risultati sbagliati");
    PSLOG("mt: giusti %u, sbagliati %u, non scritti %u, guardia %u", good, bad, unwritten, guard);
}

// --- 0.26.0: canale di copia LCE2 (chid 1, runlist 5), VMM propria con il buffer di RAM
static constexpr uint32_t kCxBase = 0x05000000, kCxInst = kCxBase, kCxPd3 = kCxBase + 0x1000, kCxPd2 = kCxBase + 0x2000;
static constexpr uint32_t kCxPd1 = kCxBase + 0x3000, kCxPd0 = kCxBase + 0x4000, kCxRl = kCxBase + 0x5000;
static constexpr uint32_t kCxGpfifo = kCxBase + 0x6000, kCxPb = kCxBase + 0x7000, kCxSem = kCxBase + 0x8000;
static constexpr uint32_t kCxPt = kCxBase + 0x10000;        // 35 tabelle: 1 di controllo, 2 per la RAM, 32 per i dati
static constexpr uint32_t kCxCtlVa = 0x106000, kCxRamVa = 0x400000, kCxBytes = 0x400000, kCxChid = 1, kCxTsg = 1;
static constexpr uint32_t kCxUserd = kGcUserd + 0x200;      // passo 0x200 tra i canali (traccia: chid 0, 1, 2)

const char *PascalPost::cxOpen() {
    fCxOn = false;
    if (!(fPci->configRead16(kIOPCIConfigCommand) & 0x4)) return "bus master spento";
    if (!(rd32(NV_PMC_ENABLE) & kCmdEngnPmc)) return "LCE2 spento";
    if (!fCxBuf) {
        fCxBuf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task, kIODirectionInOut, kCxBytes, 0x00000000FFFFF000ULL);
        if (fCxBuf && fCxBuf->prepare() != kIOReturnSuccess) OSSafeReleaseNULL(fCxBuf);
        if (!fCxBuf) return "buffer RAM";
        fCxDma = IODMACommand::withSpecification(kIODMACommandOutputHost64, 32, 0, IODMACommand::kMapped, 0, 4096);
        if (!fCxDma || fCxDma->setMemoryDescriptor(fCxBuf) != kIOReturnSuccess) {
            OSSafeReleaseNULL(fCxDma); fCxBuf->complete(); OSSafeReleaseNULL(fCxBuf); return "IODMACommand";
        }
    }
    // strutture e tabelle
    for (uint32_t o = 0; o < 0x9000; o += 4) vW(kCxBase + o, 0);
    for (uint32_t o = 0; o < 35 * 0x1000; o += 4) vW(kCxPt + o, 0);
    vW(kCxPd3, gp100Pde(kCxPd2)); vW(kCxPd2, gp100Pde(kCxPd1)); vW(kCxPd1, gp100Pde(kCxPd0));
    vW(kCxPd0 + 0 * 16 + 8, gp100Pde(kCxPt));
    for (uint32_t i = 0; i < 2; i++) vW(kCxPd0 + (2 + i) * 16 + 8, gp100Pde(kCxPt + (1 + i) * 0x1000));
    for (uint32_t i = 0; i < 32; i++) vW(kCxPd0 + (64 + i) * 16 + 8, gp100Pde(kCxPt + (3 + i) * 0x1000));
    for (uint32_t i = 0; i < 3; i++) ptSet(kCxPt, (kCxCtlVa >> 12) + i, kCxGpfifo + i * 0x1000, 1);
    for (uint32_t o = 0; o < kJbDataMax; o += 0x1000) ptSet(kCxPt + 3 * 0x1000, o >> 12, kJbData + o, 1);   // VA = PA
    UInt64 off = 0; uint32_t page = 0;
    while (off < kCxBytes) {
        IODMACommand::Segment64 seg[16]; UInt32 n = 16;
        if (fCxDma->genIOVMSegments(&off, seg, &n) != kIOReturnSuccess || !n) return "segmenti del buffer RAM";
        for (UInt32 i = 0; i < n; i++) {
            if ((seg[i].fIOVMAddr & 0xfff) || (seg[i].fLength & 0xfff) || seg[i].fIOVMAddr + seg[i].fLength > (1ULL << 32)) return "segmento non valido";
            for (UInt64 o = 0; o < seg[i].fLength; o += 0x1000) {
                if (page >= kCxBytes / 0x1000) return "troppe pagine";
                ptSet(kCxPt + 0x1000, page++, seg[i].fIOVMAddr + o, kPteSys);
            }
        }
    }
    if (page != kCxBytes / 0x1000) return "pagine mancanti";
    vW(kCxInst + 0x200, kCxPd3 | (1u << 10) | (1u << 11)); vW(kCxInst + 0x208, 0xffffffffu); vW(kCxInst + 0x20c, 0x0001ffffu);
    static const struct { uint32_t off, val; } ramfc[] = {
        { 0x08, kCxUserd }, { 0x0c, 0 }, { 0x10, 0x0000face }, { 0x30, 0xfffff902 }, { 0x48, kCxCtlVa }, { 0x4c, 9u << 16 },
        { 0x84, 0x20400000 }, { 0x94, 0x30000fff }, { 0x9c, 0x00000100 }, { 0xac, 0x0000001f }, { 0xb8, 0xf8000000 }, { 0xe4, 0 },
        { 0xe8, kCxChid }, { 0xf8, 0x10003080 }, { 0xfc, 0x10000010 } };
    for (const auto &r : ramfc) vW(kCxInst + r.off, r.val);
    for (uint32_t o = 0; o < 0x200; o += 4) vW(kCxUserd + o, 0);
    vW(kCxRl + 0x0, (1u << 26) | (128u << 18) | (3u << 14) | 0x2000u | kCxTsg); vW(kCxRl + 0x4, 0);
    vW(kCxRl + 0x8, kCxChid); vW(kCxRl + 0xc, kCxInst >> 12);
    OSSynchronizeIO();
    if (vR(kCxInst + 0x200) != (kCxPd3 | (1u << 10) | (1u << 11)) || vR(kCxRl + 0xc) != kCxInst >> 12) return "strutture rilette diverse";
    waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
    wr32(NV_MMU_INV_PDB, (kCxPd3 >> 12) << 4); wr32(NV_MMU_INV_PDB_HI, 0); wr32(NV_MMU_INV_TRIGGER, 0x80000001);
    if (!waitReg(NV_MMU_CTRL, 0x00008000, true, 2000)) return "TLB della copia";
    // registri della FIFO: precheck, poi canale e runlist 5 (USERD comune già impostato dal canale GR)
    if (rd32(NV_PFIFO_RL_BLOCK) & (1u << kCmdRunl)) return "runlist 5 bloccata";
    if (rd32(NV_PFIFO_RL_INFO + kCmdRunl * 8) & 0x00100000) return "runlist 5 in aggiornamento";
    mask32(NV_PPBDMA_13C + kCmdPbdma * 0x2000, 0x10000100, 0);
    wr32(NV_PPBDMA_INTR + kCmdPbdma * 0x2000, 0xffffffff);
    mask32(NV_PCCSR_CTRL + kCxChid * 8, 0x000f0000, kCmdRunl << 16);
    wr32(NV_PCCSR_INST + kCxChid * 8, 0x80000000u | (kCxInst >> 12));
    mask32(NV_PCCSR_CTRL + kCxChid * 8, 0x400, 0x400);
    wr32(NV_PFIFO_RL_BASE, kCxRl >> 12);
    wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 2);
    fCxOn = true; fCxPut = 0; fCxSeq = 0;
    if (!waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000)) return "runlist 5 non accettata";
    // prova: RAM -> VRAM -> RAM di 64 KiB con un disegno noto
    uint32_t *h = (uint32_t *)fCxBuf->getBytesNoCopy();
    for (uint32_t i = 0; i < 0x4000; i++) { h[i] = i * 2654435761u ^ 0x5a5a1234u; h[0x4000 + i] = 0xdeadbeefu; }
    OSSynchronizeIO();
    if (!cxCopy(kCxRamVa, kJbData, 0x10000) || !cxCopy(kJbData, kCxRamVa + 0x10000, 0x10000)) return "copia di prova";
    for (uint32_t i = 0; i < 0x4000; i++) if (h[0x4000 + i] != h[i]) return "copia di prova diversa";
    bzero(h, kCxBytes);                                     // 0.28.0: zona dati a zero all'apertura (i lavori v4 la conservano)
    OSSynchronizeIO();
    for (uint32_t o = 0; o < kJbDataMax; o += kCxBytes) if (!cxCopy(kCxRamVa, kJbData + o, kCxBytes)) return "azzeramento della zona dati";
    return nullptr;
}

// una copia a righe da 4 KiB (bytes multiplo di 4096) con semaforo a quattro parole; max 5 s
bool PascalPost::cxCopy(uint32_t src, uint32_t dst, uint32_t bytes) {
    if (!fCxOn || !bytes || (bytes & 0xfff)) return false;
    uint32_t seq = ++fCxSeq, pay = 0x43500000u | (seq & 0xfffff), pbo = (seq & 15) * 0x100;
    const uint32_t semVa = kCxCtlVa + 0x2000;
    const uint32_t w[] = { pbHdr(kCeSubc, 0x000, 1), kCeClass, pbHdr(kCeSubc, 0x240, 3), 0, semVa, pay,
                           pbHdr(kCeSubc, 0x400, 8), 0, src, 0, dst, 0x1000, 0x1000, 0x1000, bytes >> 12,
                           pbHdr(kCeSubc, 0x300, 1), kChLaunch4 };
    const uint32_t n = (uint32_t)(sizeof w / sizeof w[0]);
    for (uint32_t i = 0; i < n; i++) vW(kCxPb + pbo + i * 4, w[i]);
    vW(kCxGpfifo + (fCxPut & 511) * 8, kCxCtlVa + 0x1000 + pbo);
    vW(kCxGpfifo + (fCxPut & 511) * 8 + 4, n << 10);
    fCxPut = (fCxPut + 1) & 511;
    OSSynchronizeIO();
    (void)vR(kCxGpfifo);
    vW(kCxUserd + 0x8c, fCxPut);
    OSSynchronizeIO();
    (void)vR(kCxUserd + 0x8c);
    uint64_t t0 = nowNs();
    for (uint32_t i = 0;; i++) {
        if (vR(kCxSem) == pay) break;
        if ((rd32(NV_CE_INTR + kCeRegBase) & 0x4) || rd32(NV_PFIFO_MMU_FAULT_ID) || nowNs() - t0 > 5000000000ull) return false;
        if (i < 5000) IODelay(2); else IOSleep(1);
    }
    OSSynchronizeIO();
    return true;
}

bool PascalPost::cxStop() {
    if (!fCxOn) return true;
    mask32(NV_PCCSR_CTRL + kCxChid * 8, 0x800, 0x800);
    wr32(NV_PFIFO_PREEMPT, 0x01000000u | kCxTsg);
    bool ok = waitReg(NV_PFIFO_PREEMPT, 0x00100000, false, 500000);
    wr32(NV_PFIFO_RL_SUBMIT, (kCmdRunl << 20) | 0);
    ok = waitReg(NV_PFIFO_RL_INFO + kCmdRunl * 8, 0x00100000, false, 100000) && ok;
    wr32(NV_PCCSR_INST + kCxChid * 8, 0);
    fCxOn = false;
    return ok && rd32(NV_PCCSR_INST + kCxChid * 8) == 0;
}

bool PascalPost::chanStop() {
    bool cxOk = cxStop();                                   // 0.26.0: prima il canale di copia
    mask32(NV_PCCSR_CTRL + kGcChid * 8, 0x800, 0x800);
    wr32(NV_PFIFO_PREEMPT, 0x01000000u | kGcTsg);
    bool ok = waitReg(NV_PFIFO_PREEMPT, 0x00100000, false, 500000);
    wr32(NV_PFIFO_RL_SUBMIT, (kGcRunl << 20) | 0);
    ok = waitReg(NV_PFIFO_RL_INFO + kGcRunl * 8, 0x00100000, false, 100000) && ok;
    wr32(NV_PCCSR_INST + kGcChid * 8, 0);
    wr32(NV_PFIFO_RL_BASE, 0);
    wr32(NV_PFIFO_USERD_BAR1, fSavedUserd);
    return cxOk && ok && rd32(NV_PCCSR_INST + kGcChid * 8) == 0;
}

// true se GPC/TPC/SM, GR, PFIFO o MMU segnalano un errore; il dettaglio va in t
bool PascalPost::jobErrors(char *t, uint32_t n) {
    uint32_t e108 = rd32(0x400108), e100 = rd32(0x400100), f = rd32(NV_PFIFO_MMU_FAULT_ID), c18 = rd32(0x409c18);
    uint32_t pf = rd32(NV_PFIFO_INTR), p = 0, any = e108 | e100 | f | c18 | pf;
    static const uint32_t tpcs[2] = { 2, 3 };
    p += (uint32_t)snprintf(t + p, n - p, "400108 %08x 400100 %08x 409c18 %08x 2100 %08x 259c %08x", e108, e100, c18, pf, f);
    if (f) {
        uint32_t u = (uint32_t)__builtin_ctz(f), fb = NV_PFIFO_FAULT_INFO + u * 0x10;
        p += (uint32_t)snprintf(t + p, n - p, " fault unita %u va %08x%08x tipo %08x", u, rd32(fb + 8), rd32(fb + 4), rd32(fb + 0xc));
    }
    for (uint32_t g = 0; g < 2; g++) {
        uint32_t gp = rd32(0x500000 + g * 0x8000 + 0x2c90); any |= gp;
        if (gp) p += (uint32_t)snprintf(t + p, n - p, " G%u %08x", g, gp);
        for (uint32_t k = 0; k < tpcs[g]; k++) {
            uint32_t u = 0x504000 + g * 0x8000 + k * 0x800, a = rd32(u + 0x508), b = rd32(u + 0x648), c = rd32(u + 0x650);
            any |= a | b | c;
            if ((a | b | c) && p + 40 < n) p += (uint32_t)snprintf(t + p, n - p, " G%uT%u %x/%x/%x", g, k, a, b, c);
        }
    }
    return any != 0;
}

// gp100_temp_get: bit 29 = valido, gradi = (valore & 0x1fff8) >> 8. Sola lettura
int PascalPost::gpuTemp() {
    if (fGone || !fMmio) return -1;
    uint32_t v = rd32(0x020460);
    return (v & 0x20000000) && v != 0xffffffffu ? (int)((v & 0x1fff8) >> 8) : -1;
}

IOReturn PascalPost::cpOpen(uint64_t out[2]) {
    if (fSession) { out[0] = fSession; return kIOReturnBusy; }
    uint64_t seq = 0;
    fJobSeq = 0;
    IOReturn r = runCommand(15, &seq);                      // ACR, FECS, golden, canale (grchTest con fOpening)
    out[0] = fSession; out[1] = seq;
    return r != kIOReturnSuccess ? r : fSession == 1 ? kIOReturnSuccess : kIOReturnNotReady;
}

void PascalPost::cpStatus(uint64_t out[4]) {
    out[0] = fSession; out[1] = fJobDone; out[2] = fJobSeq; out[3] = fResetCount;
    if (fCmdLock && IOLockTryLock(fCmdLock)) {              // non durante un reset o un lavoro
        int t = gpuTemp();
        if (t >= 0) { putK("job", "temp-now", (uint32_t)t); strK("job", "temp-valid", "Yes"); }
        else strK("job", "temp-valid", "No");
        IOLockUnlock(fCmdLock);
    }
}

IOReturn PascalPost::cpClose(uint64_t out[1]) {
    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;
    IOReturn r = kIOReturnSuccess;
    if (fSession != 1) r = kIOReturnNotOpen;
    else {
        bool ok = chanStop();
        OSSafeReleaseNULL(fJobMap);                         // 0.29.0
        strK("job", "closed", ok ? "Yes" : "No");
        fSession = ok ? 0 : 2;
        r = ok ? kIOReturnSuccess : kIOReturnError;
    }
    out[0] = fSession;
    IOLockUnlock(fCmdLock);
    return r;
}

// intestazione .pjob (ANALISI_31 §3), little endian, 128 byte
enum { JH_MAGIC = 0, JH_VER = 4, JH_TOTAL = 8, JH_SIZE = 12, JH_SHA = 16, JH_GX = 48, JH_GY = 52, JH_GZ = 56,
       JH_BX = 60, JH_BY = 64, JH_BZ = 68, JH_REGS = 72, JH_CODE = 76, JH_DATA = 80, JH_INIT = 84, JH_OOFF = 88,
       JH_OLEN = 92, JH_PARAM = 96, JH_TMO = 100, JH_IOFF = 104, JH_FLAGS = 108 };

// out: 0 ns della GPU, 1 esito (0 ok, 1 tempo scaduto, 2 errore GPU, 3 semaforo incoerente, 4 copia fallita), 2 sequenza, 3 ms
IOReturn PascalPost::cpRun(const uint8_t *inl, IOMemoryDescriptor *imd, uint64_t len, uint8_t *outInl, IOMemoryDescriptor *omd, uint64_t resLen, uint64_t out[4]) {
    const char *P = "job";
    const uint64_t t0 = nowNs();
    if ((!inl && !imd) || (!outInl && !omd && resLen) || len < kJbHdr + 32 || len > (uint64_t)kJbHdr + kJbCodeMax + kJbParMax + kJbDataMax) return kIOReturnBadArgument;
    // ogni byte del file si legge UNA volta sola: la verifica SHA-256 vale per i byte davvero usati
    auto rdIn = [&](uint64_t off, void *dst, uint32_t n) -> bool {
        if (imd) return imd->readBytes(off, dst, n) == n;
        memcpy(dst, inl + off, n); return true;
    };
    uint8_t f[kJbHdr];
    if (!rdIn(0, f, kJbHdr)) return kIOReturnVMError;
    const uint32_t ver = le32(f, JH_VER);
    if (le32(f, JH_MAGIC) != 0x424f4a50 || (ver < 1 || ver > 4) || le32(f, JH_TOTAL) != len || le32(f, JH_SIZE) != kJbHdr) return kIOReturnBadArgument;
    const uint32_t gx = le32(f, JH_GX), gy = le32(f, JH_GY), gz = le32(f, JH_GZ), bx = le32(f, JH_BX), by = le32(f, JH_BY), bz = le32(f, JH_BZ);
    const uint32_t regs = le32(f, JH_REGS), code = le32(f, JH_CODE), data = le32(f, JH_DATA), init = le32(f, JH_INIT);
    const uint32_t oOff = le32(f, JH_OOFF), oLen = le32(f, JH_OLEN), param = le32(f, JH_PARAM), tmo = le32(f, JH_TMO);
    const uint32_t dataMax = ver == 1 ? kJbDataMax1 : kJbDataMax;
    const uint32_t ioff = ver == 4 ? le32(f, JH_IOFF) : 0;
    for (uint32_t i = ver == 4 ? 112 : 104; i < kJbHdr; i += 4) if (le32(f, i)) return kIOReturnBadArgument;
    if (ver == 4 && (le32(f, JH_FLAGS) != 1 || (ioff & 0xfff) || (init & 0xfff) || (uint64_t)ioff + init > data)) return kIOReturnBadArgument;
    if (!gx || !gy || !gz || !bx || !by || !bz || gx > 65535 || gy > 65535 || gz > 65535 || bx > 1024 || by > 1024 || bz > 1024) return kIOReturnBadArgument;
    const uint64_t perGroup = (uint64_t)bx * by * bz, groups = (uint64_t)gx * gy * gz;
    if (perGroup > 1024 || groups > 16777216 || perGroup * groups > 16777216) return kIOReturnBadArgument;
    if (!regs || regs > 64 || !code || code > kJbCodeMax - 0x1000 || (code & 31) || !data || data > dataMax || (data & 3) || (init & 3) ||
        init > data || oOff > data || (!oLen && ver != 4) || oLen > data - oOff || (oOff & 3) || (oLen & 3) || oLen != resLen || param > kJbParMax ||
        (param & 15) || !tmo || tmo > 10000) return kIOReturnBadArgument;
    if ((uint64_t)kJbHdr + code + param + init != len) return kIOReturnBadArgument;

    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;
    if (fSession != 1 || fGone || !fMmio) { uint32_t st = fSession; IOLockUnlock(fCmdLock); return st == 2 ? kIOReturnNotReady : kIOReturnNotOpen; }
    int tc = gpuTemp();                                     // limite di temperatura con isteresi 85/80
    if (tc >= 0) { if (tc > 85) fHot = true; else if (tc < 80) fHot = false; }
    putK(P, "temp-before", tc >= 0 ? (uint32_t)tc : 0xffffffffu);
    if (fHot && tc >= 0) { strK(P, "result", "GPU troppo calda: lavoro rifiutato"); IOLockUnlock(fCmdLock); return kIOReturnNoResources; }
    const uint32_t cpLen = code + param;
    uint8_t *cb = (uint8_t *)IOMalloc(cpLen);
    if (!cb) { IOLockUnlock(fCmdLock); return kIOReturnNoMemory; }
    const uint64_t m0 = nowNs();
    const bool kept = fJobMap != nullptr;
    if (kept) fBar1 = fJobMap;                              // in prestito: non si rilascia qui
    else fBar1 = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress1, kIOMapInhibitCache);
    const uint64_t mapNs = nowNs() - m0;
    putK(P, "map-kept", kept ? 1 : 0);
    if (!fBar1 || fBar1->getLength() < kJbEnd) { if (kept) fBar1 = nullptr; else OSSafeReleaseNULL(fBar1); IOFree(cb, cpLen); IOLockUnlock(fCmdLock); return kIOReturnNoMemory; }
    fV = (volatile uint32_t *)fBar1->getVirtualAddress();
    uint8_t *h = (uint8_t *)fCxBuf->getBytesNoCopy();
    IOReturn ret = kIOReturnSuccess;
    uint32_t seq = ++fJobSeq, pay0 = 0x4a000000u | ((seq & 0x7fffff) << 1), pay1 = pay0 | 1, code_ = 0, ms = 0, ns = 0, inUs = 0, outUs = 0;
    uint64_t shaNs = 0, rdNs = 0, cxNs = 0, wrNs = 0, cxOutNs = 0;
    const char *why = nullptr;
    bool stop = false;
    char t[400]; t[0] = 0;
    putK(P, "seq", seq); strK(P, "errors", "");
    if (jobErrors(t, sizeof t)) { strK(P, "errors", t); why = "errori già presenti prima del lavoro"; ret = kIOReturnNotReady; stop = true; }

    // codice e parametri, poi i dati a blocchi: RAM -> VRAM con il motore di copia, il resto a zero
    Sha256 sh; uint8_t hh[32];
    sha256Init(&sh);
    if (!why) {
        if (!rdIn(kJbHdr, cb, cpLen)) { why = "lettura del file"; ret = kIOReturnVMError; }
        else if (ver >= 3) {                                // firma senza i dati, verificata subito
            uint8_t fz[kJbHdr];
            memcpy(fz, f, kJbHdr);
            bzero(fz + JH_SHA, 32);
            sha256Update(&sh, fz, kJbHdr);
            sha256Update(&sh, cb, cpLen);
            sha256Final(&sh, hh);
            if (memcmp(hh, f + JH_SHA, 32)) { why = "SHA-256 del lavoro diverso"; ret = kIOReturnNotPermitted; }
        } else sha256Update(&sh, cb, cpLen);
    }
    uint64_t c0 = nowNs();
    bool zeroed = false;
    const uint32_t lim = ver == 4 ? init : data;            // v4: solo i byte nuovi, a IOFF; il resto resta com'e'
    for (uint32_t o = 0; !why && o < lim; o += kCxBytes) {
        uint32_t chunk = lim - o < kCxBytes ? lim - o : kCxBytes, have = o < init ? (init - o < chunk ? init - o : chunk) : 0;
        uint32_t whole = (chunk + 0xfff) & ~0xfffu;
        if (have) {
            uint64_t n0 = nowNs();
            if (!rdIn((uint64_t)kJbHdr + cpLen + o, h, have)) { why = "lettura del file"; ret = kIOReturnVMError; break; }
            uint64_t n1 = nowNs();
            rdNs += n1 - n0;
            if (ver < 3) { sha256Update(&sh, h, have); shaNs += nowNs() - n1; }
            if (have < whole) bzero(h + have, whole - have);
            zeroed = false;
        } else if (!zeroed) { bzero(h, kCxBytes); zeroed = true; }
        OSSynchronizeIO();
        uint64_t n2 = nowNs();
        bool cxIn = cxCopy(kCxRamVa, kJbData + ioff + o, whole);
        cxNs += nowNs() - n2;
        if (!cxIn) { code_ = 4; why = "copia dei dati verso la VRAM fallita: sessione bloccata, serve reset"; stop = true; }
    }
    inUs = (uint32_t)((nowNs() - c0) / 1000);
    if (!why && ver < 3) {
        sha256Final(&sh, hh);
        if (memcmp(hh, f + JH_SHA, 32)) { why = "SHA-256 del file diverso"; ret = kIOReturnNotPermitted; }
    }
    uint64_t s0 = nowNs(), setupNs = 0, waitNs = 0;
    uint32_t q[64] = {};
    if (!why) {
        for (uint32_t o = 0; o < code + 0x1000; o += 4) vW(kJbCode + o, o < code ? le32(cb, o) : 0);
        for (uint32_t o = 0; o < kJbParMax; o += 4) vW(kJbPar + o, o < param ? le32(cb, code + o) : 0);
        q[4] = 0x40; q[11] = 0x04014000; q[12] = gx; q[13] = gy; q[14] = gz; q[18] = (bx << 16) | 0x21;
        q[19] = by | (bz << 16); q[30] = regs << 24; q[31] = 0x800;
        if (param) { q[20] = 1; q[32] = kJbParVa; q[33] = (1u << 18) | ((((param + 255) & ~255u) / 16) << 19); }
        for (uint32_t i = 0; i < 64; i++) vW(kJbQmd + i * 4, q[i]);
        OSSynchronizeIO();
        bool same = true;
        for (uint32_t o = 0; o < code && same; o += 4) same = vR(kJbCode + o) == le32(cb, o);
        for (uint32_t i = 0; i < 64 && same; i++) same = vR(kJbQmd + i * 4) == q[i];
        for (uint32_t o = 0; o < param && same; o += 4) same = vR(kJbPar + o) == le32(cb, code + o);
        if (!same) { why = "codice, parametri o QMD riletti diversi"; ret = kIOReturnError; }
    }
    if (!why) {
        const uint32_t pbo = 0x400 + (seq & 15) * 0x80;
        uint32_t w = 0;
        auto m = [&](uint32_t mthd, uint32_t n, uint32_t v0, uint32_t v1 = 0, uint32_t v2 = 0, uint32_t v3 = 0) {
            const uint32_t v[4] = { v0, v1, v2, v3 };
            vW(kGcPb + pbo + w++ * 4, pbHdr(kGcSubc, mthd, n));
            for (uint32_t i = 0; i < n; i++) vW(kGcPb + pbo + w++ * 4, v[i]);
        };
        m(0x21c, 1, 0x1011); m(0x298, 1, 0);                // INVALIDATE_SHADER_CACHES, INVALIDATE_SKED_CACHES
        m(0x1b00, 4, 0, kGcSemVa + 0x30, pay0, 0);
        m(0x2b4, 1, kJbQmdVa >> 8); m(0x2bc, 1, 3); m(0x110, 1, 0);
        m(0x1b00, 4, 0, kGcSemVa + 0x20, pay1, 0);
        vW(kGcGpfifo + (fJobPut & 511) * 8, kGcPbVa + pbo);
        vW(kGcGpfifo + (fJobPut & 511) * 8 + 4, w << 10);
        fJobPut = (fJobPut + 1) & 511;
        OSSynchronizeIO();
        (void)vR(kGcGpfifo);
        uint64_t k0 = nowNs();
        setupNs = k0 - s0;
        vW(kGcUserd + 0x8c, fJobPut);
        OSSynchronizeIO();
        (void)vR(kGcUserd + 0x8c);
        bool done = false, early = false;
        for (uint32_t i = 0; !done; i++) {                  // prima 2 ms a passi brevi, poi IOSleep; fault letti subito
            done = vR(kGcSem + 0x20) == pay1 && vR(kGcUserd + 0x88) == fJobPut;
            if (done) break;
            ms = (uint32_t)((nowNs() - k0) / 1000000);
            if (ms >= tmo) break;
            if (i >= 200 && (rd32(NV_PFIFO_MMU_FAULT_ID) || rd32(0x400100) || rd32(0x400108))) { early = true; break; }
            if (i < 200) IODelay(10); else IOSleep(1);
        }
        ms = (uint32_t)((nowNs() - k0) / 1000000);
        waitNs = nowNs() - k0;
        bool err = jobErrors(t, sizeof t);
        if (done) {
            uint64_t ta = (uint64_t)vR(kGcSem + 0x38) | ((uint64_t)vR(kGcSem + 0x3c) << 32);
            uint64_t tb = (uint64_t)vR(kGcSem + 0x28) | ((uint64_t)vR(kGcSem + 0x2c) << 32);
            if (vR(kGcSem + 0x30) == pay0 && tb > ta && tb - ta < 0xffffffffull) ns = (uint32_t)(tb - ta);
            else code_ = 3;
        }
        if (err || early) { code_ = 2; strK(P, "errors", t); }
        else if (!done) code_ = 1;
        if (code_ == 1 || code_ == 2) { stop = true; why = code_ == 1 ? "tempo scaduto: sessione bloccata, serve reset" : "errore GPU: sessione bloccata, serve reset"; }
        else if (code_ == 3) why = "tempi GPU incoerenti";
    }
    // uscita: VRAM -> RAM a blocchi (da pagina intera), solo se il lavoro è finito bene
    if (!why) {
        uint64_t u0 = nowNs();
        for (uint32_t o = 0; !why && o < oLen;) {
            uint32_t a = oOff + o, pg = a & ~0xfffu, skip = a - pg, room = kCxBytes - skip;
            uint32_t n = oLen - o < room ? oLen - o : room, whole = (skip + n + 0xfff) & ~0xfffu;
            uint64_t n3 = nowNs();
            bool cxOut = cxCopy(kJbData + pg, kCxRamVa, whole);
            uint64_t n4 = nowNs();
            cxOutNs += n4 - n3;
            if (!cxOut) { code_ = 4; why = "copia dell'uscita fallita: sessione bloccata, serve reset"; stop = true; break; }
            OSSynchronizeIO();
            if (omd) { if (omd->writeBytes(o, h + skip, n) != n) { why = "scrittura dell'uscita"; ret = kIOReturnVMError; } }
            else memcpy(outInl + o, h + skip, n);
            wrNs += nowNs() - n4;
            o += n;
        }
        outUs = (uint32_t)((nowNs() - u0) / 1000);
    }
    if (stop) { bool st = chanStop(); strK(P, "stopped", st ? "Yes" : "No"); fSession = 2; }
    if (!why && !code_) fJobDone++;
    strK(P, "result", why ? why : "ok");
    putK(P, "gpu-ns", ns); putK(P, "wait-ms", ms); putK(P, "done", fJobDone);
    putK(P, "in-us", inUs); putK(P, "out-us", outUs);
    putK(P, "in-read-us", (uint32_t)(rdNs / 1000)); putK(P, "in-sha-us", (uint32_t)(shaNs / 1000)); putK(P, "in-copy-us", (uint32_t)(cxNs / 1000));
    putK(P, "out-copy-us", (uint32_t)(cxOutNs / 1000)); putK(P, "out-write-us", (uint32_t)(wrNs / 1000));
    putK(P, "map-us", (uint32_t)(mapNs / 1000)); putK(P, "setup-us", (uint32_t)(setupNs / 1000)); putK(P, "wait-us", (uint32_t)(waitNs / 1000));
    putK(P, "version", ver);
    int ta2 = gpuTemp();
    putK(P, "temp-after", ta2 >= 0 ? (uint32_t)ta2 : 0xffffffffu);
    if (kept) fBar1 = nullptr; else OSSafeReleaseNULL(fBar1);
    fV = nullptr;
    IOFree(cb, cpLen);
    putK(P, "total-us", (uint32_t)((nowNs() - t0) / 1000));
    out[0] = ns; out[1] = code_; out[2] = seq; out[3] = ms;
    IOLockUnlock(fCmdLock);
    return ret;
}

void PascalPost::grchTest(bool cp) {
    const char *P = "grch", *fail = nullptr, *stage = "precheck";
    const uint32_t nMmio = (uint32_t)(sizeof kGrMmio / sizeof kGrMmio[0]);
    bool started = false, host = false, gr = false, rlOk = false;
    char t[200];
    strK(P, "result", "in corso");
    if (cp) strK(fMt ? "mt" : "cp", "result", "in corso");
    bool launched = false;
    uint32_t savedUserd = rd32(NV_PFIFO_USERD_BAR1);
    uint32_t eng = rd32(NV_PFIFO_ENGN_STAT), m0 = rd32(NV_PFIFO_RUNQ_MAP), m1 = rd32(NV_PFIFO_RUNQ_MAP + 4);
    uint32_t q0 = rd32(NV_PFIFO_RUNQ_STAT), q1 = rd32(NV_PFIFO_RUNQ_STAT + 4), info = rd32(NV_PFIFO_RL_INFO);
    uint32_t block = rd32(NV_PFIFO_RL_BLOCK), ctl = rd32(NV_PCCSR_CTRL + kGcChid * 8), flt = rd32(NV_PFIFO_MMU_FAULT_ID);
    uint32_t pmc = rd32(NV_PMC_ENABLE), pb = rd32(0x000204);
    snprintf(t, sizeof t, "pmc %08x 204 %08x 2640 %08x map %08x %08x stat %08x %08x info %08x block %08x ccsr %08x fault %08x",
             pmc, pb, eng, m0, m1, q0, q1, info, block, ctl, flt);
    strK(P, "precheck-regs", t);
    if (!(pmc & kGrPmc)) fail = "GR spento";
    else if ((pb & 3) != 3) fail = "PBDMA 0/1 spenti";
    else if (eng & 0xc0000000) fail = "GR occupato o in errore";
    else if (!(m0 & 1) || !(m1 & 1)) fail = "PBDMA 0/1 non servono la runlist 0";
    else if ((q0 | q1) & 0xe000) fail = "PBDMA 0/1 occupati";
    else if (info & 0x00100000) fail = "runlist in aggiornamento";
    else if (block & 1) fail = "runlist 0 bloccata";
    else if (ctl & 0x1) fail = "canale 0 già attivo";
    else if (flt) fail = "fault MMU già presente";

    if (!fail) {
        stage = "contesto";
        // gf100_gr_chan_bind: copia del golden (kGdCtx + 0x80000) nel contesto del canale (kGdCtx, VA 0x377000)
        for (uint32_t o = 0; o < 0x62400; o += 4) vW(kGdCtx + o, vR(kGdCtx + kGdReserved + o));
        bool same = true;
        OSSynchronizeIO();
        static const struct { uint32_t off, val; } cf[] = {
            { 0xf4, 0 }, { 0xf8, 0 }, { 0x14, kGcMmioVa }, { 0x18, 0 }, { 0x1c, 1 }, { 0x20, 0 }, { 0x28, 0 }, { 0x2c, 0 } };
        for (const auto &c : cf) vW(kGdCtx + c.off, c.val);
        vW(kGdCtx + 0x10, nMmio);
        for (uint32_t i = 0; i < nMmio; i++) { vW(kGcMmio + i * 8, kGrMmio[i][0]); vW(kGcMmio + i * 8 + 4, kGrMmio[i][1]); }
        // tabelle: contesto e lista MMIO privilegiati, strutture del canale normali
        for (uint32_t o = 0; o < 0x63000; o += 0x1000) ptSet(kGdPt, (kGdCtxVa + o) >> 12, kGdCtx + o, 0x21);
        for (uint32_t o = 0x63000; o < 0xe3000; o += 0x1000) ptSet(kGdPt, (kGdCtxVa + o) >> 12, 0, 0);
        ptSet(kGdPt, kGcMmioVa >> 12, kGcMmio, 0x21);
        ptSet(kGdPt, kGcGpfifoVa >> 12, kGcGpfifo, 1);
        ptSet(kGdPt, kGcPbVa >> 12, kGcPb, 1);
        ptSet(kGdPt, kGcSemVa >> 12, kGcSem, 1);
        if (cp) { if (fBar1->getLength() < kJbEnd) fail = "BAR1 troppo piccola"; else { cpMem(); if (fOpening) jobMem(); } }
        // istanza: RAMFC (gk104_chan_ramfc_write) e contesto
        static const struct { uint32_t off, val; } ramfc[] = {
            { 0x08, kGcUserd }, { 0x0c, 0 }, { 0x10, 0x0000face }, { 0x30, 0xfffff902 },
            { 0x48, kGcGpfifoVa }, { 0x4c, 9u << 16 }, { 0x84, 0x20400000 }, { 0x94, 0x30000fff },
            { 0x9c, 0x00000100 }, { 0xac, 0x0000001f }, { 0xb8, 0xf8000000 }, { 0xe4, 0 },
            { 0xe8, kGcChid }, { 0xf8, 0x10003080 }, { 0xfc, 0x10000010 } };
        for (const auto &r : ramfc) vW(kGdInst + r.off, r.val);
        vW(kGdInst + 0x210, kGdCtxVa | 4); vW(kGdInst + 0x214, 0);
        vW(kGcRl + 0x0, (1u << 26) | (128u << 18) | (3u << 14) | 0x2000u | kGcTsg);
        vW(kGcRl + 0x4, 0);
        vW(kGcRl + 0x8, kGcChid);
        vW(kGcRl + 0xc, kGdInst >> 12);
        // pushbuffer
        const uint32_t a[] = { pbHdr(0, 0x010, 4), 0, kGcSemVa, kGcPay0, 0x2u };        // semaforo dell'host, 16 byte
        for (uint32_t i = 0; i < 5; i++) vW(kGcPb + i * 4, a[i]);
        const uint32_t b[] = { pbHdr(kGcSubc, 0x000, 1), kGcClass, pbHdr(kGcSubc, 0x100, 1), 0, pbHdr(kGcSubc, 0x110, 1), 0,
                               pbHdr(kGcSubc, 0x1b00, 4), 0, kGcSemVa + 0x10, kGcPay1, 0 };
        uint32_t wb = 11;
        if (cp) {       // ANALISI_29 §5: configurazione della classe compute, poi semaforo GR
            wb = 0;
            auto m = [&](uint32_t mthd, uint32_t n, uint32_t v0, uint32_t v1 = 0, uint32_t v2 = 0, uint32_t v3 = 0) {
                const uint32_t v[4] = { v0, v1, v2, v3 };
                vW(kGcPb + 0x100 + wb++ * 4, pbHdr(kGcSubc, mthd, n));
                for (uint32_t i = 0; i < n; i++) vW(kGcPb + 0x100 + wb++ * 4, v[i]);
            };
            m(0x000, 1, kGcClass);
            m(0x790, 2, 0, kCpSlmVa);                       // SET_SHADER_LOCAL_MEMORY_A/B
            m(0x2e4, 3, 0, 0x20000, 0xff);                  // NON_THROTTLED_A/B/C
            m(0x2f0, 3, 0, 0x20000, 0xff);                  // THROTTLED_A/B/C
            m(0x77c, 1, 0xff000000);                        // LOCAL_MEMORY_WINDOW
            m(0x214, 1, 0xfe000000);                        // SHARED_MEMORY_WINDOW
            m(0x1608, 2, 0, fOpening ? kJbCodeVa : kCpCodeVa);                     // SET_PROGRAM_REGION_A/B
            m(0x310, 1, 0x400);                             // SET_SPA_VERSION
            m(0x21c, 1, 0x1011);                            // INVALIDATE_SHADER_CACHES
            m(0x298, 1, 0);                                 // INVALIDATE_SKED_CACHES
            m(0x110, 1, 0);                                 // WAIT_FOR_IDLE
            m(0x1b00, 4, 0, kGcSemVa + 0x10, kGcPay1, 0);
            uint32_t first = wb;
            wb = 0x40;                                      // terzo segmento a +0x100 + 0x100
            if (fMt) m(0x1b00, 4, 0, kGcSemVa + 0x30, kGcPay3, 0);      // istante subito prima del lancio
            m(0x2b4, 1, kCpQmdVa >> 8);                     // SEND_PCAS_A
            m(0x2bc, 1, 3);                                 // SEND_SIGNALING_PCAS_B: INVALIDATE | SCHEDULE
            m(0x110, 1, 0);
            m(0x1b00, 4, 0, kGcSemVa + 0x20, kGcPay2, 0);
            uint32_t third = wb - 0x40;
            if (first > 0x40) fail = "segmento troppo lungo";
            vW(kGcGpfifo + 16, kGcPbVa + 0x200); vW(kGcGpfifo + 20, third << 10);
            wb = first;
        } else for (uint32_t i = 0; i < 11; i++) vW(kGcPb + 0x100 + i * 4, b[i]);
        vW(kGcGpfifo + 0, kGcPbVa);         vW(kGcGpfifo + 4, 5u << 10);
        vW(kGcGpfifo + 8, kGcPbVa + 0x100); vW(kGcGpfifo + 12, wb << 10);
        OSSynchronizeIO();
        for (uint32_t i = 0; i < nMmio && same; i++) same = vR(kGcMmio + i * 8) == kGrMmio[i][0] && vR(kGcMmio + i * 8 + 4) == kGrMmio[i][1];
        same = same && vR(kGdCtx + 0x10) == nMmio && vR(kGdCtx + 0x14) == kGcMmioVa && vR(kGdInst + 0x210) == 0x377004 &&
               vR(kGdInst + 0x200) == (kGdPd3 | (1u << 10) | (1u << 11)) && vR(kGcPb + 0x100 + 4) == kGcClass &&
               vR(kGdPt + (kGdCtxVa >> 12) * 8) == ((kGdCtx >> 4) | 0x21);
        for (uint32_t o = 0x40; o < 0x62400 && same; o += 4)                          // oltre i campi riscritti
            if (o != 0xf4 && o != 0xf8 && vR(kGdCtx + o) != vR(kGdCtx + kGdReserved + o)) same = false;
        if (cp && !fail) same = same && cpMemOk();
        strK(P, "memory-verify", same ? "Yes" : "No");
        if (!same && !fail) fail = "strutture rilette diverse";
        waitReg(NV_MMU_CTRL, 0x00ff0000, true, 2000);
        wr32(NV_MMU_INV_PDB, (kGdPd3 >> 12) << 4);
        wr32(NV_MMU_INV_PDB_HI, 0);
        wr32(NV_MMU_INV_TRIGGER, 0x80000001);
        if (!fail && !waitReg(NV_MMU_CTRL, 0x00008000, true, 2000)) fail = "invalidazione TLB non finita";
    }
    if (!fail) {
        stage = "runlist";
        wr32(NV_PFIFO_USERD_BAR1, 0x10000000u | (kGcUserd >> 12));
        for (uint32_t q = 0; q < 2; q++) {
            mask32(NV_PPBDMA_13C + q * 0x2000, 0x10000100, 0);
            wr32(NV_PPBDMA_INTR + q * 0x2000, 0xffffffff);
        }
        started = true;
        mask32(NV_PCCSR_CTRL + kGcChid * 8, 0x000f0000, kGcRunl << 16);
        wr32(NV_PCCSR_INST + kGcChid * 8, 0x80000000u | (kGdInst >> 12));
        mask32(NV_PCCSR_CTRL + kGcChid * 8, 0x400, 0x400);
        wr32(NV_PFIFO_RL_BASE, kGcRl >> 12);
        wr32(NV_PFIFO_RL_SUBMIT, (kGcRunl << 20) | 2);
        rlOk = waitReg(NV_PFIFO_RL_INFO + kGcRunl * 8, 0x00100000, false, 100000);
        putK(P, "runlist-info", rd32(NV_PFIFO_RL_INFO));
        if (!rlOk) fail = "runlist non accettata";
    }
    auto kick = [&](uint32_t put, uint32_t sem, uint32_t pay, const char *name) -> bool {
        uint64_t k0 = nowNs(); bool ok = false;
        vW(kGcUserd + 0x8c, put);
        OSSynchronizeIO();
        (void)vR(kGcUserd + 0x8c);
        for (uint32_t i = 0; i < 200000 && !ok; i++) {
            ok = vR(kGcUserd + 0x88) == put && vR(sem) == pay;
            if (!ok) IODelay(10);
        }
        putK(P, name, (uint32_t)((nowNs() - k0) / 1000));
        return ok;
    };
    if (!fail) {
        stage = "kick host";
        host = kick(1, kGcSem, kGcPay0, "host-us");
        if (!host) fail = "canale fermo (nessun semaforo dell'host)";
    }
    if (!fail) {
        stage = "kick GR";
        gr = kick(2, kGcSem + 0x10, kGcPay1, "gr-us");
        if (!gr) fail = "il motore GR non ha scritto il semaforo";
    }
    if (!fail && cp && !fOpening) {
        stage = "kick lancio";
        launched = kick(3, kGcSem + 0x20, kGcPay2, "launch-us");
        if (!launched) fail = "nessun semaforo dopo il lancio";
    }
    if (cp && !fOpening) cpReport(fail, stage, launched);
    // diagnosi prima di smontare
    snprintf(t, sizeof t, "gp-get %u sem0 %08x sem1 %08x sem2 %08x ts0 %08x%08x ts1 %08x%08x", vR(kGcUserd + 0x88), vR(kGcSem), vR(kGcSem + 0x10), vR(kGcSem + 0x20),
             vR(kGcSem + 0xc), vR(kGcSem + 0x8), vR(kGcSem + 0x1c), vR(kGcSem + 0x18));
    strK(P, "semaphores", t);
    snprintf(t, sizeof t, "2100 %08x 2640 %08x 259c %08x ccsr %08x %08x stat %08x %08x 108 %08x %08x info %08x",
             rd32(NV_PFIFO_INTR), rd32(NV_PFIFO_ENGN_STAT), rd32(NV_PFIFO_MMU_FAULT_ID), rd32(NV_PCCSR_INST), rd32(NV_PCCSR_CTRL),
             rd32(NV_PFIFO_RUNQ_STAT), rd32(NV_PFIFO_RUNQ_STAT + 4), rd32(NV_PPBDMA_INTR), rd32(NV_PPBDMA_INTR + 0x2000), rd32(NV_PFIFO_RL_INFO));
    strK(P, "fifo-state", t);
    snprintf(t, sizeof t, "400100 %08x 400108 %08x 400700 %08x 409c18 %08x 409800 %08x 409804 %08x 409b00 %08x 409b04 %08x 407020 %08x",
             rd32(0x400100), rd32(0x400108), rd32(0x400700), rd32(0x409c18), rd32(0x409800), rd32(0x409804), rd32(0x409b00), rd32(0x409b04), rd32(0x407020));
    strK(P, "gr-state", t);
    snprintf(t, sizeof t, "c0 %08x c4 %08x 120 %08x | c0 %08x c4 %08x 120 %08x | 400704 %08x 400708 %08x 400110 %08x",
             rd32(0x0400c0), rd32(0x0400c4), rd32(0x040120), rd32(0x0420c0), rd32(0x0420c4), rd32(0x042120),
             rd32(0x400704), rd32(0x400708), rd32(0x400110));
    strK(P, "pbdma-state", t);
    uint32_t f2 = rd32(NV_PFIFO_MMU_FAULT_ID);
    if (f2) {
        uint32_t u = (uint32_t)__builtin_ctz(f2), fb = NV_PFIFO_FAULT_INFO + u * 0x10;
        snprintf(t, sizeof t, "unita %u inst %08x va %08x%08x tipo %08x", u, rd32(fb), rd32(fb + 8), rd32(fb + 4), rd32(fb + 0xc));
        strK(P, "fault-info", t);
    } else strK(P, "fault-info", "nessuno");
    fSavedUserd = savedUserd;
    const char *cx = (started && fOpening && !fail) ? cxOpen() : nullptr;       // 0.26.0: canale di copia
    if (fOpening && started && !fail) strK(P, "copy-channel", cx ? cx : "ok");
    if (started && fOpening && !fail && !cx) {              // 0.24.0: il canale resta attivo per i lavori
        fSession = 1; fJobPut = 2; fJobDone = 0;
        OSSafeReleaseNULL(fJobMap);
        fJobMap = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress1, kIOMapInhibitCache);
        if (fJobMap && fJobMap->getLength() < kJbEnd) OSSafeReleaseNULL(fJobMap);
        strK(P, "job-map", fJobMap ? "una volta per la sessione" : "per lavoro (mappa non riuscita)");
        strK(P, "stopped", "No (sessione aperta)");
    } else if (started) {
        strK(P, "stopped", chanStop() ? "Yes" : "No");
        putK(P, "engn-after", rd32(NV_PFIFO_ENGN_STAT));
    }
    strK(P, "stage", stage);
    strK(P, "host-ok", host ? "Yes" : "No"); strK(P, "gr-ok", gr ? "Yes" : "No");
    const char *r = fail ? fail : cp ? "canale e lancio riusciti (vedi PS-cp-result)" : "il motore GR ha eseguito un comando compute";
    strK(P, "result", r);
    PSLOG("grch: %s (%s)", r, stage);
}

// ===== 0.13.0 (ANALISI_14, fase 1): comandi da pascalctl attraverso un user client =====
// Le prove sono le stesse dell'avvio: runCommand imposta fCmdFlag e le richiama. Solo root, un client, una
// prova per volta. Selettori: 0 status, 1 test <id>.
static const struct { uint32_t id; const char *flag; bool bar1; } kCmds[] = {
    { 1, "-ppostwr", true }, { 2, "-ppostcmd", true }, { 3, "-ppostce", true }, { 4, "-ppostq", true },
    { 5, "-ppostsys", true }, { 6, "-ppostgr", false }, { 7, "-ppostscrub", false }, { 8, "-ppostacr", true },
    { 9, "-ppostacrpio", true }, { 10, "-ppostfecs", true }, { 11, "-ppostgolden", true }, { 12, "-ppostgrch", true }, { 13, "-ppostcp", true }, { 14, "-ppostmt", true }, { 15, "-ppostcpopen", true },
    { 16, "-ppostpmudry", true },   // 0.31.0 (ANALISI_43): prova a vuoto del bootstrap del PMU (falcon id 0) via ACR
    { 17, "-ppostacrrm", true },    // 0.35.0: ACR di RM e2056 (proprio bootloader, caricamento PIO, bootvec 0)
};

bool PascalPost::testEnabled(const char *flag) const {
    return bootFlag(flag) || (fCmdFlag && strcmp(fCmdFlag, flag) == 0);
}

IOReturn PascalPost::runCommand(uint32_t id, uint64_t *seqOut) {
    const char *flag = nullptr; bool bar1 = false;
    for (const auto &c : kCmds) if (c.id == id) { flag = c.flag; bar1 = c.bar1; }
    if (!flag) return kIOReturnBadArgument;
    if (fSession) return kIOReturnBusy;                     // 0.24.0: prima cp-chiudi (o reset se bloccata)
    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;
    IOReturn ret = kIOReturnSuccess;
    if (fGone || !fMmio || ((rd32(NV_PMC_BOOT_0) >> 20) & 0x1FF) != 0x137) ret = kIOReturnNotReady;   // GPU sparita o non GP107
    else if (!(rd32(NV_DEVINIT_STATUS) & 0x2)) ret = kIOReturnNotReady;                       // POST non fatto
    else {
        fCmdFlag = flag;
        fCmdSeq++;
        put32("PS-ctl-seq", fCmdSeq);
        setProperty("PS-ctl-last", flag);
        PSLOG("pascalctl: comando %u (%s), sequenza %u", id, flag, fCmdSeq);
        if (bar1) probeBar1();          // rimappa BAR1, confronto 6 campioni, poi la prova richiesta
        else if (id == 6) grRecon();
        else scrubTest();
        fCmdFlag = nullptr;
    }
    if (seqOut) *seqOut = fCmdSeq;
    IOLockUnlock(fCmdLock);
    return ret;
}

void PascalPost::status(uint64_t out[5]) {
    out[0] = 0x001d00;                                       // versione 0.29.0
    out[1] = fMmio ? ((rd32(NV_DEVINIT_STATUS) >> 1) & 1) : 0;
    out[2] = fMmio ? rd32(NV_PMC_ENABLE) : 0xFFFFFFFFu;
    out[3] = fCmdSeq;
    out[4] = fCmdFlag ? 1 : 0;
}

void PascalPost::status7(uint64_t out[7]) {
    status(out);
    out[5] = fwMask();
    out[6] = fResetCount | (fGone ? 0x80000000ull : 0);
}

bool PascalPost::claimClient() { return OSCompareAndSwap(0, 1, &fClientOpen); }
void PascalPost::releaseClient() { OSCompareAndSwap(1, 0, &fClientOpen); }

// 0.30.0 (ANALISI_36 D): sola lettura dei registri, solo in queste zone [lo, hi). Le porte IMEM/DMEM del PMU (0x10a180-0x10a1ff)
// sono escluse perché la lettura sposta il loro puntatore interno.
struct RegZone { uint32_t lo, hi; };
static const RegZone kRegZones[] = {
    { 0x000000, 0x001000 },     // PMC: identità e abilitazioni
    { 0x009000, 0x00a000 },     // PTIMER
    { 0x00d000, 0x00f000 },     // GPIO / PMGR (PWM)
    { 0x020000, 0x021000 },     // PTHERM: temperatura, PWM della tensione
    { 0x10a000, 0x10a180 },     // PMU: stato, mailbox
    { 0x10a200, 0x10b000 },     // PMU: sicurezza (SCTL), reset
    { 0x120000, 0x121000 },     // anello PRIV: stato degli errori
    { 0x122000, 0x122200 },     // 0.39.0: anello PRIV SYS: stato errore (0x122120 ADR, 0x122124 WRDAT, 0x122128 INFO, 0x12212c CODE) per classificare i fault 0xbadf____ (Linux sera-40). SOLA LETTURA, stato del ring, non il target protetto.
    { 0x132000, 0x138000 },     // PTRIM: PLL, divisori, contatori delle frequenze
};

IOReturn PascalPost::regRead(uint32_t off, uint32_t n, uint32_t *out) {
    if (!out || (off & 3) || n == 0 || n > 1024) return kIOReturnBadArgument;
    uint64_t end = (uint64_t)off + 4ull * n;
    bool ok = false;
    for (const RegZone &z : kRegZones) if (off >= z.lo && end <= z.hi) { ok = true; break; }
    if (!ok) return kIOReturnNotPermitted;
    if (!fMmio || fGone) return kIOReturnNotAttached;
    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;   // non durante un reset o un lavoro
    for (uint32_t i = 0; i < n; i++) out[i] = rd32(off + 4 * i);
    IOLockUnlock(fCmdLock);
    return kIOReturnSuccess;
}

// 0.41.0 (TEST_79, write cieca al divisore GPC2CLK_OUT autorizzata dall'utente in chat sera-56): scrittura MIRATA
// di UN registro, con allow-list RIGIDA. Consentiti SOLO:
//   0x137044 = COEFF del PLL a 0x137040 (SPENTO, IDDQ=1) -> Stadio 1 (TEST_74), prova di scrivibilità a rischio ~zero.
//   0x137024 = COEFF del GPCPLL (0x137020) shadow         -> TEST_74/75/77 (risultati NULL: è una shadow inerte).
//   0x137250 = GPC2CLK_OUT, divisore lineare a valle (NUOVO 0.41.0, Linux sera-53/56) -> TEST_79, down-clock ÷2
//              via VCODIV. NB: 0x137250 è GATED in lettura (TEST_78: 0xbadf5040) -> il readback restituirà badf;
//              l'effetto si legge SOLO dal throughput, non dal readback. Solo DOWN-clock.
// Nessun CFG/SEL_VCO scrivibile. Restituisce sempre il valore RILETTO dopo la scrittura (readback) = verdetto.
IOReturn PascalPost::regWrite(uint32_t off, uint32_t val, uint32_t *rb) {
    static const uint32_t kWriteAllow[] = { 0x137044, 0x137024, 0x137250 };
    if (!rb || (off & 3)) return kIOReturnBadArgument;
    bool ok = false;
    for (uint32_t w : kWriteAllow) if (off == w) { ok = true; break; }
    if (!ok) return kIOReturnNotPermitted;
    if (!fMmio || fGone) return kIOReturnNotAttached;
    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;   // non durante un reset o un lavoro
    wr32(off, val);
    (void)rd32(off);           // forza il completamento della scrittura prima della rilettura
    *rb = rd32(off);
    IOLockUnlock(fCmdLock);
    return kIOReturnSuccess;
}

// ============================================================================================================
// 0.42.0 (TEST_81, Linux sera-63): I2C bit-bang in-kernel sul registro-bus PMGR (gf119), per sondare l'INA3221.
// Traduzione FEDELE di nouveau nvkm/subdev/i2c/{busgf119.c,bit.c} (AMBIENTE_LINUX/.../i2c_rd16_gf119_PER_KEXT.c).
// Un solo registro-bus: REG_BUS(drive) = 0x00d014 + drive*0x20.  bit0=SCL out  bit1=SDA out  bit4=SCL in  bit5=SDA in.
// i2cRd16 e' gated RIGIDAMENTE: solo 0x00d014..0x00d0f4 (drive 0..7), solo a sessione compute CHIUSA (GPU idle),
// sotto fCmdLock come gli altri comandi. Nessun altro registro toccabile; nessuna write al clock-tree.
// ============================================================================================================
#define I2C_T_RISEFALL_US   1u      // T_RISEFALL = 1000 ns
#define I2C_T_HOLD_US       5u      // T_HOLD     = 5000 ns
#define I2C_T_TIMEOUT_US    2200u   // T_TIMEOUT  = 2.2 ms (iterazioni clock-stretch = TIMEOUT/RISEFALL = 2200)

void PascalPost::i2cMask(uint32_t off, uint32_t mask, uint32_t val) {
    uint32_t v = rd32(off);
    wr32(off, (v & ~mask) | (val & mask));
}
void PascalPost::i2cDriveScl(uint32_t bus, int state) { i2cMask(bus, 0x00000001u, state ? 0x00000001u : 0u); }
void PascalPost::i2cDriveSda(uint32_t bus, int state) { i2cMask(bus, 0x00000002u, state ? 0x00000002u : 0u); }
int  PascalPost::i2cSenseScl(uint32_t bus) { return (rd32(bus) & 0x00000010u) ? 1 : 0; }
int  PascalPost::i2cSenseSda(uint32_t bus) { return (rd32(bus) & 0x00000020u) ? 1 : 0; }
void PascalPost::i2cInit(uint32_t bus)     { wr32(bus, 0x00000007u); }

// raise_scl: alza SCL e attende che il sense lo veda alto (clock-stretch); false = timeout
bool PascalPost::i2cRaiseScl(uint32_t bus) {
    uint32_t timeout = I2C_T_TIMEOUT_US / I2C_T_RISEFALL_US;   // 2200
    i2cDriveScl(bus, 1);
    do { IODelay(I2C_T_RISEFALL_US); } while (!i2cSenseScl(bus) && --timeout);
    return timeout != 0;
}
// START: porta il bus a riposo se serve, poi SDA 1->0 con SCL alto, infine SCL basso. <0 = bus bloccato
int PascalPost::i2cStart(uint32_t bus) {
    int ret = 0;
    if (!i2cSenseScl(bus) || !i2cSenseSda(bus)) {
        i2cDriveScl(bus, 0);
        i2cDriveSda(bus, 1);
        if (!i2cRaiseScl(bus)) ret = -1;   // EBUSY
    }
    i2cDriveSda(bus, 0);
    IODelay(I2C_T_HOLD_US);
    i2cDriveScl(bus, 0);
    IODelay(I2C_T_HOLD_US);
    return ret;
}
void PascalPost::i2cStop(uint32_t bus) {
    i2cDriveScl(bus, 0);
    i2cDriveSda(bus, 0);
    IODelay(I2C_T_RISEFALL_US);
    i2cDriveScl(bus, 1);
    IODelay(I2C_T_HOLD_US);
    i2cDriveSda(bus, 1);
    IODelay(I2C_T_HOLD_US);
}
int PascalPost::i2cOutBit(uint32_t bus, int sda) {
    i2cDriveSda(bus, sda);
    IODelay(I2C_T_RISEFALL_US);
    if (!i2cRaiseScl(bus)) return -1;
    IODelay(I2C_T_HOLD_US);
    i2cDriveScl(bus, 0);
    IODelay(I2C_T_HOLD_US);
    return 0;
}
int PascalPost::i2cInBit(uint32_t bus) {
    int sda;
    i2cDriveSda(bus, 1);              // rilascia SDA
    IODelay(I2C_T_RISEFALL_US);
    if (!i2cRaiseScl(bus)) return -1;
    IODelay(I2C_T_HOLD_US);
    sda = i2cSenseSda(bus);
    i2cDriveScl(bus, 0);
    IODelay(I2C_T_HOLD_US);
    return sda;
}
int PascalPost::i2cPutByte(uint32_t bus, uint8_t byte) {
    for (int i = 7; i >= 0; i--)
        if (i2cOutBit(bus, (byte >> i) & 1) < 0) return -1;
    int ack = i2cInBit(bus);         // 0 = ACK, 1 = NACK
    if (ack < 0) return -1;
    if (ack == 1) return -1;         // NACK = EIO
    return 0;
}
int PascalPost::i2cGetByte(uint32_t bus, uint8_t *out, bool last) {
    uint8_t b = 0;
    for (int i = 7; i >= 0; i--) {
        int bit = i2cInBit(bus);
        if (bit < 0) return -1;
        b |= (uint8_t)(bit << i);
    }
    if (i2cOutBit(bus, last ? 1 : 0) < 0) return -1;   // ack=0, nack=1
    *out = b;
    return 0;
}
// i2cRd16 = nv_rd16i2cr(addr7,reg): [START, W addr, reg, (rep)START, R addr, hi, lo, STOP]. Ritorna 16 bit BIG-ENDIAN
// in *out; NACK/timeout -> *out = 0xffffffff (sentinella). IOReturn: Success = chiamata valida (esito nella sentinella).
IOReturn PascalPost::i2cRd16(uint32_t busreg_off, uint32_t addr7, uint32_t reg, uint32_t *out) {
    if (!out) return kIOReturnBadArgument;
    // gate RIGIDO: solo i registri-bus I2C PMGR, drive 0..7 (0x00d014 + drive*0x20)
    if (busreg_off < 0x00d014u || busreg_off > 0x00d0f4u || ((busreg_off - 0x00d014u) % 0x20u) != 0u)
        return kIOReturnNotPermitted;
    if (addr7 > 0x7fu || reg > 0xffu) return kIOReturnBadArgument;
    if (!fMmio || fGone) return kIOReturnNotAttached;
    if (fSession != 0) return kIOReturnBusy;   // scan solo a GPU idle (nessuna sessione compute aperta)
    if (!fCmdLock || !IOLockTryLock(fCmdLock)) return kIOReturnBusy;

    uint8_t hi = 0, lo = 0;
    uint8_t sla = (uint8_t)((addr7 & 0x7f) << 1);   // indirizzo 8-bit, bit0 = R/W
    i2cInit(busreg_off);                            // 0x07, una volta per transazione
    bool okb = (i2cStart(busreg_off)            >= 0 &&
                i2cPutByte(busreg_off, sla | 0)  == 0 &&   // addr + WRITE
                i2cPutByte(busreg_off, (uint8_t)reg) == 0 &&   // puntatore registro
                i2cStart(busreg_off)            >= 0 &&   // REPEATED START (nessuno STOP prima)
                i2cPutByte(busreg_off, sla | 1)  == 0 &&   // addr + READ
                i2cGetByte(busreg_off, &hi, false) == 0 &&   // MSB, ACK
                i2cGetByte(busreg_off, &lo, true)  == 0);    // LSB, NACK (ultimo)
    i2cStop(busreg_off);                            // rilascia sempre il bus
    *out = okb ? (((uint32_t)hi << 8) | (uint32_t)lo) : 0xffffffffu;
    IOLockUnlock(fCmdLock);
    return kIOReturnSuccess;
}

class PascalPostUserClient : public IOUserClient {
    OSDeclareDefaultStructors(PascalPostUserClient)
    PascalPost *fOwner = nullptr;
    bool fClaimed = false;
public:
    bool initWithTask(task_t owningTask, void *securityID, UInt32 type, OSDictionary *properties) override;
    bool start(IOService *provider) override;
    IOReturn clientClose() override;
    void stop(IOService *provider) override;
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                            IOExternalMethodDispatch *dispatch, OSObject *target, void *reference) override;
};

OSDefineMetaClassAndStructors(PascalPostUserClient, IOUserClient)

bool PascalPostUserClient::initWithTask(task_t owningTask, void *securityID, UInt32 type, OSDictionary *properties) {
    // solo amministratori (sudo)
    if (clientHasPrivilege(securityID, kIOClientPrivilegeAdministrator) != kIOReturnSuccess) return false;
    return IOUserClient::initWithTask(owningTask, securityID, type, properties);
}

bool PascalPostUserClient::start(IOService *provider) {
    fOwner = OSDynamicCast(PascalPost, provider);
    if (!fOwner || !fOwner->claimClient()) return false;   // un solo client per volta
    fClaimed = true;
    if (!IOUserClient::start(provider)) { fOwner->releaseClient(); fClaimed = false; return false; }
    return true;
}

IOReturn PascalPostUserClient::clientClose() {
    if (fClaimed && fOwner) { fOwner->releaseClient(); fClaimed = false; }
    terminate();
    return kIOReturnSuccess;
}

void PascalPostUserClient::stop(IOService *provider) {
    if (fClaimed && fOwner) { fOwner->releaseClient(); fClaimed = false; }
    IOUserClient::stop(provider);
}

IOReturn PascalPostUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *a,
                                              IOExternalMethodDispatch *, OSObject *, void *) {
    if (!fOwner || !a) return kIOReturnNotAttached;
    switch (selector) {
    case 0: {   // status: 5 valori (pascalctl 0.1) o 7 (0.2: firmware caricati, reset), nessun ingresso
        if (a->scalarInputCount != 0 || (a->scalarOutputCount != 5 && a->scalarOutputCount != 7) ||
            a->structureInputSize || a->structureOutputSize) return kIOReturnBadArgument;
        uint64_t out[7];
        fOwner->status7(out);
        for (uint32_t i = 0; i < a->scalarOutputCount; i++) a->scalarOutput[i] = out[i];
        return kIOReturnSuccess;
    }
    case 1: {   // test: 1 ingresso (id), 1 uscita (sequenza)
        if (a->scalarInputCount != 1 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureOutputSize)
            return kIOReturnBadArgument;
        if (a->scalarInput[0] > 0xff) return kIOReturnBadArgument;
        return fOwner->runCommand((uint32_t)a->scalarInput[0], &a->scalarOutput[0]);
    }
    case 2: {   // fw: contenuto del file in ingresso (inline fino a 4 KB, oltre come descrittore); uscita slot, byte
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 2 || a->structureOutputSize) return kIOReturnBadArgument;
        const uint8_t *src = nullptr; uint32_t len = 0; uint8_t *buf = nullptr;
        if (a->structureInputDescriptor) {
            IOMemoryDescriptor *md = a->structureInputDescriptor;
            uint64_t l = md->getLength();
            if (!l || l > kFwMaxSize) return kIOReturnBadArgument;
            buf = (uint8_t *)IOMalloc((vm_size_t)l);
            if (!buf) return kIOReturnNoMemory;
            if (md->prepare() != kIOReturnSuccess) { IOFree(buf, (vm_size_t)l); return kIOReturnVMError; }
            uint64_t got = md->readBytes(0, buf, l);
            md->complete();
            if (got != l) { IOFree(buf, (vm_size_t)l); return kIOReturnVMError; }
            src = buf; len = (uint32_t)l;
        } else {
            src = (const uint8_t *)a->structureInput; len = a->structureInputSize;
        }
        IOReturn r = fOwner->fwLoad(src, len, &a->scalarOutput[0]);
        a->scalarOutput[1] = len;
        if (buf) IOFree(buf, len);
        return r;
    }
    case 3: {   // reset: nessun ingresso, 1 uscita (contatore dei reset); dettagli in PS-reset-*
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureOutputSize)
            return kIOReturnBadArgument;
        IOReturn r = fOwner->resetGpu();
        uint64_t out[7]; fOwner->status7(out);
        a->scalarOutput[0] = out[6];
        return r;
    }
    case 4: {   // wpr: pacchetto WPR in ingresso (descrittore oltre 4 KB); uscita: byte
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 1 || a->structureOutputSize) return kIOReturnBadArgument;
        IOMemoryDescriptor *md = a->structureInputDescriptor;
        if (!md) return kIOReturnBadArgument;            // il pacchetto è sempre oltre 4 KB
        uint64_t l = md->getLength();
        if (!l || l > 0x80000) return kIOReturnBadArgument;   // 0.33.0: dispatch alzato a 0x80000 come wprLoad (blob col PMU reale k2203, 0x45D00)
        uint8_t *buf = (uint8_t *)IOMalloc((vm_size_t)l);
        if (!buf) return kIOReturnNoMemory;
        IOReturn r = md->prepare();
        if (r == kIOReturnSuccess) {
            uint64_t got = md->readBytes(0, buf, l);
            md->complete();
            r = got == l ? fOwner->wprLoad(buf, (uint32_t)l) : kIOReturnVMError;
        }
        IOFree(buf, (vm_size_t)l);
        a->scalarOutput[0] = l;
        return r;
    }
    case 5: {   // acr-cfg: 1 ingresso (flag), 1 uscita (flag in uso)
        if (a->scalarInputCount != 1 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureOutputSize)
            return kIOReturnBadArgument;
        if (a->scalarInput[0] & ~0xfffffull) return kIOReturnBadArgument;   // 0.78.0: cap 0xfffff (libera bit 19 = TEST 98 Ramo B (i)+FIX transcfg(6) 0x80000; 0.76.0 era 0x7ffff bit 18 TEST 97 0x40000)
        fOwner->setAcrCfg((uint32_t)a->scalarInput[0]);
        a->scalarOutput[0] = a->scalarInput[0];
        return kIOReturnSuccess;
    }
    case 6: {   // cp-apri: 2 uscite (stato della sessione, sequenza)
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 2 || a->structureInputSize || a->structureOutputSize) return kIOReturnBadArgument;
        return fOwner->cpOpen(a->scalarOutput);
    }
    case 7: {   // cp-lancia: .pjob in ingresso (descrittore oltre 4 KB), byte di uscita, 4 valori
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 4) return kIOReturnBadArgument;
        IOMemoryDescriptor *imd = a->structureInputDescriptor, *omd = a->structureOutputDescriptor;
        uint64_t il = imd ? imd->getLength() : a->structureInputSize, ol = omd ? omd->getLength() : a->structureOutputSize;
        if (il < 160 || il > 0x4011080 || ol > 0x4000000) return kIOReturnBadArgument;   // ol = 0 solo per lavori v4 (controllo in cpRun)
        if (!imd && !a->structureInput) return kIOReturnBadArgument;
        if (!omd && !a->structureOutput && ol) return kIOReturnBadArgument;
        if (imd && imd->prepare() != kIOReturnSuccess) return kIOReturnVMError;
        if (omd && omd->prepare() != kIOReturnSuccess) { if (imd) imd->complete(); return kIOReturnVMError; }
        if (!omd && ol) bzero(a->structureOutput, (size_t)ol);
        IOReturn r = fOwner->cpRun((const uint8_t *)a->structureInput, imd, il, (uint8_t *)a->structureOutput, omd, ol, a->scalarOutput);
        if (omd) omd->complete();
        if (imd) imd->complete();
        return r;
    }
    case 8: {   // cp-chiudi: 1 uscita (stato della sessione)
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureOutputSize) return kIOReturnBadArgument;
        return fOwner->cpClose(a->scalarOutput);
    }
    case 9: {   // cp-stato: 4 uscite
        if (a->scalarInputCount != 0 || a->scalarOutputCount != 4 || a->structureInputSize || a->structureOutputSize) return kIOReturnBadArgument;
        fOwner->cpStatus(a->scalarOutput);
        return kIOReturnSuccess;
    }
    case 10: {  // reg-leggi (0.30.0): 2 ingressi (offset, parole 1..1024), struttura in uscita di 4*parole byte, 1 uscita (parole)
        if (a->scalarInputCount != 2 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureInputDescriptor ||
            a->structureOutputDescriptor) return kIOReturnBadArgument;
        if (a->scalarInput[0] > 0xffffffffull || a->scalarInput[1] == 0 || a->scalarInput[1] > 1024) return kIOReturnBadArgument;
        uint32_t n = (uint32_t)a->scalarInput[1];
        if (!a->structureOutput || a->structureOutputSize != 4 * n) return kIOReturnBadArgument;
        IOReturn r = fOwner->regRead((uint32_t)a->scalarInput[0], n, (uint32_t *)a->structureOutput);
        a->scalarOutput[0] = r == kIOReturnSuccess ? n : 0;
        return r;
    }
    case 11: {  // reg-scrivi (0.40.0): 2 ingressi (offset, valore), 1 uscita (readback). Allow-list rigida nel kext.
        if (a->scalarInputCount != 2 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureInputDescriptor ||
            a->structureOutputSize || a->structureOutputDescriptor) return kIOReturnBadArgument;
        if (a->scalarInput[0] > 0xffffffffull || a->scalarInput[1] > 0xffffffffull) return kIOReturnBadArgument;
        uint32_t rb = 0;
        IOReturn r = fOwner->regWrite((uint32_t)a->scalarInput[0], (uint32_t)a->scalarInput[1], &rb);
        a->scalarOutput[0] = rb;
        return r;
    }
    case 12: {  // i2c-rd16 (0.42.0): 3 ingressi (busreg_off, addr7, reg), 1 uscita (u16 big-endian, o 0xffffffff). Gate bus 0x00d0xx, GPU idle.
        if (a->scalarInputCount != 3 || a->scalarOutputCount != 1 || a->structureInputSize || a->structureInputDescriptor ||
            a->structureOutputSize || a->structureOutputDescriptor) return kIOReturnBadArgument;
        if (a->scalarInput[0] > 0xffffffffull || a->scalarInput[1] > 0x7full || a->scalarInput[2] > 0xffull) return kIOReturnBadArgument;
        uint32_t v = 0xffffffffu;
        IOReturn r = fOwner->i2cRd16((uint32_t)a->scalarInput[0], (uint32_t)a->scalarInput[1], (uint32_t)a->scalarInput[2], &v);
        a->scalarOutput[0] = v;
        return r;
    }
    default:
        return kIOReturnUnsupported;
    }
}

IOService *PascalPost::probe(IOService *provider, SInt32 *score) {
    if (!bootFlag("-ppost")) return nullptr;    // senza -ppost lascia il dispositivo a PascalProbe
    return IOService::probe(provider, score);
}

bool PascalPost::start(IOService *provider) {
    if (!IOService::start(provider)) return false;
    fPci = OSDynamicCast(IOPCIDevice, provider);
    if (!fPci) return false;
    fPci->retain();
    setProperty("PS-version", "0.30.0");
    setProperty("IOUserClientClass", "PascalPostUserClient");   // 0.13.0: pascalctl
    fCmdLock = IOLockAlloc();
    PSLOG("avvio su macOS kernel %d.%d", version_major, version_minor);

    fPci->setMemoryEnable(true);
    fPci->setBusMasterEnable(true);
    fBar0 = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, kIOMapInhibitCache);
    if (fBar0) { fMmio = (volatile uint8_t *)fBar0->getVirtualAddress(); fBar0Len = (uint32_t)fBar0->getLength(); }

    uint32_t boot0 = rd32(NV_PMC_BOOT_0);
    uint32_t t0 = rd32(NV_PTIMER_TIME_0); IODelay(1000); uint32_t t1 = rd32(NV_PTIMER_TIME_0);
    if (((boot0 >> 20) & 0x1FF) != 0x137 || t0 == t1) {
        PSLOG("GPU non pronta o non GP107 (PMC_BOOT_0 0x%08x): mi fermo", boot0);
        setProperty("PS-result", "gpu non pronta");
    } else {
        report("prima");
        if (rd32(NV_DEVINIT_STATUS) & 0x2) {
            PSLOG("POST già eseguito: non faccio niente");
            setProperty("PS-result", "gia postata");
        } else if (!readVbios()) {
            setProperty("PS-result", "vbios non leggibile");
        } else if (runDevinit()) {
            if (!bootFlag("-ppostnopreos")) runPreOs();
            report("dopo");
        } else {
            report("dopo");
        }
    }
    if (rd32(NV_DEVINIT_STATUS) & 0x2) { reportFifo(); probeBar1(); grRecon(); scrubTest(); }
    // 0.14.0: la VBIOS resta in memoria per pascalctl reset (liberata in stop)
    registerService();
    return true;    // resta caricato, così le proprietà si leggono con ioreg
}

void PascalPost::stop(IOService *provider) {
    fMmio = nullptr; fBar0Len = 0;
    OSSafeReleaseNULL(fJobMap);
    OSSafeReleaseNULL(fBar1);
    OSSafeReleaseNULL(fBar0);
    OSSafeReleaseNULL(fRom);
    OSSafeReleaseNULL(fPci);
    for (auto &d : fFw) OSSafeReleaseNULL(d);
    OSSafeReleaseNULL(fWpr);
    if (fFlushPage) { fFlushPage->complete(); OSSafeReleaseNULL(fFlushPage); }
    if (fAcrRam) { fAcrRam->complete(); OSSafeReleaseNULL(fAcrRam); }
    if (fCxDma) { fCxDma->clearMemoryDescriptor(); OSSafeReleaseNULL(fCxDma); }
    if (fCxBuf) { fCxBuf->complete(); OSSafeReleaseNULL(fCxBuf); }
    if (fCmdLock) { IOLockFree(fCmdLock); fCmdLock = nullptr; }
    IOService::stop(provider);
}
