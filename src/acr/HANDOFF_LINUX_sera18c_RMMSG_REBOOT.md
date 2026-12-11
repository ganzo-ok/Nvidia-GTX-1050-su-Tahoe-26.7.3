# HANDOFF sera-18c → Linux (sessione POST-REBOOT): leggere il log ACR/LSFM del PMU e pulire.

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 06/12/2026.
Segue `HANDOFF_LINUX_sera18b_SVOLTA_DRIVER_VIVO.md`. **File nuovo, non modifica nulla.**
Ambito Linux: solo SCAMBIO + Ubuntu in esecuzione; mai EFI/boot dell'altro OS, mai chiavetta touchscreen, mai OpenCore.

## 0. Perché questo file esiste
La sessione precedente ha concluso che la **selezione input è esaurita**: via `/proc/kcore` (read-only) ha
confermato che `e0699` (firma) ed `e1882` (immagine) sono **byte-identici a quelli che il driver vivo 580.196.07
seleziona/carica** su QUESTO PC, eppure il blob `out_pmu_gp107_e1882/wpr_blob_01.bin` (sha `9082736f…` =
e1882+geom e1883+firma e0699) era GIÀ stato testato dal Mac in `TEST_59` → **mbox0=0x0b @ PC 0x1336**. Quindi il
nodo NON è quale immagine/firma scegliere. Serve vedere il **percorso** con cui RM bootstrappa il PMU (Metodo 2,
`RmMsg` flow-log).

Il reload a caldo del modulo è **impossibile senza fermare gdm** (Xorg PID tiene `/dev/dri/card0` = nvidia; vietato).
Perciò la via scelta è stata: **conf modprobe + reboot** (nvidia carica al boot con `RmMsg` verboso PRIMA che Xorg
lo prenda → l'init ACR/PMU finisce nel log del kernel).

## 1. Cosa è stato fatto (stato alla consegna)
- Creato **`/etc/modprobe.d/zz-nvidia-rmmsg.conf`** con una sola riga additiva:
  ```
  options nvidia NVreg_RmMsg="acr,lsf,lsfm,pmu,wpr,falcon,bootstrap"
  ```
  (filtro MIRATO, non `":"`, per evitare flood del ring-buffer e rate-limit di journald.)
- Verificato: `nvidia.ko` NON è nell'initramfs → **nessun `update-initramfs`** fatto né necessario; l'area /boot
  NON è stata toccata. Journal **persistente** (`/var/log/journal`). Opzioni nvidia preesistenti intatte
  (`NVreg_PreserveVideoMemoryAllocations=1`, `NVreg_TemporaryFilePath=/var`).
- **Richiesto all'utente il REBOOT.** Questa sessione Claude termina col riavvio: tu (sessione nuova) riprendi da qui.

## 2. COSA FARE ORA (sessione post-reboot)
### 2a. Leggere il log ACR/LSFM/PMU del boot corrente (il dato che cercavamo)
```
journalctl -k -b 0 | grep -iE "NVRM|acr|lsf|lsfm|pmu|wpr|falcon|bootstrap|sec2|RmPmu|GatherWpr" | tee /tmp/acr_rmmsg_boot.log
```
Se vuoto, prova anche `sudo dmesg | grep -iE ...` (stesso pattern). Interessano in particolare righe tipo
`acrGatherWprInformation_*`, `lsfm*`, `RmPmuBootstrapMode`, `RmPmuUcodeProfile/AddrMode`, regioni/versioning,
quale falcon porta LS il PMU, se il percorso è SEC2-ACR LSF.

### 2b. Interpretare (domande aperte a cui il log deve rispondere)
- RM mette davvero il PMU (falconId=0) come LS via **SEC2-ACR LSF**, o per un percorso diverso?
- Che **geometria/versioning** usa (conferma o smentisce CODE=0x2b00 e1505 / 0x2900 e1882, DATA=0x1000, bVers)?
- Compare qualche riga che riveli come RM ottiene/scrive la **firma** per il PMU (selettore, bundle, salt)?

### 2c. PULIZIA OBBLIGATORIA (ripristino stato)
Appena catturato il log, **rimuovere la conf** così il prossimo boot torna normale (non-verboso):
```
sudo rm -f /etc/modprobe.d/zz-nvidia-rmmsg.conf
```
(Non serve reboot immediato per la pulizia: il file verrà ignorato al prossimo load; ma lascialo rimosso.)

### 2d. Aggiornare memoria e, se emerge il percorso, preparare il prossimo passo
Memoria: [[acr-cmac-reverse]] (aggiungere l'esito del flow-log). Se il log mostra un percorso/firma diversi da
quelli che impacchettiamo, il builder `costruisci_wpr_08.py` è pronto a reiniettare; test Mac @0xffe40000.

## 3. Se il log è VUOTO o insufficiente (escalation, SENZA secondo reboot se possibile)
- Verifica che il filtro abbia agganciato: `journalctl -k -b 0 | grep -c NVRM`. Se zero righe NVRM oltre il
  "loading module", il filtro mirato non ha matchato → prossima volta `NVreg_RmMsg=":"` (TUTTO) con journald
  rate-limit disattivato (`RateLimitBurst=0` in `/etc/systemd/journald.conf`), poi reboot.
- In alternativa, passare al **Metodo 3** (kprobe sulla funzione RM che copia la LSB/firma + unbind/rebind PCI,
  già collaudato sicuro in sera18b): cattura i 16B di firma reali, non solo il percorso. Più potente/rischioso.

## 4. Fatti fermi da NON rimettere in discussione
- Forge impossibile (chiave CMAC = segreto HW SCP). Reverse statico del consumatore: 3 muri (vedi sera18b §3).
- VBIOS: CHIUSO, non dumpare (sera18b §3). Su Pascal la firma PMU non è VBIOS-sourced.
- Input confermati = driver vivo (sera18c/kcore) eppure 0x0b → il nodo è il percorso/CMAC, non la scelta input.
- Recupero GPU se un rebind lascia il device staccato:
  `sudo sh -c 'echo 0000:01:00.0 > /sys/bus/pci/drivers/nvidia/bind'`
