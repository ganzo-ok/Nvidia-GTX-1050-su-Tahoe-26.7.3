// pascalctl 0.29 (TEST 98, Linux sera-158): cap acr-cfg alzato a 0xfffff per il bit 0x80000 (Ramo B (i) + FIX
//   transcfg(6): dump loader_config_v1 @DMEM0/FBIF + wr SEC2 FBIF_TRANSCFG(6)=0x4 & FBIF_CTL bit7 prima di STARTCPU,
//   per sbloccare la DMA del codice LS dalla WPR), kext PascalPost 0.77.0. Nessun'altra differenza rispetto a 0.28.
// pascalctl 0.17 – lancia le prove di PascalPost dopo il login, senza riavviare (ANALISI_14 fase 1, ANALISI_15 fase 2).
// 0.20 (TEST_81, Linux sera-63): sottocomandi `i2c-rd16 <busreg> <addr7> <reg>` e `i2c-scan` = sonda INA3221 via
// selettore 12 del kext 0.42.0 (bit-bang gf119 in-kernel, GPU idle). i2c-scan cicla drive 0..7 x addr 0x40..0x43.
// 0.19 (TEST_74): sottocomando `reg-scrivi <off_hex> <val_hex>` = scrittura MIRATA di UN registro via selettore 11 del
//      kext 0.40.0, con readback. Il kext impone una ALLOW-LIST rigida (solo 0x137044 COEFF PLL spento Stadio 1, e
//      0x137024 COEFF GPCPLL Stadio 2 reclock). Serve per l'esperimento write GPCPLL autorizzato dall'utente (Linux sera-46).
// 0.17 (sonda MMIO stato-secure PMU): nuovo sottocomando `reg-leggi <off_hex> <parole>` = lettura grezza di registri
//      BAR0 via selettore 10 del kext (SOLA LETTURA, vincolata alle RegZones ammesse dal kext: zone PMU 0x10a000-0x10a180
//      status/mailbox e 0x10a200-0x10b000 sicurezza/SCTL/reset). Nessuna scrittura sulla GPU. Serve per determinare se RM
//      LS-verifica davvero il PMU su questo GP107 (lettura gemella su Linux con driver proprietario caricato).
// Richiede PascalPost 0.14.0 per fw e reset, 0.15.0 per wpr e test acr (ANALISI_16), 0.16.0 per test acr-pio (variante A; acr = variante B), 0.17.0 per acr-cfg, 0.18.0 per i bit 3-8 di acr-cfg.
//
//   pascalctl info                       legge le proprietà PS-* da ioreg (non serve root, non tocca la GPU)
//   sudo pascalctl status                stato del kext attraverso lo user client (non tocca la GPU)
//   sudo pascalctl test <nome> [--salva DIR]
//        nomi: wr cmd ce q sys gr scrub acr acr-pio (le prove dei Test 10, 13-18, 21-22)
//        stampa le proprietà PS-<nome>-* (e PS-cmp-* per le prove che usano BAR1) e, con --salva,
//        le scrive anche in DIR/pascalctl_<nome>_NN.txt (NN progressivo, non sovrascrive)
//   sudo pascalctl fw <file.bin>         carica un firmware NVIDIA nel kext (accettato solo se l'hash è conosciuto)
//   sudo pascalctl fw-tutti [cartella]   carica tutti i .bin sotto la cartella (predefinita: firmware/nvidia)
//   sudo pascalctl reset [--salva DIR]   spegne e riaccende la GPU (ACPI) e rifà il POST, senza riavviare
//   sudo pascalctl wpr <wpr_blob.bin>     carica il pacchetto WPR (src/acr/costruisci_wpr_01.py) per test acr
//   sudo pascalctl acr-cfg <0-0xfffff>         configurazione dell'ACR per i test successivi (bit 0 descrittore come nvgpu,
//                                        bit 1 blob nel descrittore, bit 2 init FB come nouveau); 0 = come nouveau
//
// Compilazione: bash build_pascalctl_14.sh
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fts.h>

