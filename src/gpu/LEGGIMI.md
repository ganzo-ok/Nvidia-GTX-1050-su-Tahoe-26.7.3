# pascalgpu – libreria di calcolo (rev. 01, 25/11/2026)

Kext PascalPost 0.26.0, avvio da NIVIDIA. Uso personale.

1. `sudo bash src/gpu/gpu_apri.sh` (prepara la GPU e apre la sessione; **non sospendere il Mac** finché è aperta).
2. Programma Python con `sudo /usr/bin/python3`: vedi `pascalgpu.py` (`mappa`, `matmul`, `lancia`).
3. `sudo bash src/gpu/gpu_chiudi.sh`.

`mappa(expr, v0, v1, …)`: espressioni con `+`, `-`, `*`, costanti e `fma`, elemento per elemento, fino a 8 ingressi, float32. `matmul`: prodotto di matrici float32.
Limiti: 64 MiB di dati per lavoro, 10 s; niente divisione, radici, interi, riduzioni; serve root. Non è Metal né OpenCL.
Prove: `prova_cpu_01.py` (simulatore), `prova_gpu_01.py` (GPU, confronto bit a bit).
