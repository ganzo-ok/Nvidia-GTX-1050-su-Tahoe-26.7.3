// PascalProbe: primo kext di prova per la GTX 1050 Mobile (GP107, 10de:1c8d) dell'XPS 15 9560.
//
// Cosa fa (solo lettura, nessuna scrittura nei registri della GPU):
//   1. si aggancia all'IOPCIDevice NVIDIA;
//   2. legge lo spazio di configurazione PCI (ID, sottosistema, BAR, stato del link PCIe);
//   3. mappa BAR0 e legge pochi registri noti (PMC_BOOT_0, PMC_ENABLE, strap, timer);
//   4. pubblica tutto nell'IORegistry (proprietà "PP-*") e nel log di sistema ("PascalProbe:");
//   5. SOLO con il boot-arg -pprobeoff: smette di accedere alla GPU e la spegne con il metodo ACPI _OFF.
//
// Boot-arg:
//   -pprobeskip  il kext si carica ma non tocca la GPU (start fallisce subito)
//   -pprobeoff   dopo la lettura spegne la dGPU (DGPU._OFF della SSDT, oppure PEGP._OFF)
//
// Registri: nomi e offset dal driver nouveau di Linux (nvkm/engine/device/base.c, subdev/timer), MIT.

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <libkern/version.h>
#include <pexpert/pexpert.h>
#include <mach/kmod.h>

#define PPLOG(fmt, ...) IOLog("PascalProbe: " fmt "\n", ##__VA_ARGS__)

extern "C" kern_return_t _start(kmod_info_t *ki, void *d);
extern "C" kern_return_t _stop(kmod_info_t *ki, void *d);
extern "C" { KMOD_EXPLICIT_DECL(it.xps9560.PascalProbe, "0.1.0", _start, _stop) }
extern "C" kern_return_t _start(kmod_info_t *, void *) { return KERN_SUCCESS; }
extern "C" kern_return_t _stop(kmod_info_t *, void *)  { return KERN_SUCCESS; }

// --- registri BAR0 (nouveau) ---
static constexpr uint32_t NV_PMC_BOOT_0     = 0x000000; // identità del chip
static constexpr uint32_t NV_PMC_ENABLE     = 0x000200; // motori abilitati
static constexpr uint32_t NV_PMC_BOOT_42    = 0x000a00; // identità estesa (Pascal+)
static constexpr uint32_t NV_PTIMER_TIME_0  = 0x009400; // timer GPU, parte bassa (ns)
static constexpr uint32_t NV_PTIMER_TIME_1  = 0x009410; // timer GPU, parte alta
static constexpr uint32_t NV_PEXTDEV_BOOT_0 = 0x101000; // strap di avvio (cristallo, ecc.)
static constexpr uint32_t NV_PFB_MMU_LOCAL_MEMORY_RANGE = 0x100ce0; // dimensione VRAM (da decodificare)

class PascalProbe : public IOService {
    OSDeclareDefaultStructors(PascalProbe)

    IOPCIDevice *fPci  = nullptr;
    IOMemoryMap *fBar0 = nullptr;
    volatile uint8_t *fMmio = nullptr;
    uint32_t fBar0Len = 0;

    uint32_t rd32(uint32_t off) const {
        if (!fMmio || off + 4 > fBar0Len) return 0xFFFFFFFFu;
        return *(volatile uint32_t *)(fMmio + off);
    }
    void put32(const char *key, uint32_t v) { setProperty(key, v, 32); }

    void dumpConfigSpace();
    bool probeMmio();
    void powerOff();

public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
};

OSDefineMetaClassAndStructors(PascalProbe, IOService)