static const struct { const char *name; uint32_t id; const char *prefix; int bar1; } kTests[] = {
    { "wr", 1, "PS-wr-", 1 }, { "cmd", 2, "PS-cmd-", 1 }, { "ce", 3, "PS-ce-", 1 }, { "q", 4, "PS-q-", 1 },
    { "sys", 5, "PS-sys-", 1 }, { "gr", 6, "PS-gr-", 0 }, { "scrub", 7, "PS-scrub-", 0 }, { "acr", 8, "PS-acr-", 1 },
    { "acr-pio", 9, "PS-acr-", 1 }, { "fecs", 10, "PS-fecs-", 2 }, { "golden", 11, "PS-golden-", 3 }, { "grch", 12, "PS-grch-", 4 }, { "cp", 13, "PS-cp-", 5 }, { "mt", 14, "PS-mt-", 5 },
    { "pmu-dry", 16, "PS-pmu-", 2 },   // 0.31.0 (ANALISI_43): prova a vuoto bootstrap PMU; stampa PS-pmu- + PS-acr-
    { "acr-rm", 17, "PS-acr-", 1 },    // 0.35.0: ACR di RM e2056 (proprio bootloader, PIO, bootvec 0); stampa PS-acr-
};

static void usage(void) {
    fprintf(stderr, "uso: pascalctl info | status | test <wr|cmd|ce|q|sys|gr|scrub|acr|acr-pio|acr-rm|fecs|golden|grch|cp|mt|pmu-dry> [--salva DIR]\n"
                    "               | fw <file.bin> | fw-tutti [cartella] | reset [--salva DIR] | wpr <file> | acr-cfg <0-0xfffff>\n"
                    "               | cp-apri | cp-lancia <file.pjob> [--uscita FILE] [--ripeti N] | cp-stato | cp-chiudi\n"
                    "               | reg-leggi <off_hex> <parole 1..1024>   (0.17: lettura MMIO BAR0, SOLA LETTURA, solo zone ammesse)\n"
                    "               | reg-scrivi <off_hex> <val_hex>         (0.19: scrittura MIRATA 1 reg + readback, allow-list rigida nel kext 0.40.0)\n"
                    "               | i2c-rd16 <busreg_hex> <addr7_hex> <reg_hex>  (0.20: lettura I2C 16-bit, bit-bang gf119, GPU idle)\n"
                    "               | i2c-scan                                     (0.20: scansione INA3221 su drive 0..7 x 0x40..0x43)\n");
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
    char (*lines)[720] = calloc((size_t)n, sizeof *lines);
    int m = 0;
    for (CFIndex i = 0; i < n; i++) {
        char k[128];
        if (CFGetTypeID(keys[i]) != CFStringGetTypeID() ||
            !CFStringGetCString(keys[i], k, sizeof k, kCFStringEncodingUTF8)) continue;
        if (strncmp(k, p1, strlen(p1)) && (!p2 || strncmp(k, p2, strlen(p2)))) continue;
        char v[640] = "?";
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

// carica un file nel kext (selettore 2); restituisce 0 se accettato
static int loadFw(io_connect_t c, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "%s: impossibile aprire\n", path); return 1; }
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len <= 0 || len > 256 * 1024) { fclose(f); fprintf(stderr, "%s: dimensione non valida\n", path); return 1; }
    unsigned char *buf = malloc((size_t)len);
    if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(buf); return 1; }
    fclose(f);
    uint64_t out[2] = {0}; uint32_t n = 2;
    kern_return_t kr = IOConnectCallMethod(c, 2, NULL, 0, buf, (size_t)len, out, &n, NULL, NULL);
    free(buf);
    if (kr == KERN_SUCCESS) printf("  caricato  slot %2llu  %7ld byte  %s\n", out[0], len, path);
    else printf("  RIFIUTATO (0x%x%s)  %s\n", kr, kr == kIOReturnNotPermitted ? ": hash sconosciuto" : "", path);
    return kr == KERN_SUCCESS ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc < 2) usage();
    io_service_t svc = findService();
    if (!strcmp(argv[1], "info")) { dumpProps(svc, "PS-", NULL, NULL); return 0; }
    if (!strcmp(argv[1], "status")) {
        io_connect_t c = openClient(svc);
        uint64_t out[7] = {0}; uint32_t n = 7;
        kern_return_t kr = IOConnectCallScalarMethod(c, 0, NULL, 0, out, &n);
        if (kr != KERN_SUCCESS) { n = 5; kr = IOConnectCallScalarMethod(c, 0, NULL, 0, out, &n); }   // kext 0.13.0
        IOServiceClose(c);
        if (kr != KERN_SUCCESS) { fprintf(stderr, "status fallito (0x%x)\n", kr); return 1; }
        printf("versione kext   %llu.%llu.%llu\nPOST fatto      %s\nPMC_ENABLE      0x%08llx\nprove eseguite  %llu\nprova in corso  %s\n",
               out[0] >> 16, (out[0] >> 8) & 0xff, out[0] & 0xff, out[1] ? "sì" : "no", out[2], out[3], out[4] ? "sì" : "no");
        if (n == 7) {
            int cnt = 0; for (int i = 0; i < 64; i++) if (out[5] >> i & 1) cnt++;
            printf("firmware        %d caricati (maschera 0x%08llx)\nreset eseguiti  %llu%s\n", cnt, out[5],
                   out[6] & 0x7fffffffull, (out[6] >> 31) & 1 ? "  (GPU NON TORNATA dopo l'ultimo reset)" : "");
        }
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
        snprintf(hdr, sizeof hdr, "# pascalctl 0.15 · test %s · %s# esito chiamata 0x%x · sequenza %llu",
                 kTests[t].name, ctime(&now), kr, seq);
        printf("%s\n", hdr); if (f) fprintf(f, "%s\n", hdr);
        if (kr == KERN_SUCCESS) dumpProps(svc, kTests[t].prefix, kTests[t].bar1 == 5 ? "PS-grch-" : kTests[t].bar1 == 4 ? "PS-golden-" : kTests[t].bar1 == 3 ? "PS-fecs-" : kTests[t].bar1 == 2 ? "PS-acr-" : kTests[t].bar1 ? "PS-cmp-" : NULL, f);
        else fprintf(stderr, "prova non eseguita (0x%x: %s)\n", kr,
                     kr == kIOReturnBusy ? "occupato" : kr == kIOReturnNotReady ? "GPU non pronta" : "errore");
        if (f) { fclose(f); printf("salvato in %s\n", path); }
        return kr == KERN_SUCCESS ? 0 : 1;
    }
    if (!strcmp(argv[1], "fw")) {
        if (argc != 3) usage();
        io_connect_t c = openClient(svc);
        int r = loadFw(c, argv[2]);
        IOServiceClose(c);
        return r;
    }
    if (!strcmp(argv[1], "fw-tutti")) {
        if (argc > 3) usage();
        char *dirs[] = { argc == 3 ? argv[2] : "firmware/nvidia", NULL };
        io_connect_t c = openClient(svc);
        FTS *fts = fts_open(dirs, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
        if (!fts) { fprintf(stderr, "cartella %s non trovata\n", dirs[0]); IOServiceClose(c); return 1; }
        int ok = 0, bad = 0; FTSENT *e;
        while ((e = fts_read(fts))) {
            size_t l = strlen(e->fts_path);
            if (e->fts_info == FTS_F && l > 4 && !strcmp(e->fts_path + l - 4, ".bin")) {
                if (loadFw(c, e->fts_path)) bad++; else ok++;
            }
        }
        fts_close(fts);
        IOServiceClose(c);
        printf("%d caricati, %d rifiutati\n", ok, bad);
        return bad ? 1 : 0;
    }
    if (!strcmp(argv[1], "wpr")) {
        if (argc != 3) usage();
        FILE *f = fopen(argv[2], "rb");
        if (!f) { fprintf(stderr, "%s: impossibile aprire\n", argv[2]); return 1; }
        fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        if (len <= 4096 || len > 0x80000) { fclose(f); fprintf(stderr, "dimensione non valida\n"); return 1; } /* 0.16: tetto 0x80000 per blob col PMU reale k2203 (0x45D00) */
        unsigned char *buf = malloc((size_t)len);
        if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(buf); return 1; }
        fclose(f);
        io_connect_t c = openClient(svc);
        uint64_t out = 0; uint32_t n = 1;
        kern_return_t kr = IOConnectCallMethod(c, 4, NULL, 0, buf, (size_t)len, &out, &n, NULL, NULL);
        IOServiceClose(c); free(buf);
        if (kr == KERN_SUCCESS) { printf("pacchetto WPR caricato (%ld byte)\n", len); dumpProps(svc, "PS-wpr-", NULL, NULL); }
        else fprintf(stderr, "pacchetto RIFIUTATO (0x%x%s)\n", kr,
                     kr == kIOReturnNotPermitted ? ": firme diverse o firmware *_sig non caricati (prima fw-tutti)" : "");
        return kr == KERN_SUCCESS ? 0 : 1;
    }
    if (!strcmp(argv[1], "acr-cfg")) {
        if (argc != 3) usage();
        char *end = NULL; unsigned long v = strtoul(argv[2], &end, 0);
        if (!end || *end || v > 0xfffff) usage();  // 0.29: cap 0xfffff (bit 0x80000 = TEST 98 Ramo B (i)+FIX transcfg(6), kext 0.77.0; 0x40000 = TEST 97 RTOS+BOOTSTRAP_FALCON; 0x20000 = GR-lazy=1 FIX-CMAC; 0x10000 = B-lazy 3-LSF; 0x8000 = Stadio B; 0x4000 = A1)
        io_connect_t c = openClient(svc);
        uint64_t in = v, out = 0; uint32_t n = 1;
        kern_return_t kr = IOConnectCallScalarMethod(c, 5, &in, 1, &out, &n);
        IOServiceClose(c);
        if (kr != KERN_SUCCESS) { fprintf(stderr, "acr-cfg fallito (0x%x)\n", kr); return 1; }
        printf("configurazione ACR = %llu:%s%s%s%s%s%s%s%s%s%s%s%s%s\n", out, out & 1 ? " descrittore-nvgpu" : "", out & 2 ? " blob" : "",
               out & 4 ? " init-FB-0.17" : "",
               out & 8 ? " motori" : "", out & 16 ? " FB" : "", out & 32 ? " LTC" : "", out & 64 ? " WPR-in-cima" : "",
               out & 128 ? " immagine-RAM" : "", out & 256 ? " intr-SEC2" : "", out & 1024 ? " sonda-dma" : "", out & 2048 ? " sonda-gr" : "", out & 4096 ? " gr-ns-stub" : "", out ? "" : " come nouveau");
        return 0;
    }
    // 0.12 (ANALISI_31): sessione di calcolo
    if (!strcmp(argv[1], "cp-apri") || !strcmp(argv[1], "cp-chiudi") || !strcmp(argv[1], "cp-stato")) {
        if (argc != 2) usage();
        int op = !strcmp(argv[1], "cp-apri") ? 6 : !strcmp(argv[1], "cp-chiudi") ? 8 : 9;
        io_connect_t c = openClient(svc);
        uint64_t out[4] = {0}; uint32_t n = op == 6 ? 2 : op == 8 ? 1 : 4;
        kern_return_t kr = IOConnectCallScalarMethod(c, (uint32_t)op, NULL, 0, out, &n);
        IOServiceClose(c);
        static const char *st[] = { "chiusa", "aperta", "bloccata (serve reset)" };
        if (op == 9 && kr == KERN_SUCCESS)
            printf("sessione %s\nlavori riusciti %llu\nlavori inviati  %llu\nreset           %llu\n", st[out[0] > 2 ? 2 : out[0]], out[1], out[2], out[3] & 0x7fffffffull);
        else printf("%s: %s (0x%x)\n", argv[1], kr == KERN_SUCCESS ? "riuscito" : kr == kIOReturnBusy ? "sessione già aperta o occupato" :
                    kr == kIOReturnNotOpen ? "sessione non aperta" : "NON riuscito", kr);
        if (op != 9) dumpProps(svc, op == 6 ? "PS-grch-" : "PS-job-", op == 6 ? "PS-golden-result" : NULL, NULL);
        else dumpProps(svc, "PS-job-", NULL, NULL);
        return kr == KERN_SUCCESS ? 0 : 1;
    }
    if (!strcmp(argv[1], "cp-lancia")) {
        if (argc < 3) usage();
        const char *outPath = NULL; long rep = 1;
        for (int i = 3; i < argc; i += 2) {
            if (i + 1 >= argc) usage();
            if (!strcmp(argv[i], "--uscita")) outPath = argv[i + 1];
            else if (!strcmp(argv[i], "--ripeti")) { rep = strtol(argv[i + 1], NULL, 0); if (rep < 1 || rep > 100000) usage(); }
            else usage();
        }
        FILE *f = fopen(argv[2], "rb");
        if (!f) { fprintf(stderr, "%s: impossibile aprire\n", argv[2]); return 1; }
        fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        if (len < 160 || len > 0x4011080) { fclose(f); fprintf(stderr, "dimensione del lavoro non valida\n"); return 1; }
        unsigned char *buf = malloc((size_t)len);
        if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) { fclose(f); return 1; }
        fclose(f);
        uint32_t olen; memcpy(&olen, buf + 92, 4);
        if (!olen || olen > 0x4000000) { fprintf(stderr, "byte di uscita non validi\n"); return 1; }
        unsigned char *res = malloc(olen), *first = malloc(olen);
        if (!res || !first) return 1;
        io_connect_t c = openClient(svc);
        uint64_t mn = ~0ull, mx = 0, sum = 0; long done = 0; int rc = 0;
        for (long r = 0; r < rep; r++) {
            uint64_t out[4] = {0}; uint32_t n = 4; size_t ol = olen;
            kern_return_t kr = IOConnectCallMethod(c, 7, NULL, 0, buf, (size_t)len, out, &n, res, &ol);
            if (kr != KERN_SUCCESS) {
                fprintf(stderr, "lancio %ld rifiutato (0x%x: %s)\n", r + 1, kr,
                        kr == kIOReturnNotOpen ? "sessione non aperta, usare cp-apri" : kr == kIOReturnNotReady ? "sessione bloccata, usare reset" :
                        kr == kIOReturnNotPermitted ? "SHA-256 del file non corrisponde" : kr == kIOReturnNoResources ? "GPU troppo calda" : kr == kIOReturnBadArgument ? "file o limiti non validi" : "errore");
                rc = 1; break;
            }
            if (out[1]) { fprintf(stderr, "lancio %ld: errore %llu (vedi cp-stato)\n", r + 1, out[1]); rc = 1; break; }
            if (r == 0) memcpy(first, res, olen);
            else if (memcmp(first, res, olen)) { fprintf(stderr, "lancio %ld: uscita diversa dal primo\n", r + 1); rc = 2; break; }
            if (out[0] < mn) mn = out[0];
            if (out[0] > mx) mx = out[0];
            sum += out[0]; done++;
        }
        IOServiceClose(c);
        if (done) printf("lanci riusciti %ld su %ld, uscite uguali; GPU ns: min %llu, media %llu, max %llu\n", done, rep, mn, sum / (uint64_t)done, mx);
        dumpProps(svc, "PS-job-", NULL, NULL);
        if (done && outPath) {
            FILE *o = fopen(outPath, "wbx");                 // mai sovrascrivere
            if (!o || fwrite(first, 1, olen, o) != olen) { fprintf(stderr, "impossibile scrivere %s (esiste già?)\n", outPath); rc = rc ? rc : 1; }
            if (o) { fclose(o); if (!rc) printf("uscita salvata in %s (%u byte)\n", outPath, olen); }
        }
        return rc;
    }
    if (!strcmp(argv[1], "reset")) {
        if (argc != 2 && !(argc == 4 && !strcmp(argv[2], "--salva"))) usage();
        FILE *f = NULL; char path[1024] = "";
        if (argc == 4 && !(f = openSave(argv[3], "reset", path, sizeof path))) {
            fprintf(stderr, "impossibile creare il file in %s\n", argv[3]); return 1;
        }
        io_connect_t c = openClient(svc);
        uint64_t cnt = 0; uint32_t n = 1;
        time_t now = time(NULL);
        kern_return_t kr = IOConnectCallScalarMethod(c, 3, NULL, 0, &cnt, &n);
        IOServiceClose(c);
        char hdr[256];
        snprintf(hdr, sizeof hdr, "# pascalctl 0.15 · reset · %s# esito chiamata 0x%x · reset n. %llu",
                 ctime(&now), kr, cnt & 0x7fffffffull);
        printf("%s\n", hdr); if (f) fprintf(f, "%s\n", hdr);
        dumpProps(svc, "PS-reset-", NULL, f);
        if (f) { fclose(f); printf("salvato in %s\n", path); }
        return kr == KERN_SUCCESS ? 0 : 1;
    }
    // 0.17 (sonda MMIO, ANALISI stato-secure PMU): lettura grezza di registri BAR0 (selettore 10 del kext, SOLA
    // LETTURA, solo zone ammesse dal kext). Stampa "offset = valore". Nessuna scrittura sulla GPU.
    //   sudo pascalctl reg-leggi <off_hex> <parole 1..1024>
    if (!strcmp(argv[1], "reg-leggi")) {
        if (argc != 4) usage();
        char *e1 = NULL, *e2 = NULL;
        unsigned long off = strtoul(argv[2], &e1, 0);
        unsigned long nn  = strtoul(argv[3], &e2, 0);
        if (!e1 || *e1 || !e2 || *e2 || (off & 3) || nn == 0 || nn > 1024) usage();
        io_connect_t c = openClient(svc);
        uint64_t sin[2] = { (uint64_t)off, (uint64_t)nn };
        uint64_t sout = 0; uint32_t son = 1;
        uint32_t *regs = calloc(nn, sizeof *regs);
        if (!regs) { IOServiceClose(c); fprintf(stderr, "memoria\n"); return 1; }
        size_t sol = 4 * (size_t)nn;
        kern_return_t kr = IOConnectCallMethod(c, 10, sin, 2, NULL, 0, &sout, &son, regs, &sol);
        IOServiceClose(c);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "reg-leggi fallito (0x%x%s)\n", kr,
                    kr == kIOReturnNotPermitted ? ": offset fuori dalle zone ammesse (sola lettura)" :
                    kr == kIOReturnBusy ? ": GPU occupata (reset/lavoro in corso)" :
                    kr == kIOReturnNotAttached ? ": GPU non collegata" : "");
            free(regs); return 1;
        }
        for (unsigned long i = 0; i < nn; i++)
            printf("0x%06lx = 0x%08x\n", off + 4 * i, regs[i]);
        free(regs);
        return 0;
    }
    // 0.19 (TEST_74, write GPCPLL autorizzato): scrittura MIRATA di UN registro (selettore 11 del kext) con readback.
    //   Il kext applica una ALLOW-LIST rigida (solo 0x137044 e 0x137024): ogni altro offset torna "non permesso".
    //   Stampa "offset <= valore (readback 0x...)". Usare SOLO col piano Linux sera-46, utente presente.
    //   sudo pascalctl reg-scrivi <off_hex> <val_hex>
    if (!strcmp(argv[1], "reg-scrivi")) {
        if (argc != 4) usage();
        char *e1 = NULL, *e2 = NULL;
        unsigned long off = strtoul(argv[2], &e1, 0);
        unsigned long val = strtoul(argv[3], &e2, 0);
        if (!e1 || *e1 || !e2 || *e2 || (off & 3) || off > 0xffffffffUL || val > 0xffffffffUL) usage();
        io_connect_t c = openClient(svc);
        uint64_t sin[2] = { (uint64_t)off, (uint64_t)val };
        uint64_t sout = 0; uint32_t son = 1;
        kern_return_t kr = IOConnectCallScalarMethod(c, 11, sin, 2, &sout, &son);
        IOServiceClose(c);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "reg-scrivi fallito (0x%x%s)\n", kr,
                    kr == kIOReturnNotPermitted ? ": offset fuori dalla allow-list di scrittura" :
                    kr == kIOReturnBusy ? ": GPU occupata (reset/lavoro in corso)" :
                    kr == kIOReturnNotAttached ? ": GPU non collegata" : "");
            return 1;
        }
        printf("0x%06lx <= 0x%08lx (readback 0x%08llx)%s\n", off, val, (unsigned long long)sout,
               (uint32_t)sout == (uint32_t)val ? "  [PRESA]" : "  [SCARTATO/diverso]");
        return 0;
    }
    // 0.20 (TEST_81, Linux sera-63): lettura I2C 16-bit (selettore 12 del kext 0.42.0), bit-bang gf119. GPU idle.
    //   sudo pascalctl i2c-rd16 <busreg_hex> <addr7_hex> <reg_hex>
    if (!strcmp(argv[1], "i2c-rd16")) {
        if (argc != 5) usage();
        char *e1 = NULL, *e2 = NULL, *e3 = NULL;
        unsigned long bus  = strtoul(argv[2], &e1, 0);
        unsigned long addr = strtoul(argv[3], &e2, 0);
        unsigned long reg  = strtoul(argv[4], &e3, 0);
        if (!e1 || *e1 || !e2 || *e2 || !e3 || *e3 || addr > 0x7f || reg > 0xff) usage();
        io_connect_t c = openClient(svc);
        uint64_t sin[3] = { (uint64_t)bus, (uint64_t)addr, (uint64_t)reg };
        uint64_t sout = 0; uint32_t son = 1;
        kern_return_t kr = IOConnectCallScalarMethod(c, 12, sin, 3, &sout, &son);
        IOServiceClose(c);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "i2c-rd16 fallito (0x%x%s)\n", kr,
                    kr == kIOReturnNotPermitted ? ": busreg fuori dalla zona I2C (serve 0x00d014+drive*0x20, drive 0..7)" :
                    kr == kIOReturnBusy ? ": GPU occupata o sessione compute aperta (serve idle)" :
                    kr == kIOReturnNotAttached ? ": GPU non collegata" : "");
            return 1;
        }
        if ((uint32_t)sout == 0xffffffffu)
            printf("bus 0x%05lx addr 0x%02lx reg 0x%02lx = NACK/timeout (niente risposta)\n", bus, addr, reg);
        else
            printf("bus 0x%05lx addr 0x%02lx reg 0x%02lx = 0x%04llx\n", bus, addr, reg, (unsigned long long)(sout & 0xffff));
        return 0;
    }
    // 0.20 (TEST_81): scansione INA3221. Per ogni drive 0..7 (busreg 0x00d014+drive*0x20) x addr 0x40..0x43 legge
    //   mfr-id(0xFE) e die-id(0xFF). Firma TI: mfr=0x5449, die=0x3220. Nessun write al clock. GPU idle.
    //   sudo pascalctl i2c-scan
    if (!strcmp(argv[1], "i2c-scan")) {
        if (argc != 2) usage();
        io_connect_t c = openClient(svc);
        int found = 0;
        printf("drive  busreg    addr   mfr(0xFE)  die(0xFF)  esito\n");
        for (int drive = 0; drive <= 7; drive++) {
            unsigned long bus = 0x00d014UL + (unsigned long)drive * 0x20UL;
            for (unsigned long addr = 0x40; addr <= 0x43; addr++) {
                uint64_t mfr = 0xffffffffULL, die = 0xffffffffULL; uint32_t son;
                uint64_t s1[3] = { bus, addr, 0xFE }; son = 1;
                kern_return_t k1 = IOConnectCallScalarMethod(c, 12, s1, 3, &mfr, &son);
                uint64_t s2[3] = { bus, addr, 0xFF }; son = 1;
                kern_return_t k2 = IOConnectCallScalarMethod(c, 12, s2, 3, &die, &son);
                if (k1 != KERN_SUCCESS || k2 != KERN_SUCCESS) {
                    fprintf(stderr, "i2c-scan: chiamata fallita (0x%x / 0x%x)%s\n", k1, k2,
                            (k1 == kIOReturnBusy || k2 == kIOReturnBusy) ? ": GPU occupata o sessione compute aperta (serve idle)" :
                            (k1 == kIOReturnNotPermitted || k2 == kIOReturnNotPermitted) ? ": busreg fuori zona (kext 0.42.0?)" : "");
                    IOServiceClose(c); return 1;
                }
                char ms[12], ds[12];
                if ((uint32_t)mfr == 0xffffffffu) snprintf(ms, sizeof ms, "  nack "); else snprintf(ms, sizeof ms, "0x%04x ", (uint32_t)(mfr & 0xffff));
                if ((uint32_t)die == 0xffffffffu) snprintf(ds, sizeof ds, "  nack "); else snprintf(ds, sizeof ds, "0x%04x ", (uint32_t)(die & 0xffff));
                int hit = ((uint32_t)mfr == 0x5449u && (uint32_t)die == 0x3220u);
                const char *es = hit ? "<<< INA3221 TROVATO" :
                                 ((uint32_t)mfr != 0xffffffffu || (uint32_t)die != 0xffffffffu) ? "(risponde, non INA3221)" : "-";
                printf("  %d    0x%05lx   0x%02lx   %s    %s    %s\n", drive, bus, addr, ms, ds, es);
                if (hit) found++;
            }
        }
        IOServiceClose(c);
        printf("\n");
        if (found)
            printf("=> INA3221 PRESENTE su %d indirizzo/i. Prossimo: lettura dei 3 canali (TEST_81b).\n", found);
        else
            printf("=> NESSUN INA3221 (nessuna firma TI 0x5449/0x3220 su drive 0..7 x 0x40..0x43): la scheda non ha il sensore (null legittimo).\n");
        return 0;
    }
    usage();
}
