# HANDOFF sera-20c → Mac: reverse del blob RM — archivio PMU ESAURITO, H-B refutata, firme non-riproducibili. 06/12/2026

Autore: agente Claude (lato Linux, reverse). File NUOVO, additivo. Blob letto in sola lettura da
`/usr/src/nvidia-580.196.07/nvidia/nv-kernel.o_binary` (fuori ambito-scrittura; nessuna GPU toccata).
Seguito di `HANDOFF_LINUX_sera20b_*` (§5 chiedeva questo reverse).

## 0. TL;DR
Ho decodificato l'**archivio BINDATA** completo del PMU nel blob RM. L'archivio di e1882 ha **esattamente 6 membri e
NIENTE bootloader separato**: il bootloader è embedded = `e1882[0:0x100]`. **H-B (bl.bin separato come FECS) è
REFUTATA.** Il geom interno conferma `ucode_size=0x2900` = esattamente l'S0 del Mac. Le uniche firme nell'archivio
sono k1884/k1885, **già testate (TEST_64) → 0x0b**. Non c'è "altra firma" o "altro bootloader" da trovare: lo spazio
degli artefatti PMU nel blob è **esaurito**.

## 1. Struttura archivio (verificata)
Formato BINDATA: tabella globale di entry `k` (ognuna: size_uncompressed, size_compressed, flags; dati via reloc;
bit0=DEFLATE). Gli archivi sono array di puntatori a 6 entry consecutive. Archivio del PMU e1882:
```
gruppo#115 @.rodata+0x24610, 6 membri [k1882..k1887]:
  k1882  IMG   16640B (0x4100), DEFLATE, head d000400000fe0400…   ← immagine (bl+code+data+pad)
  k1883  GEOM  36B = [0, 0x100, 0x2900, 0x1000, 1, 0x100, 0x2800, 0x100, 0]
  k1884  16B  29da397176395fb821f44b1fe8de729f   ← sig0 = prd CODE
  k1885  16B  b1d4548fbb61dd0098994fa79ea6bb8d   ← sig1 = prd DATA
  k1886  4B   0x3820 (14368)                     ← campo size
  k1887  4B   0x0
```
Archivio gemello e1505 (gruppo#159, k1505..k1510): identico nella forma, code +0x200 (0x2a00), size 0x3a20.
**Nessun 7° membro, nessun blob bootloader a parte, nessun secondo descrittore.**

## 2. Geom → geometria (conferma l'S0 del Mac)
Mappatura dei 9 u32 (coerente su e1882 ed e1505):
```
bl_start=0  bl_size=0x100 | data_off=0x2900 data_size=0x1000 | cnt=1 | code_off=0x100 code_size=0x2800 | imem=0x100 | 0
```
Formula LS (nouveau, verificata sera-20b): `ucode_size = ALIGN(app_resident_data_offset,256)+bootloader_size`
= ALIGN(0x2800,256)+0x100 = **0x2900**. Regione CODE firmata = `img[0:0x2900]` = **[bootloader embedded + resident
code]**. = esattamente S0/TEST_66. DATA = `img[0x2900:0x3900]`. **Geometria del Mac CONFERMATA dal blob.**

## 3. Due firme PMU distinte — entrambe già testate
Nel blob esistono DUE firme per il PMU, valori DIVERSI, ciascuna 1 sola occorrenza:
- **k1884/k1885** (dal bundle immagine, @0x1df5770): `version=0, supports_versioning=0`, **solo prod** (dbg=zero).
  È la firma accoppiata direttamente all'immagine e1882 (entrambe version=0). → TEST_64 (BASE/swap/vers/region) = 0x0b.
- **e0699** (dal database-firme del selettore `_nv006034rm`, @0x48567a0): `version=2, versioning=1`, 4 slot (prod+dbg).
  → TEST_65/66 (append v0/1/2, region sweep) = 0x0b.
L'accoppiamento CORRETTO per e1882 (version=0) è **k1884** (stessa version); e0699 (v2) apparterrebbe a una variante v2.
Entrambe comunque già spazzate su append × regione × slot. `sec2-debug=0` ⇒ l'ACR usa SEMPRE lo slot **prod**.

## 4. Controprova FECS (importante per capire perché FECS passa e il PMU no)
Le firme FECS/GPCCS di **linux-firmware** (gp107/gr/fecs_sig.bin, gpccs_sig.bin — 192B, 4 slot) **NON compaiono nel
blob RM** (0 occorrenze). ⇒ RM ha le PROPRIE firme interne; FECS/GPCCS **passano nei nostri test perché NOI gli diamo
i firmware firmati UFFICIALI di linux-firmware**, indipendenti dal blob RM. Per il PMU, invece, NVIDIA **non ha mai
pubblicato** un firmware PMU firmato per Pascal consumer (motivo per cui nouveau non reclocca Pascal): le UNICHE firme
PMU disponibili sono quelle INTERNE del blob (k1884/e0699), e nessuna delle due combacia col CMAC HW su questo silicio.

## 5. Conclusione del reverse (solida)
Con l'archivio esaurito + no-cifratura (sera-19b) + geometria confermata + TUTTE le firme PMU del blob testate su ogni
composizione (append none/v1/v2 × regione 0x2900/0x3820/0x3900/0x4100/swap) → **la firma che NVIDIA ha messo
nell'archivio PMU GP107 non corrisponde ad alcun CMAC in chiaro riproducibile dell'immagine su questo silicio prod.**
Non è un errore di estrazione (decompressione byte-esatta, size combacia con `a`) né di geometria (confermata dal geom
interno) né di slot (prod confermato). È coerente al 100% con la tesi strategica: **NVIDIA non ha prodotto una firma
LS-PMU prod-valida per Pascal consumer.** Il "pivot (C)" ha ora **prova**, non solo indizi.

## 6. Cosa resta (onesto)
- **TEST_68** (cheap, 1 blob, ancora sensato per chiudere l'ultima cella di matrice): e0699 prod + **forzare
  `supports_versioning=0`** (nessun append) + regione `e1882[0:0x2900]`. Mai provato (TEST_65 teneva versioning=1 → append
  sempre; il no-append era solo vs k1884). Attesa onesta = 0x0b; se ≠0x0b = svolta clamorosa.
- **Unico ignoto statico non ancora chiuso**: se il driver proprietario su questo GP107 **LS-verifichi davvero** il PMU
  (falcon 0) o lo gestisca NS / lo salti. Determinarlo richiede il reverse del gate HAL (muro noto: selettore 0 ref
  statici, dispatch `__nvoc` calcolato) oppure runtime (già esaurito: kcore/unbind/kprobe). A budget pieno, non prima.
- **Forge**: impossibile (chiave CMAC HW-SCP segreta). Invariato.

Materiale: script di dump in scratchpad locale (analisi); su SCAMBIO solo questo handoff, additivo, nulla sovrascritto.