void PascalProbe::dumpConfigSpace() {
    uint16_t ven = fPci->configRead16(kIOPCIConfigVendorID);
    uint16_t dev = fPci->configRead16(kIOPCIConfigDeviceID);
    uint8_t  rev = fPci->configRead8(kIOPCIConfigRevisionID);
    uint32_t sub = fPci->configRead32(kIOPCIConfigSubSystemVendorID);
    uint16_t cmd = fPci->configRead16(kIOPCIConfigCommand);
    PPLOG("PCI %04x:%04x rev %02x subsys %04x:%04x command 0x%04x", ven, dev, rev, sub & 0xFFFF, sub >> 16, cmd);
    put32("PP-pci-vendor", ven); put32("PP-pci-device", dev); put32("PP-pci-revision", rev);
    put32("PP-pci-subsystem", sub); put32("PP-pci-command", cmd);

    for (int i = 0; i < 6; i++) {
        uint32_t bar = fPci->configRead32(kIOPCIConfigBaseAddress0 + i * 4);
        PPLOG("BAR%d raw 0x%08x", i, bar);
    }
    for (uint32_t i = 0; i < fPci->getDeviceMemoryCount(); i++) {
        IODeviceMemory *m = fPci->getDeviceMemoryWithIndex(i);
        if (m) PPLOG("memory range %u: phys 0x%llx size 0x%llx (%llu MB)", i,
                     (unsigned long long)m->getPhysicalAddress(), (unsigned long long)m->getLength(),
                     (unsigned long long)(m->getLength() >> 20));
    }

    uint8_t cap = 0;
    if (fPci->findPCICapability(kIOPCIPCIExpressCapability, &cap) && cap) {
        uint32_t lcap = fPci->configRead32(cap + 0x0C);
        uint16_t lsta = fPci->configRead16(cap + 0x12);
        PPLOG("PCIe link: max Gen%u x%u, current Gen%u x%u", lcap & 0xF, (lcap >> 4) & 0x3F, lsta & 0xF, (lsta >> 4) & 0x3F);
        put32("PP-pcie-linkcap", lcap); put32("PP-pcie-linkstatus", lsta);
    }
    uint8_t pm = 0;
    if (fPci->findPCICapability(kIOPCIPowerManagementCapability, &pm) && pm) {
        uint16_t pmcsr = fPci->configRead16(pm + 4);
        PPLOG("PCI power state D%u", pmcsr & 3);
        put32("PP-pci-pmcsr", pmcsr);
    }
}

bool PascalProbe::probeMmio() {
    fBar0 = fPci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0, kIOMapInhibitCache);
    if (!fBar0) { PPLOG("impossibile mappare BAR0"); return false; }
    fMmio = (volatile uint8_t *)fBar0->getVirtualAddress();
    fBar0Len = (uint32_t)fBar0->getLength();
    PPLOG("BAR0 mappato: %u MB", fBar0Len >> 20);

    uint32_t boot0 = rd32(NV_PMC_BOOT_0);
    if (boot0 == 0xFFFFFFFFu || boot0 == 0) {
        PPLOG("PMC_BOOT_0 = 0x%08x: la GPU non risponde (spenta o link giù)", boot0);
        put32("PP-boot0", boot0);
        return false;
    }
    uint32_t chipset = (boot0 & 0x1FF00000u) >> 20;   // come nouveau: 0x137 = GP107
    uint32_t chiprev = boot0 & 0xFF;
    uint32_t boot42  = rd32(NV_PMC_BOOT_42);
    uint32_t enable  = rd32(NV_PMC_ENABLE);
    uint32_t strap   = rd32(NV_PEXTDEV_BOOT_0);
    uint32_t memrng  = rd32(NV_PFB_MMU_LOCAL_MEMORY_RANGE);

    // il timer deve avanzare: prova che la GPU è viva, non solo che BAR0 risponde
    uint32_t t0 = rd32(NV_PTIMER_TIME_0), t0h = rd32(NV_PTIMER_TIME_1);
    IODelay(1000);
    uint32_t t1 = rd32(NV_PTIMER_TIME_0);
    bool alive = (t1 != t0);

    const char *name = (chipset == 0x137) ? "GP107" : (chipset == 0x136) ? "GP106" :
                       (chipset == 0x138) ? "GP108" : (chipset >= 0x130 && chipset < 0x140) ? "Pascal (altro)" : "non Pascal";
    PPLOG("PMC_BOOT_0 0x%08x -> chipset 0x%03x (%s) rev 0x%02x", boot0, chipset, name, chiprev);
    PPLOG("PMC_BOOT_42 0x%08x  PMC_ENABLE 0x%08x  PEXTDEV_BOOT_0 0x%08x  MEM_RANGE 0x%08x", boot42, enable, strap, memrng);
    PPLOG("PTIMER 0x%08x%08x -> +%u dopo 1 ms: %s", t0h, t0, t1 - t0, alive ? "GPU VIVA" : "timer fermo");

    put32("PP-boot0", boot0); put32("PP-chipset", chipset); put32("PP-chiprev", chiprev);
    put32("PP-boot42", boot42); put32("PP-pmc-enable", enable); put32("PP-strap", strap);
    put32("PP-mem-range", memrng); put32("PP-timer-delta-1ms", t1 - t0);
    setProperty("PP-chip-name", name);
    setProperty("PP-gpu-alive", alive);
    return true;
}

