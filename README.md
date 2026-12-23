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
- **Signatures d'émergence** (`conscience.h`, mesure seule, 10 Hz) : auto-prédiction du SNN vs persistance
  (`self_skill`), continuité du trait lent (`continuity`), initiative silence→activité sans changement
  d'entrée, curiosité sélective des canaux, calibration métacognitive, test du miroir (prédiction propre vs
  permutée) ; commandes `>orb.conscience`, `>orb.conscience.reset`, journal `conscience: ...`.
- **Sécurité** : API locale **coupée par défaut** (`s_api = false`, opt-in `>api.on`/`bleu.api`),
  notes avec verrou + compactage + recherche `md.find`.
- **Audio** : chaîne fixe HPF 700 Hz, compresseur −30 dBFS 4:1, makeup +20 dB, limiteur −1 dBFS
  (volume utilisateur inchangé), `spk.dsp`, `spk.stats`.

## Binaire
- `firmware-bin/muse-gadget.bin` — SHA‑256 `fab485217d2f0a23be41fea13e0bb1a3e9db8aa451a1d9336d7d607c2b9c564e`
  (2 691 072 o), build `MUSE_WAKEWORD=1 tools/muse/board.sh build s3` — **non flashé** (validation utilisateur requise).
- Voir `firmware-bin/SHA256SUMS`. Photos et captures d'origine : `photos/` (assets, evidence, firmware).

## Photos
Dossier [`photos/`](photos/) :
- **Concept** : [`photos/assets/orbe-concept.webp`](photos/assets/orbe-concept.webp), [`photos/assets/orbe-iphone-capture.webp`](photos/assets/orbe-iphone-capture.webp), schémas `photos/assets/genesis-*.svg`
- **Écran / preuves** : [`photos/evidence/orbe-face-details-1280.png`](photos/evidence/orbe-face-details-1280.png), [`orbe-face-details-390.png`](photos/evidence/orbe-face-details-390.png), [`orbe-recrutement-20261214.png`](photos/evidence/orbe-recrutement-20261214.png), [`pulse-visible.png`](photos/evidence/pulse-visible.png)
- **Firmware** : [`photos/firmware/orbe-pulse.png`](photos/firmware/orbe-pulse.png)

![Orbe concept](photos/assets/orbe-concept.webp)

![Capture iPhone](photos/assets/orbe-iphone-capture.webp)

![Détails des faces — 1280](photos/evidence/orbe-face-details-1280.png)

![Détails des faces — 390](photos/evidence/orbe-face-details-390.png)

![Recrutement](photos/evidence/orbe-recrutement-20261214.png)

![Pulse visible](photos/evidence/pulse-visible.png)

![Orbe pulse (firmware)](photos/firmware/orbe-pulse.png)

![Architecture genesis](photos/assets/genesis-architecture.svg)

![Cycle genesis](photos/assets/genesis-cycle.svg)

![Modulaire genesis](photos/assets/genesis-modular.svg)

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
