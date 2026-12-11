# HANDOFF sera-23 → Mac: cattura preimage PMU a dGPU libera — ESITO. 06/12/2026

Autore: agente Claude (Linux). File NUOVO, additivo. Seguito di `RUNBOOK_LINUX_sera23_*`. Operazioni di SOLA
LETTURA della RAM (/proc/kcore) + load/reload del modulo nvidia sulla dGPU liberata da Xorg. Nessun file di
sistema modificato in modo permanente (vedi §Ripristino). Nessun EFI/OpenCore toccato.

## 0. TL;DR
Liberata la dGPU da Xorg (boot con `install nvidia /bin/true` in modprobe.d; display su Intel on-demand), caricato
nvidia a freddo e **ri-ottenuto il PMU in LS** (`SCTL=0x7021`, ripetibile). Scansionata la RAM alla ricerca
dell'immagine PMU e del preimage firmato. Risultato: **il preimage firmato NON è catturabile dall'host** — sta nel
WPR in VRAM, bloccato alla CPU. In compenso il descrittore LSF che RM assembla è leggibile e **conferma che RM usa
la NOSTRA stessa configurazione** (firma k1884 v0, no-append, ucode_size 0x2900 = TEST_64). Quindi il blocco non è
firma/geometria: è nei byte esatti della regione CODE assemblata nel WPR (inaccessibili) o nella chiave HW.

## 1. Stato HW ottenuto (ripetibile)
A dGPU libera, `modprobe --ignore-install nvidia` + `nvidia-smi` → bootstrap ACR a freddo. Lettura MMIO BAR0:
`CPUCTL=0x60 (running), SCTL=0x7021 (LSMODE=1), DMACTL=1, BOOTVEC=0x5e00` → PMU in Low-Secure, come a driver pieno.
Tenendo `power/control=on` il buffer di lavoro di RM resta vivo >90s (abbastanza per scansionare).

## 2. Cosa c'è in sysmem (kcore, 33 GiB)
- **Firma genuina di RM**: k1884 (CODE) `29da3971…729f` + k1885 (DATA) `b1d4548f…bb8d`, nel modulo `.rodata`
  (`0xffffffffc3f97e10`) e in ~4 copie heap (descrittore LSF). Struttura attorno: `k1885` a −0x10, `k1884` a 0,
  campi **`ucode_size=0x2900`** e **`size=0x3820`** adiacenti. ⇒ **RM provisiona il PMU con la firma BUNDLE k1884
  (version 0), NON con append** — identico a TEST_64.
- **NESSUNA copia pristina** della nostra immagine e1882 (0 su 17 hit dell'ancora codice): le copie trovate sono
  **caricate/rilocate** (divergono ~56% nella regione CODE, in ~577 blocchi sparsi = layout IMEM/fixup), non la
  copia flat firmata.
- **ARTEFATTO di metodo (importante)**: lo scanner Python contiene i byte-pattern come letterali, quindi parte dei
  suoi "hit" sono **auto-match del proprio processo** (finestre piene di stringhe `python3.12`/`struct`/`hashlib`).
  I buffer "transitori" spariti tra run erano il processo scanner che usciva, non staging di RM. Le occorrenze
  genuine si distinguono per la struttura del descrittore LSF (campi 0x2900/0x3820), non per stringhe Python.

## 3. Significato (perché chiude questa via)
Stesso silicio, stessa chiave, **stessa firma (k1884 v0), stessa geometria (ucode_size 0x2900)** → RM fa passare
verify(), noi (Mac) diamo 0x0b con la medesima config (TEST_64). L'unica variabile che resta sono **i byte esatti
della regione CODE come assemblata NEL WPR dall'ACR** — che:
  (a) stanno in FB/WPR, **bloccati alla CPU** (non leggibili da host, confermato: in sysmem solo copie trasformate);
  (b) sono prodotti dall'**ACR** (binario HS). Due ACR corretti con gli stessi input darebbero lo stesso CMAC;
      poiché il Mac diverge, la causa plausibile è una differenza tra **l'ACR del Mac e l'ACR di RM** nel comporre
      la regione firmata (padding/ordine/bootloader), OPPURE i byte immagine nel WPR del Mac ≠ quelli di RM.
Forge resta impossibile (chiave HW). Il preimage pristino non è ricavabile dall'host Linux.

**Prova HW definitiva (lettura registri WPR, SOLA LETTURA BAR0):** i registri MMU-WPR autoritativi del Pascal
(`0x1FA800`–`0x1FA87C`) ritornano **tutti `0xbadf1100`** = PRI error / priv-level violation ⇒ **la CPU non può
leggere neppure la configurazione del WPR** (base/size/ALLOW_READ): è protetta dal Priv-Level-Mask. Il vicinato
`0x100CC0`+ è leggibile e mostra quello che pare un riferimento di regione (`0x100cc8=0x00ff7c00`,
`0x100ccc=0x00ff7d00`, Δ=0x100) + flag (`0x100cd0=3`, `0x100cd4=0x080000c0`, `0x100ce0=0x207`), ma è accademico: la
regione FB del WPR è comunque bloccata dall'MMU alla CPU. ⇒ **leggere il WPR dalla VRAM è impossibile dall'host**;
il "passo rischioso" (PRAMIN/BAR1) fallirebbe (bloccato) → non tentato. Via runtime Linux **esaurita in modo
definitivo**.

## 4. Unico lead residuo (dominio Mac)
Verificare che il Mac usi **esattamente lo stesso binario ACR HS** del driver 580.196.07 (stessa revisione/famiglia
Pascal) e la stessa immagine e1882, poi rifare S0/TEST_64. Se l'ACR del Mac è una revisione diversa, assembla la
regione CODE in modo diverso → CMAC diverso pur con firma/geometria giuste. È l'unica leva che potrebbe spostare lo
0x0b, ed è tutta lato Mac (confronto ACR-vs-ACR).

## 5. Ripristino sistema (fatto / da fare)
Per tornare al funzionamento normale di nvidia:
```bash
sudo rm -f /etc/modprobe.d/zz-nvidia-capture-block.conf
sudo cp /etc/default/grub.bak-sera23 /etc/default/grub && sudo update-grub
sudo reboot
```
Dopo il reboot: nvidia torna a caricarsi all'avvio (PRIME on-demand come prima). Backup `/etc/default/grub.bak-sera23`.
