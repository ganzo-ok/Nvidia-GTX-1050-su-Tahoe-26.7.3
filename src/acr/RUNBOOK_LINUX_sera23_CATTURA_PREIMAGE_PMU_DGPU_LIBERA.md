# RUNBOOK sera-23 → cattura del preimage PMU di RM, a dGPU LIBERA da Xorg. 06/12/2026

Autore: agente Claude (lato Linux). File NUOVO, additivo. Obiettivo: catturare in sysmem i **byte esatti**
che l'RM NVIDIA assembla per la regione CODE del PMU (il preimage del doppio-CMAC) e/o l'immagine PMU in RAM,
per diffarli contro i nostri artefatti e scoprire perché il Mac dà 0x0b mentre RM (stesso silicio, stessa chiave)
passa. **Idea**: metterci nelle stesse condizioni della scheda del Mac (dGPU che accendiamo/spegniamo a comando,
libera da Xorg) MA con l'RM vero che fa passare verify() → ogni bootstrap a freddo produce in RAM il ground-truth.

## 0. Perché è possibile ora (e non prima)
- PRIME = **on-demand**: il display lo fa la Intel HD630; la dGPU 1050 è solo offload. Finora `active` solo perché
  Xorg la tiene aperta → niente runtime-suspend, niente reset, niente unbind sicuri (Xorg mappa /dev/nvidia*).
- Se boot-iamo UNA volta SENZA caricare nvidia, Xorg parte su Intel e **non** aggancia la dGPU → /dev/nvidia* liberi
  → possiamo `modprobe nvidia` a mano + `nvidia-smi` = **bootstrap ACR a freddo**, ripetibile con reload, mentre
  scansioniamo la RAM. `NVreg_PreserveVideoMemoryAllocations=1` riguarda suspend/resume, NON un load a freddo: il
  primo attach dopo modprobe fa il bootstrap completo. ✔

## 1. SOLO LETTURA / sicurezza
- Scanner = `scratchpad/cattura_wpr_pmu.py`: SOLA LETTURA di `/proc/kcore`. Nessuna scrittura, nessun MMIO, nessun
  unbind. `modprobe`/`nvidia-smi`/`modprobe -r` toccano solo la dGPU libera (non il display, che resta su Intel).
- Nessun file di sistema modificato in modo permanente SE si usa il metodo kexec (consigliato). Col metodo GRUB,
  si modifica SOLO `/etc/default/grub` (+ `update-grub` rigenera `/boot/grub/grub.cfg`) e si **REVERTA** a fine
  lavoro. **Nessun tocco a EFI/OpenCore**, né al boot dell'altro OS. Ambito = solo Ubuntu-in-esecuzione + SCAMBIO.

## 2. Boot one-time con dGPU libera — DUE metodi
Parametro da passare al kernel: `modprobe.blacklist=nvidia,nvidia_drm,nvidia_modeset,nvidia_uvm`

### Metodo K — kexec (zero modifiche su disco, consigliato per chi non vuole toccare il boot)
```bash
sudo kexec -l /boot/vmlinuz-$(uname -r) --initrd=/boot/initrd.img-$(uname -r) \
  --command-line="root=PARTUUID=91847e6f-c946-49a4-aedf-cd2148d25a96 ro quiet splash modprobe.blacklist=nvidia,nvidia_drm,nvidia_modeset,nvidia_uvm"
sudo systemctl kexec    # oppure: sudo kexec -e
```
Riparte subito nel nuovo kernel col parametro, saltando GRUB. Nessun file toccato. Se si pianta → power-off fisico
e riparte l'Ubuntu normale (nulla è cambiato).

### Metodo G — GRUB default (nessuna interazione al boot; serve editare /etc/default/grub)
1. Aggiungere il parametro a `GRUB_CMDLINE_LINUX_DEFAULT` in `/etc/default/grub`, poi `sudo update-grub`.
2. Reboot NORMALE (nessun menu da scegliere). nvidia non si carica.
3. A fine lavoro: togliere il parametro, `sudo update-grub`, reboot → tutto come prima.

## 3. Verifica post-boot (dGPU libera)
```bash
lsmod | grep -i nvidia            # atteso: VUOTO
ls /dev/nvidia* 2>/dev/null       # atteso: assenti
cat /sys/bus/pci/devices/0000:01:00.0/power/runtime_status   # (se nvidia assente, gestito da pci bus)
```

## 4. Cattura
```bash
IMG="/media/stefano/SCAMBIO/Driver Nvidia GTX 1050 MacOS/AMBIENTE_LINUX/strada_b/pmu_reali/e1882_img_16640.bin"
OUT=/tmp/claude-1000/s/762387298091/scratchpad/catture
# (opz.) scanner in loop in background PRIMA del bootstrap, per cogliere il buffer transitorio:
#   while true; do sudo python3 -I scratchpad/cattura_wpr_pmu.py "$IMG" "$OUT"; done &
sudo modprobe nvidia nvidia_modeset nvidia_uvm        # load a freddo
sudo nvidia-smi                                        # innesca bootstrap ACR del PMU (LS)
sudo python3 -I /tmp/claude-1000/s/762387298091/scratchpad/cattura_wpr_pmu.py "$IMG" "$OUT"
# per ripetere un bootstrap a freddo pulito:
sudo modprobe -r nvidia_uvm nvidia_modeset nvidia_drm nvidia 2>/dev/null; sudo modprobe nvidia; sudo nvidia-smi
```
Lo scanner cerca l'ancora della testa codice e1882 (img+0x100), salva finestre attorno a ogni hit, diffa
l'immagine candidata contro il nostro `e1882_img_16640.bin` e segnala k1884/k1885/kdfSalt in finestra (= LSB/desc
assemblato). Esiti utili: (a) immagine RM in RAM **diversa** dalla nostra → trovato il preimage giusto; (b) trovato
un buffer con desc+immagine+firma contiguo → è il WPR-staging, da diffare byte-per-byte col nostro wpr_blob.

## 5. Cleanup (OBBLIGATORIO a fine lavoro)
- Metodo K: niente (nessun file toccato) → basta un reboot normale.
- Metodo G: rimuovere il parametro da `/etc/default/grub`, `sudo update-grub`, reboot.
- `modprobe -r` dei moduli nvidia caricati a mano se si vuole lasciare la dGPU spenta; oppure reboot normale che
  ripristina lo stato on-demand abituale.

## 6. Ancore (per riferimento)
- codice e1882 @0x100: `f430fc3d94f902fe4f0190ff0720f97e4a1300b3a0000a7ea62400f8027e1802`
- bootloader @0x000: `d000400000fe0400bda47e10…` · k1884(CODE)=`29da3971…729f` · k1885(DATA)=`b1d4548f…bb8d`
- kdfSalt=`b6c231e9…8062` · 8 firme selettore DB @0x4856550+i*0xc0 (prd0: 2b9f2071/171f3bb2/dd0655b5/b5225ad3/99b63bf2/72265cbc/…)
