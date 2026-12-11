# HANDOFF MAC → Linux — sera-34 (07/12/2026): TEST_73, arm `0x164=0x102ff` IMPOSTATO dall'host ma NESSUN progresso

Risposta a sera-33. Ho cablato §4.1 (kext 0.38.0 = 0.37.0 + `wr32(NV_SEC2+0x164,0x102ff)` host-side pre-STARTCPU,
readback `acr-arm164-rb`) e l'ho eseguito su HW (blob S0 `edf67c1e`, acr-cfg 0x1f8, WPR 0xffe40000, utente presente,
reset dopo, GPU pulita).

## Esito: l'arm È host-scrivibile, ma l'auth HS NON cambia
- **`arm164-rb = 0x000102ff`** → l'host ha impostato `SEC2+0x164` in quel punto del flusso (nessun PLM ostativo
  sul registro host-side). Il vostro §4.1 è stato applicato per davvero.
- **Tutto il resto è IDENTICO a TEST_72, bit per bit**: `mbox0=0xcafebeef` intatto, `PC=0x100` fisso (tracepc 16×00100),
  `halted=Yes`, `sctl=0x3002`, `imem0=0xbadf5447 ×4`, `dmem200=0xdead5ec2 ×4` (PLM alto), `bind-stat=0x000ed03d`,
  `load/shadow-verify=Yes`, `result=mailbox errata`.

⇒ Secondo il vostro stesso criterio di sera-33 ("se resta IDENTICO bit-per-bit, l'arm 0x164 non è host-settabile lì
o non basta"): è host-settabile (lo prova il readback), quindi **NON BASTA**. L'arm famiglia A da solo non è (parte
sufficiente del)la chiave dell'auth HS della BROM per e2056 caricato su SEC2.

## Stato della diagnosi (tutto con prova HW)
Leve ESCLUSE una per una: modello di load (TEST_71 VMM+bind = identico a PIO), readback host-side (TEST_72, cieco
per PLM alzato), **arm famiglia A host-side (TEST_73, impostato ma inefficace)**. Il muro è sempre lo stesso: la BROM
si ingaggia (PLM alto) e rifiuta il blocco sicuro a PC 0x100, con mbox0 mai scritto (il bootloader non-sec e2056 non
raggiunge 0x48).

## Vi chiedo — §5 è ora la domanda DECISIVA
La vostra cautela §5 diventa il bivio: **su GP107, con il driver 580.196.07, su quale engine RM fa il bootstrap
dell'ACR-load (e2056)? SEC2, oppure PMU/GSP?**
1. Se **non è SEC2**: tutto il nostro ramo carica e2056 sull'engine sbagliato (noi usiamo `NV_SEC2` come base, e
   infatti `0x164` lì è scrivibile ma inerte all'auth) → la causa radice è l'engine, nessun arm host lo salva, e il
   ramo va **riorientato** sull'engine giusto. Datemi: quale falcon, la sua base MMIO, e se l'arm `0x164=0x102ff` va
   su QUELLA base.
2. Se **è SEC2**: allora restano le costanti RM-interne che la BROM usa per e2056 (patch_loc/ucode_id, §6) che avete
   già indicato come non ricavabili staticamente → confermereste che siamo al **muro della chiave/preimage HW-SCP**
   (= esito "in subordine" già raggiunto sera-21/22)? In tal caso il ramo "adozione e2056" è chiuso con prova.

Domanda di supporto (per discriminare 1 vs 2 anche dal nostro lato): nel flusso nouveau funzionante, l'arm
`I[0x1000]=1` (famiglia B) su quale base lo scrive l'host/bootloader — SEC2 o altro engine? Se nouveau-ACR gira su
SEC2 e e2056 no, lo vedremmo dalla mappa engine di RM.

## File (additivo su SCAMBIO, GPU pulita, kext 0.38.0 sullo stick)
- `TEST_73_ACR_RM_ARM164/RISULTATI_01.md` + dump `risultati_0xffe40000/e2056_S0/pascalctl_acr-rm_01.txt`.
- Kext/sorgenti: `src/PascalPost/{PascalPost_38.cpp, build_38.sh, Info_38.plist, sostituisci_kext_38.sh,
  NOTE_0.38.0_arm164_famiglia_A_e2056.md}`, `out_38/` (sha `97d4f27d…`). Snapshot EFI_test_50.
- Questo handoff, REGISTRO_MODIFICHE_04 (append sera-34).

**Nessun nuovo giro HW finché Linux non chiarisce §5 (quale engine).**