void PascalProbe::powerOff() {
    // prima smettiamo di toccare la GPU
    fMmio = nullptr; fBar0Len = 0;
    OSSafeReleaseNULL(fBar0);

    IOACPIPlatformDevice *acpi = nullptr;
    const char *method = nullptr;

    // 1) il dispositivo DGPU della nostra SSDT (_HID "DGPU1000")
    OSDictionary *match = IOService::nameMatching("DGPU1000");
    if (match) {
        IOService *svc = IOService::waitForMatchingService(match, 2000000000ULL /* 2 s */); // non consuma match; svc è retained
        match->release();
        if (svc) { acpi = OSDynamicCast(IOACPIPlatformDevice, svc); if (acpi) { acpi->retain(); method = "_OFF"; } svc->release(); }
    }
    // 2) ripiego: il nodo ACPI della GPU stessa (PEGP)
    if (!acpi) {
        acpi = OSDynamicCast(IOACPIPlatformDevice, fPci->getProperty("acpi-device"));
        if (acpi) { acpi->retain(); method = "_OFF"; }
    }
    if (!acpi) { PPLOG("nessun dispositivo ACPI per lo spegnimento: la GPU resta accesa"); setProperty("PP-power", "on (no ACPI)"); return; }

    PPLOG("spegnimento: %s.%s", acpi->getName(), method);
    IOReturn r = acpi->evaluateObject(method);
    PPLOG("evaluateObject(%s) = 0x%x", method, r);
    setProperty("PP-power", r == kIOReturnSuccess ? "off" : "off failed");
    acpi->release();
}

static bool bootFlag(const char *name) { int dummy = 0; return PE_parse_boot_argn(name, &dummy, sizeof dummy); }

bool PascalProbe::start(IOService *provider) {
    if (bootFlag("-pprobeskip")) { PPLOG("-pprobeskip: non tocco la GPU"); return false; }
    if (!IOService::start(provider)) return false;
    fPci = OSDynamicCast(IOPCIDevice, provider);
    if (!fPci) return false;
    fPci->retain();

    PPLOG("avvio su macOS kernel %d.%d (%s)", version_major, version_minor, fPci->getName());
    setProperty("PP-version", "0.1.0");

    dumpConfigSpace();
    fPci->setMemoryEnable(true);
    bool ok = probeMmio();
    setProperty("PP-result", ok ? "ok" : "gpu non raggiungibile");

    if (bootFlag("-pprobeoff")) powerOff();
    else setProperty("PP-power", "on");

    registerService();   // visibile come PascalProbe in ioreg
    PPLOG("fine (%s)", ok ? "ok" : "errore");
    return true;         // resta caricato anche in caso d'errore, così le proprietà si leggono con ioreg
}

void PascalProbe::stop(IOService *provider) {
    fMmio = nullptr; fBar0Len = 0;
    OSSafeReleaseNULL(fBar0);
    OSSafeReleaseNULL(fPci);
    IOService::stop(provider);
}
