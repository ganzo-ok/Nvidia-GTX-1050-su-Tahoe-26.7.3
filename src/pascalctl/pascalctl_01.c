// pascalctl 0.1 – lancia le prove di PascalPost (0.13.0+) dopo il login, senza riavviare (ANALISI_14, fase 1).
//
//   pascalctl info                       legge le proprietà PS-* da ioreg (non serve root, non tocca la GPU)
//   sudo pascalctl status                stato del kext attraverso lo user client (non tocca la GPU)
//   sudo pascalctl test <nome> [--salva DIR]
//        nomi: wr cmd ce q sys gr scrub (le prove dei Test 10, 13-18)
//        stampa le proprietà PS-<nome>-* (e PS-cmp-* per le prove che usano BAR1) e, con --salva,
//        le scrive anche in DIR/pascalctl_<nome>_NN.txt (NN progressivo, non sovrascrive)
//
// Compilazione: bash build_pascalctl_01.sh
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const struct { const char *name; uint32_t id; const char *prefix; int bar1; } kTests[] = {
    { "wr", 1, "PS-wr-", 1 }, { "cmd", 2, "PS-cmd-", 1 }, { "ce", 3, "PS-ce-", 1 }, { "q", 4, "PS-q-", 1 },
    { "sys", 5, "PS-sys-", 1 }, { "gr", 6, "PS-gr-", 0 }, { "scrub", 7, "PS-scrub-", 0 },
};

static void usage(void) {
    fprintf(stderr, "uso: pascalctl info | status | test <wr|cmd|ce|q|sys|gr|scrub> [--salva DIR]\n");
    exit(2);
}

static io_service_t findService(void) {
    io_service_t s = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("PascalPost"));
    if (!s) { fprintf(stderr, "PascalPost non trovato: kext non caricato o avvio senza -ppost\n"); exit(1); }
    return s;
}

// stampa (e scrive su f, se non NULL) le proprietà che iniziano con uno dei prefissi, in ordine
static void dumpProps(io_service_t svc, const char *p1, const char *p2, FILE *f) {
    CFMutableDictionaryRef d = NULL;
    if (IORegistryEntryCreateCFProperties(svc, &d, kCFAllocatorDefault, 0) != KERN_SUCCESS || !d) {
        fprintf(stderr, "lettura proprietà fallita\n"); return;
    }
    CFIndex n = CFDictionaryGetCount(d);
    const void **keys = calloc((size_t)n, sizeof *keys), **vals = calloc((size_t)n, sizeof *vals);
    CFDictionaryGetKeysAndValues(d, keys, vals);
    char (*lines)[512] = calloc((size_t)n, sizeof *lines);
    int m = 0;
    for (CFIndex i = 0; i < n; i++) {
        char k[128];
        if (CFGetTypeID(keys[i]) != CFStringGetTypeID() ||
            !CFStringGetCString(keys[i], k, sizeof k, kCFStringEncodingUTF8)) continue;
        if (strncmp(k, p1, strlen(p1)) && (!p2 || strncmp(k, p2, strlen(p2)))) continue;
        char v[384] = "?";
        CFTypeID t = CFGetTypeID(vals[i]);
        if (t == CFStringGetTypeID()) CFStringGetCString(vals[i], v, sizeof v, kCFStringEncodingUTF8);
        else if (t == CFNumberGetTypeID()) {
            long long x = 0; CFNumberGetValue(vals[i], kCFNumberLongLongType, &x);
            snprintf(v, sizeof v, "0x%08llx (%lld)", (unsigned long long)x & 0xffffffffull, x);
        } else if (t == CFBooleanGetTypeID()) snprintf(v, sizeof v, "%s", CFBooleanGetValue(vals[i]) ? "true" : "false");
        else if (t == CFDataGetTypeID()) snprintf(v, sizeof v, "<%ld byte>", (long)CFDataGetLength(vals[i]));
        snprintf(lines[m++], sizeof lines[0], "%-28s = %s", k, v);
    }
    qsort(lines, (size_t)m, sizeof lines[0], (int (*)(const void *, const void *))strcmp);
    for (int i = 0; i < m; i++) { printf("%s\n", lines[i]); if (f) fprintf(f, "%s\n", lines[i]); }
    free(lines); free(keys); free(vals); CFRelease(d);
}

