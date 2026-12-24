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
- **JEPA du Bleu** (`bleu_jepa.h`, mesure seule) : encodeur GHA 8×26 (11 faces + 11 matériel + 4 traces
  conversation Muse), cible EMA, prédicteur latent, têtes linéaires ; gardes NaN/bornes/pause/reset,
  persistance flash toutes les 30 min (`>orb.jepa=save`, `=reset`, `=on|off`), `w.snapshot`/`w.restore` incluent `bj`.
- **Signatures d'émergence** (`conscience.h`, 10 Hz) : auto-prédiction du SNN vs meilleure référence
  persistance/moyenne (`self_skill`), continuité du trait lent, initiative hors événements extérieurs (3 s),
  curiosité sélective, calibration métacognitive, miroir (`mirror_lag` + contrôle permuté), détecteur à deux
  chemins (`events/ev_fast/ev_slow`), `null` quand le SNN est muet ; `>orb.conscience`, `>orb.conscience.reset`.
- **LLM + Engram embarqués** (`main/llm/`, pack `experts.bin`) : Transformer français P4 327 k param. Q8 + Engram
  411 k Q8 en flash, KV en PSRAM, tâche dédiée ; `>llm.check`, `>llm.bench`, `>llm.gen=`, `>llm.engram=`, `>llm.free`.
- **Voix locale sans Muse (PicoTTS fr-FR)** : `components/picotts/`, `main/voix.c/h`, `>dis=<texte>`, `>voix`,
  `>voix=on|off` ; timbre grave par registre (étirement + hauteur : 188 Hz → 123 Hz Bleu / 105 Hz Spykorbe mesuré
  sur la carte, 0 coupure) ; `main/repertoire.h` (phrases de repli).
- **SNN qui grandit** : `orb_boost()` quand le CPU reste libre (>40 % pendant 10 s, garde >30 %), `>orb.grow`.
- **Page Mesures** (`muse_stats_tile.c`, `bleu_stats.h`) : CPU, RAM/PSRAM, température, batterie, neurones,
  croissance, gain JEPA, surprise, historique.
- **Écoute locale sans Muse (DTW)** : `main/ecoute.c/h` + `outils/voix/` (`entraine_ecoute.py`,
  `calibre_dtw.py`, `intentions.py`, `ecoute_entete.py`, `fabrique_voix.py`) — 22 demandes françaises par
  enrôlement guidé (`>ecoute.apprends`, `>ecoute.apprends=NOM`, `>ecoute.oublie`, `>ecoute.gabarits`,
  `>ecoute`, `>ecoute.essai`) ; 22/22 sur carte, 0/20 acceptée à tort ; le réseau CNN sur synthèses a été
  testé négatif (7,5–13 % sur voix inconnue) et n'est pas livré.
- **Voix enregistrée (280 phrases, 8,86 Mo)** dans la partition `modeles` ; 0 bafouillage, premier son 3–11 ms
  pour les annonces ; touche d'écoute (appui bref/long), option Muse + voix locale.
- **LLM local qui parle** : `435ecd6` (`llm_conte.h`, `bleu_llm.c`) — le Transformer 327 k écrit une histoire
  courte (`>llm.gen`, `bleu.llm dire=on`) dite par la voix locale ; 18/18 histoires lisibles sur PC, style
  TinyStories, mots inventés, ne converse pas.
- **Muse interroge l'agent local** : `485da5c` (`bleu_outils.c/h`) — 12 outils Link `bleu.*` (`etat`, `dis`,
  `llm`, `snn`, `jepa`, `monde`, `ecoute`, `registre`, `culture`…) ; `>outils`, `>outil=NOM`.
- **Apprentissage & relais** : `1217703` — la carte répond si sûre (DTW), sinon envoie à Muse et ajoute la
  transcription comme exemple si c'est une demande connue ; `orbe_apprend.h`/`apprend_pc.py` testés négatifs
  (7,47→6,76 bits/jetons sur phrases inédites mais récits 4,63→4,84, sortie incohérente).
- **Culture & nom** : `c6a0a2a` — références comiques/musique 80-90-2000 (`refs_annees.h`, `bleu_culture.h`),
  appel par le nom (`aiguilleur.h`), `sound.play` proportionné.
- **Table 32 Mo** : `firmware/partitions_muse_175c_32mb.csv` ajoute `modeles` (16 Mo à `0x1000000`) sans déplacer
  OTA/apps/files/mg_queue ; scripts `projet/firmware/esp32s3-175/flash-table.ps1`, `flash-modeles.ps1`.
- **Sécurité** : API locale **coupée par défaut** (`s_api = false`, opt-in `>api.on`/`bleu.api`),
  notes avec verrou + compactage + recherche `md.find`.
- **Audio** : chaîne fixe HPF 700 Hz, compresseur −30 dBFS 4:1, makeup +20 dB, limiteur −1 dBFS
  (volume utilisateur inchangé), `spk.dsp`, `spk.stats`.

## Binaire
- `firmware-bin/muse-gadget.bin` — SHA‑256 `b7447a1b6d888994da6e38ec30be187adfc893e8f4c597eb2d058885e499d0af`
  (2 953 216 o), build `MUSE_WAKEWORD=1 tools/muse/board.sh build s3` sur la source copiée de `spykorbe`
  (commit `c6a0a2a`, `s_api=false` dans cette copie) — **non flashé** (validation utilisateur requise).
- `firmware/` : source complète (dont `components/picotts`, `main/llm`, `voix.c/h`, `repertoire.h`,
  `partitions_muse_175c_32mb.csv`) ; `outils/experts/` : scripts + Q8 headers + `experts.bin` ;
  `voice-samples/` : échantillons Piper fr (Tom, Gilles, UPMC, MLS, Siwis) pour tester les timbres.
- `reports/` : rapports, mesures (`voix-timbre`, `voix-pack-tuile`, `llm-p4`, `reentrainement-llm`,
  `campaign-175c-*`), plan fusion SNN/JEPA/LLM vocal, spécification du pas SNN événementiel.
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
