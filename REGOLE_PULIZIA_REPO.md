# Regole di pulizia repo - PascalPost

**Documento locale - NON committare su GitHub**

---

## Regole per futuri aggiornamenti

### 1. NO file compilati / build outputs
- ❌ `*.kext` compilati
- ❌ Cartelle `out_*/` o `out/`
- ❌ File `*.o`, `*.dylib`, binari
- ✅ Solo sorgenti (`.cpp`, `.h`, `.c`, `.py`, `.sh`, `.plist`)

### 2. NO firmware NVIDIA proprietario
- ❌ Embedding firmware nei build script (`scrubber.bin`, `gr/`, `acr/`, `pmu/`)
- ❌ File `*.bin`, `*.blob`, `*.aml` nel repo
- ✅ Build script richiedono `FW_PATH` esterno (utente lo ottiene da `linux-firmware`)
- ✅ Commento in build script: "ottieni da linux-firmware"

### 3. NO riferimenti a volumi/percorsi locali
- ❌ `SCAMBIO` (nome volume USB locale)
- ❌ Percorsi assoluti `/Users/...`, `/Volumes/...`
- ✅ Usare placeholder: `TARGET_VOLUME`, `FW_PATH`, `SRC`, `OUT`
- ✅ Variabili d'ambiente con default sensati

### 4. NO documenti interni di sviluppo
- ❌ `HANDOFF_*.md`, `START_QUI_*.md`, `RUNBOOK_*.md`
- ❌ `SPEC_*.md`, `STAFFETTA_*.md`, `PIANO_*.md`
- ❌ `REGISTRO_*.md`, `RICHIESTA_*.md`, `RISPOSTA_*.md`
- ❌ `NOTA_*.md`, `DOMANDA_*.md`
- ❌ Log di coordinamento tra agenti/Mac/Linux
- ✅ Solo `docs/ANALISI_*.md` tecniche pubblicabili
- ✅ `README.md`, `CONTRIBUTING.md`, `SECURITY.md`, `LICENSE`

### 5. .gitignore deve coprire
```
*.kext/
out_*/
out/
*.bin
*.blob
*.aml
build/
```

### 6. Prima di ogni push
```bash
cd "progetto github"
git status                    # verificare nulla di inaspettato
git diff --name-only          # controllare file modificati
# Se ci sono file da pulire -> rimuovere prima di commit
git add -A && git commit -m "msg" && git push
```

---

## Checklist pre-push
- [ ] Nessun `*.kext` in `src/`
- [ ] Nessuna cartella `out_*/` o `out/`
- [ ] Nessun firmware `*.bin` embeddato
- [ ] Nessun riferimento `SCAMBIO` o percorsi locali
- [ ] Nessun documento `HANDOFF_*`, `START_QUI_*`, ecc.
- [ ] Build script usano `FW_PATH` esterno
- [ ] `.gitignore` aggiornato se nuovi pattern