static io_connect_t openClient(io_service_t svc) {
    if (geteuid() != 0) { fprintf(stderr, "serve sudo\n"); exit(1); }
    io_connect_t c = 0;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 0, &c);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "IOServiceOpen fallito (0x%x): kext senza user client (serve 0.13.0+) o già aperto da un altro pascalctl\n", kr);
        exit(1);
    }
    return c;
}

static FILE *openSave(const char *dir, const char *name, char *path, size_t len) {
    for (int nn = 1; nn < 100; nn++) {
        snprintf(path, len, "%s/pascalctl_%s_%02d.txt", dir, name, nn);
        if (access(path, F_OK) != 0) return fopen(path, "wx");   // mai sovrascrivere
    }
    return NULL;
}

int main(int argc, char **argv) {
    if (argc < 2) usage();
    io_service_t svc = findService();
    if (!strcmp(argv[1], "info")) { dumpProps(svc, "PS-", NULL, NULL); return 0; }
    if (!strcmp(argv[1], "status")) {
        io_connect_t c = openClient(svc);
        uint64_t out[5] = {0}; uint32_t n = 5;
        kern_return_t kr = IOConnectCallScalarMethod(c, 0, NULL, 0, out, &n);
        IOServiceClose(c);
        if (kr != KERN_SUCCESS) { fprintf(stderr, "status fallito (0x%x)\n", kr); return 1; }
        printf("versione kext   %llu.%llu.%llu\nPOST fatto      %s\nPMC_ENABLE      0x%08llx\nprove eseguite  %llu\nprova in corso  %s\n",
               out[0] >> 16, (out[0] >> 8) & 0xff, out[0] & 0xff, out[1] ? "sì" : "no", out[2], out[3], out[4] ? "sì" : "no");
        return 0;
    }
    if (!strcmp(argv[1], "test")) {
        if (argc != 3 && !(argc == 5 && !strcmp(argv[3], "--salva"))) usage();
        int t = -1;
        for (int i = 0; i < (int)(sizeof kTests / sizeof kTests[0]); i++) if (!strcmp(argv[2], kTests[i].name)) t = i;
        if (t < 0) usage();
        FILE *f = NULL; char path[1024] = "";
        if (argc == 5 && !(f = openSave(argv[4], kTests[t].name, path, sizeof path))) {
            fprintf(stderr, "impossibile creare il file in %s\n", argv[4]); return 1;
        }
        io_connect_t c = openClient(svc);
        uint64_t in = kTests[t].id, seq = 0; uint32_t n = 1;
        time_t now = time(NULL);
        kern_return_t kr = IOConnectCallScalarMethod(c, 1, &in, 1, &seq, &n);
        IOServiceClose(c);
        char hdr[256];
        snprintf(hdr, sizeof hdr, "# pascalctl 0.1 · test %s · %s# esito chiamata 0x%x · sequenza %llu",
                 kTests[t].name, ctime(&now), kr, seq);
        printf("%s\n", hdr); if (f) fprintf(f, "%s\n", hdr);
        if (kr == KERN_SUCCESS) dumpProps(svc, kTests[t].prefix, kTests[t].bar1 ? "PS-cmp-" : NULL, f);
        else fprintf(stderr, "prova non eseguita (0x%x: %s)\n", kr,
                     kr == kIOReturnBusy ? "occupato" : kr == kIOReturnNotReady ? "GPU non pronta" : "errore");
        if (f) { fclose(f); printf("salvato in %s\n", path); }
        return kr == KERN_SUCCESS ? 0 : 1;
    }
    usage();
}
