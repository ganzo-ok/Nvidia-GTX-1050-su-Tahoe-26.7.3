# pascalgpu – libreria di calcolo (rev. 10, 26/11/2026)

Kext PascalPost **0.29.0**, avvio da NIVIDIA. Uso personale. Sostituisce `LEGGIMI.md` (rev. 01).

1. `sudo bash src/gpu/gpu_apri.sh` (non sospendere il Mac e non chiudere il coperchio finché la sessione è aperta).
2. Programma Python con `sudo /usr/bin/python3`, `import pascalgpu_10 as pg`, `with pg.Gpu() as g: ...`
3. `sudo bash src/gpu/gpu_chiudi.sh`.

| Funzione | Precisione (Test 37–44) |
|---|---|
| `g.mappa(espressione, v0, v1, …)` con `+ - *`, costanti, `pg.fma` | bit per bit |
| `/`, `pg.radice` | identiche a IEEE, casi speciali compresi |
| `pg.minimo`, `pg.massimo`, `pg.assoluto` | bit per bit |
| `pg.exp2`, `pg.log2` | entro 1 ulp dalla libreria del Mac (Test 48) |
| `g.somma`, `g.punto`, `g.massimo_di`, `g.minimo_di` | ordine fisso, ripetibili |
| `g.matmul(A, B, righe, interno, colonne)` con array | bit per bit (ordine k crescente, FMA) |
| `g.carica`, `g.leggi`, `g.libera`, `g.matmul(..., tieni=True)` | matrici che restano nella GPU |
Limiti: 64 MiB di dati, 10 s per lavoro, float32, serve root. Non è Metal né OpenCL. Nelle matrici la GPU è pari o più lenta della CPU nel calcolo; serve a scaricarla.

## Interfaccia C (Test 45)
`#include "pascalgpu_c_02.h"`, collegare `out_07/libpascalgpu.dylib` (compilata da `build_c_03.sh`: `pascalgpu_c_03.c` + `out_04/pg_kernel_03.h`; Test 49), eseguire con sudo dopo `gpu_apri.sh`.
Funzioni: `pg_apri`, `pg_chiudi`, `pg_alloca`, `pg_scrivi`, `pg_leggi`, `pg_libera`, `pg_op` (ADD SUB MUL DIV SQRT FMA MIN MAX ABS EXP2 LOG2 su zone nella GPU), `pg_riduci` (somma, punto, massimo, minimo), `pg_matmul`. Precisione come la libreria Python rev. 10 (Test 45 e 49).
