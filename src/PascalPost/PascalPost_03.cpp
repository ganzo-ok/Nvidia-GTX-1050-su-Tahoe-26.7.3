// PascalPost 0.3.0: POST GP107 seguito da campioni distribuiti BAR1 in sola lettura.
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
//   6. dopo il POST legge due volte sei campioni di 64 byte distribuiti nella finestra BAR1;
//      non scrive sulla GPU e pubblica solo offset, stabilità e hash dei campioni.
//
// Boot-arg:
//   -ppost         abilita il kext (altrimenti non fa niente)
//   -ppostnopreos  salta il passo 4

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <libkern/version.h>
#include <pexpert/pexpert.h>
#include <mach/kmod.h>

#define PSLOG(fmt, ...) IOLog("PascalPost: " fmt "\n", ##__VA_ARGS__)

extern "C" kern_return_t _start(kmod_info_t *ki, void *d);
extern "C" kern_return_t _stop(kmod_info_t *ki, void *d);
extern "C" { KMOD_EXPLICIT_DECL(it.xps9560.PascalPost, "0.3.0", _start, _stop) }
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

static constexpr uint32_t kRomChunk = 0x1000, kRomMax = 0x30000;
static constexpr uint8_t  kAppPreOs = 0x01, kAppDevinit = 0x04;

// descrittore di un'app PMU della VBIOS (nouveau nvbios_pmuR)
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
    void sampleBar1(uint32_t index, uint64_t offset, volatile const uint8_t *base);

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

void PascalPost::sampleBar1(uint32_t index, uint64_t offset, volatile const uint8_t *base) {
    static constexpr uint32_t kSampleWords = 16;
    volatile const uint32_t *sampleAddress = (volatile const uint32_t *)(base + offset);
    uint32_t first[kSampleWords], second[kSampleWords];
    bool stable = true, allOnes = true, allZeros = true;
    for (uint32_t i = 0; i < kSampleWords; i++) first[i] = sampleAddress[i];
    for (uint32_t i = 0; i < kSampleWords; i++) second[i] = sampleAddress[i];
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < kSampleWords; i++) {
        if (first[i] != second[i]) stable = false;
        if (first[i] != 0xFFFFFFFFu) allOnes = false;
        if (first[i] != 0) allZeros = false;
        for (uint32_t byte = 0; byte < sizeof(uint32_t); byte++) {
            hash ^= (first[i] >> (byte * 8)) & 0xFF;
            hash *= 16777619u;
        }
    }

    char key[48];
    snprintf(key, sizeof key, "PS-bar1-sample-%u-offset", index); put32(key, (uint32_t)offset);
    snprintf(key, sizeof key, "PS-bar1-sample-%u-hash", index); put32(key, hash);
    snprintf(key, sizeof key, "PS-bar1-sample-%u-stable", index); setProperty(key, stable ? "Yes" : "No");
    snprintf(key, sizeof key, "PS-bar1-sample-%u-all-ones", index); setProperty(key, allOnes ? "Yes" : "No");
    snprintf(key, sizeof key, "PS-bar1-sample-%u-all-zeros", index); setProperty(key, allZeros ? "Yes" : "No");
    PSLOG("BAR1 campione %u offset 0x%llx: stabile=%s tutti-1=%s tutti-0=%s hash=0x%08x",
          index, (unsigned long long)offset, stable ? "si" : "no",
          allOnes ? "si" : "no", allZeros ? "si" : "no", hash);
}

void PascalPost::probeBar1() {
    static constexpr uint64_t kSampleBytes = 64;
    fBar1 = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress1, kIOMapInhibitCache);
    if (!fBar1) {
        setProperty("PS-bar1-result", "map failed");
        PSLOG("BAR1: mapping non riuscito; nessuna lettura eseguita");
        return;
    }

    uint64_t length = fBar1->getLength();
    put32("PS-bar1-length-mb", (uint32_t)(length >> 20));
    if (length < 32 * 1024 * 1024 || length > UINT32_MAX ||
        !fBar1->getVirtualAddress()) {
        setProperty("PS-bar1-result", "range non valido");
        PSLOG("BAR1: mapping fuori intervallo o senza indirizzo virtuale (%llu byte)",
              (unsigned long long)length);
        OSSafeReleaseNULL(fBar1);
        return;
    }

    uint64_t offsets[] = {
        0,
        4 * 1024,
        1 * 1024 * 1024,
        16 * 1024 * 1024,
        (length / 2) & ~0x3ULL,
        (length - kSampleBytes) & ~0x3ULL
    };
    for (uint32_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        if (offsets[i] > length - kSampleBytes) {
            setProperty("PS-bar1-result", "range non valido");
            PSLOG("BAR1: offset campione %u oltre la finestra", i);
            OSSafeReleaseNULL(fBar1);
            return;
        }
    }

    volatile const uint8_t *base = (volatile const uint8_t *)fBar1->getVirtualAddress();
    for (uint32_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++)
        sampleBar1(i, offsets[i], base);

    setProperty("PS-bar1-sample-count", (uint32_t)(sizeof(offsets) / sizeof(offsets[0])), 32);
    setProperty("PS-bar1-result", "six samples read");
    OSSafeReleaseNULL(fBar1);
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
    setProperty("PS-version", "0.3.0");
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
    if (rd32(NV_DEVINIT_STATUS) & 0x2) probeBar1();
    OSSafeReleaseNULL(fRom);
    registerService();
    return true;    // resta caricato, così le proprietà si leggono con ioreg
}

void PascalPost::stop(IOService *provider) {
    fMmio = nullptr; fBar0Len = 0;
    OSSafeReleaseNULL(fBar1);
    OSSafeReleaseNULL(fBar0);
    OSSafeReleaseNULL(fRom);
    OSSafeReleaseNULL(fPci);
    IOService::stop(provider);
}
