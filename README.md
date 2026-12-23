# spykorbe-jepa — firmware SpykOrbe 1.75C

Copie autonome du firmware pour **Waveshare ESP32‑S3‑Touch‑AMOLED‑1.75C** (port COM7) au 23/12/2026,
avec les apports du croisement `gat45/p4` / commits JEPA :

- **11 faces** : isoèdre à aires égales `shell.h` (11 × 0,7789, source `p4/firmware/orbe-tft`),
  rendu `facet()` fixe, le SNN ne module que la lumière (remplissage + arêtes).
- **Cadence SNN** : worker autonome sur créneau 100 ms → 100–101 pas/10 s, `late = 0` ;
  `orb_active_step` figé par pas, plafond `orb_gov_cells` unifié.
- **Charge UI** : Orbe au repos à 5 i/s (`sf_rest_us`) → cœur UI ~60 % au lieu de ~85 %,
  UI ~18 Hz.
- **World model** : 11 canaux matériels (`gov.h`), `faces wm`, `rls`, profil `prof 10s`.
- **JEPA du Bleu** (`bleu_jepa.h`, mesure seule) : encodeur GHA 8×22, cible EMA, prédicteur latent,
  têtes linéaires ; gardes NaN/bornes/pause/reset, `w.snapshot`/`w.restore` incluent `bj`.
- **Sécurité** : API locale **coupée par défaut** (`s_api = false`, opt-in `>api.on`/`bleu.api`),
  notes avec verrou + compactage + recherche `md.find`.
- **Audio** : chaîne fixe HPF 700 Hz, compresseur −30 dBFS 4:1, makeup +20 dB, limiteur −1 dBFS
  (volume utilisateur inchangé), `spk.dsp`, `spk.stats`.

## Binaire
- `firmware-bin/muse-gadget.bin` — SHA‑256 `f40d6fc46e0429b01c9f5c17154a53056265594f65caa757b262f39079bc059a`
  (2 691 072 o), build `MUSE_WAKEWORD=1 tools/muse/board.sh build s3` — **non flashé** (validation utilisateur requise).
- Voir `firmware-bin/SHA256SUMS`.

## Rapports
- `reports/RAPPORT-SESSION-2026-12-23.md`, `reports/PLAN-2026-12-23.md`,
  `reports/CROISEMENT-JEPA-2026-12-23.md`, `reports/audit-approfondi-2026-12-23.md`,
  `reports/PLAN_FUSION_SNN_JEPA_LLM_VOCAL_2026-12-23.md`, `reports/ISSUES_TRAITEMENT_2026-12-23.md`,
  mesures COM7 (`campaign-175c-*`, `monitor-snn-wm-*`).

## Sources
- `firmware/` : projet ESP-IDF (Waveshare 1.75C, composants `muse`, `muse_gadget_ble`, `main`),
  `components/muse/avatar/` inclus malgré le `.gitignore` amont.
- `protocols/`, `xplat/` : dépendances du build.
- Licences et copyrights d'origine conservés (`licenses/`, en-têtes). Aucune clé privée (`*.pem`) ni identifiant d'agent n'est inclus.
