# spykorbe-jepa â€” firmware SpykOrbe 1.75C

Copie autonome du firmware pour **Waveshare ESP32â€‘S3â€‘Touchâ€‘AMOLEDâ€‘1.75C** (port COM7) au 23/12/2026,
avec les apports du croisement `gat45/p4` / commits JEPA :

- **11 faces** : isoÃ¨dre Ã  aires Ã©gales `shell.h` (11 Ã— 0,7789, source `p4/firmware/orbe-tft`),
  rendu `facet()` fixe, le SNN ne module que la lumiÃ¨re (remplissage + arÃªtes).
- **Cadence SNN** : worker autonome sur crÃ©neau 100 ms â†’ 100â€“101 pas/10 s, `late = 0` ;
  `orb_active_step` figÃ© par pas, plafond `orb_gov_cells` unifiÃ©.
- **Charge UI** : Orbe au repos Ã  5 i/s (`sf_rest_us`) â†’ cÅ“ur UI ~60 % au lieu de ~85 %,
  UI ~18 Hz.
- **World model** : 11 canaux matÃ©riels (`gov.h`), `faces wm`, `rls`, profil `prof 10s`.
- **JEPA du Bleu** (`bleu_jepa.h`, mesure seule) : encodeur GHA 8Ã—26 (11 faces + 11 matÃ©riel + 4 traces
  conversation Muse), cible EMA, prÃ©dicteur latent, tÃªtes linÃ©aires ; gardes NaN/bornes/pause/reset,
  persistance flash toutes les 30 min (`>orb.jepa=save`, `=reset`, `=on|off`), `w.snapshot`/`w.restore` incluent `bj`.
- **Signatures d'Ã©mergence** (`conscience.h`, 10 Hz) : auto-prÃ©diction du SNN vs meilleure rÃ©fÃ©rence
  persistance/moyenne (`self_skill`), continuitÃ© du trait lent, initiative hors Ã©vÃ©nements extÃ©rieurs (3 s),
  curiositÃ© sÃ©lective, calibration mÃ©tacognitive, miroir (`mirror_lag` + contrÃ´le permutÃ©), dÃ©tecteur Ã  deux
  chemins (`events/ev_fast/ev_slow`), `null` quand le SNN est muet ; `>orb.conscience`, `>orb.conscience.reset`.
- **LLM + Engram embarquÃ©s** (`main/llm/`, pack `experts.bin`) : Transformer franÃ§ais P4 327 k param. Q8 + Engram
  411 k Q8 en flash, KV en PSRAM, tÃ¢che dÃ©diÃ©e ; `>llm.check`, `>llm.bench`, `>llm.gen=`, `>llm.engram=`, `>llm.free`.
- **Voix locale sans Muse (PicoTTS fr-FR)** : `components/picotts/`, `main/voix.c/h`, `>dis=<texte>`, `>voix`,
  `>voix=on|off` ; timbre grave par registre (Ã©tirement + hauteur : 188 Hz â†’ 123 Hz Bleu / 105 Hz Spykorbe mesurÃ©
  sur la carte, 0 coupure) ; `main/repertoire.h` (phrases de repli).
- **SNN qui grandit** : `orb_boost()` quand le CPU reste libre (>40 % pendant 10 s, garde >30 %), `>orb.grow`.
- **Page Mesures** (`muse_stats_tile.c`, `bleu_stats.h`) : CPU, RAM/PSRAM, tempÃ©rature, batterie, neurones,
  croissance, gain JEPA, surprise, historique.
- **Ã‰coute locale sans Muse (DTW)** : `main/ecoute.c/h` + `outils/voix/` (`entraine_ecoute.py`,
  `calibre_dtw.py`, `intentions.py`, `ecoute_entete.py`, `fabrique_voix.py`) â€” 22 demandes franÃ§aises par
  enrÃ´lement guidÃ© (`>ecoute.apprends`, `>ecoute.apprends=NOM`, `>ecoute.oublie`, `>ecoute.gabarits`,
  `>ecoute`, `>ecoute.essai`) ; 22/22 sur carte, 0/20 acceptÃ©e Ã  tort ; le rÃ©seau CNN sur synthÃ¨ses a Ã©tÃ©
  testÃ© nÃ©gatif (7,5â€“13 % sur voix inconnue) et n'est pas livrÃ©.
- **Voix enregistrÃ©e (280 phrases, 8,86 Mo)** dans la partition `modeles` ; 0 bafouillage, premier son 3â€“11 ms
  pour les annonces ; touche d'Ã©coute (appui bref/long), option Muse + voix locale.
- **LLM local qui parle** : `435ecd6` (`llm_conte.h`, `bleu_llm.c`) â€” le Transformer 327 k Ã©crit une histoire
  courte (`>llm.gen`, `bleu.llm dire=on`) dite par la voix locale ; 18/18 histoires lisibles sur PC, style
  TinyStories, mots inventÃ©s, ne converse pas.
- **Muse interroge l'agent local** : `485da5c` (`bleu_outils.c/h`) â€” 12 outils Link `bleu.*` (`etat`, `dis`,
  `llm`, `snn`, `jepa`, `monde`, `ecoute`, `registre`, `culture`â€¦) ; `>outils`, `>outil=NOM`.
- **Apprentissage & relais** : `1217703` â€” la carte rÃ©pond si sÃ»re (DTW), sinon envoie Ã  Muse et ajoute la
  transcription comme exemple si c'est une demande connue ; `orbe_apprend.h`/`apprend_pc.py` testÃ©s nÃ©gatifs
  (7,47â†’6,76 bits/jetons sur phrases inÃ©dites mais rÃ©cits 4,63â†’4,84, sortie incohÃ©rente).
- **Culture & nom** : `c6a0a2a` â€” rÃ©fÃ©rences comiques/musique 80-90-2000 (`refs_annees.h`, `bleu_culture.h`),
  appel par le nom (`aiguilleur.h`), `sound.play` proportionnÃ©.
- **Voix cible (hors carte)** : `outils/voix/banque_voix.py` construit le pack `modeles` Ã  partir de WAV
  prÃ©-rendus (manifeste texteâ†’WAV, rÃ©-encodage IMA-ADPCM 16 kHz, `--base` pour rÃ©utiliser l'existant,
  `--test-beep` pour l'autotest) â€” aucune voix/poids cible n'est stockÃ© dans ce dÃ©pÃ´t.
  La voix franÃ§aise de Morgan Freeman (BenoÃ®t Allemane) reste un essai privÃ© : droits de personnalitÃ©,
  Ã  ne publier qu'avec autorisation ; prÃ©-rendu hors carte uniquement (RVC 324 Mo non embarquable).
- **Apprendre Ã  parler (hors carte)** : `outils/experts/apprend_parler.py` â€” socle Q8 figÃ© + adaptateurs
  `b/U/W` (rang R) et `C/Wc` pour un Ã©tat 22 dims (8 JEPA + 11 faces SNN + surprise + skill + potentiel),
  entraÃ®nÃ©s sur les dialogues franÃ§ais CATIE avec rejeu TinyStories, Ã©valuÃ©s sur dialogues tenus Ã  l'Ã©cart,
  rÃ©cits et contexte permutÃ© ; sortie JSON/npz, aucun poids injectÃ© dans le firmware sans validation carte.
- **Table 32 Mo** : `firmware/partitions_muse_175c_32mb.csv` ajoute `modeles` (16 Mo Ã  `0x1000000`) sans dÃ©placer
  OTA/apps/files/mg_queue ; scripts `projet/firmware/esp32s3-175/flash-table.ps1`, `flash-modeles.ps1`.
- **SÃ©curitÃ©** : API locale **coupÃ©e par dÃ©faut** (`s_api = false`, opt-in `>api.on`/`bleu.api`),
  notes avec verrou + compactage + recherche `md.find`.
- **Audio** : chaÃ®ne fixe HPF 700 Hz, compresseur âˆ’30 dBFS 4:1, makeup +20 dB, limiteur âˆ’1 dBFS
  (volume utilisateur inchangÃ©), `spk.dsp`, `spk.stats`.

## Binaire
- `firmware-bin/muse-gadget.bin` â€” SHAâ€‘256 `ad28418dc2241fab8ac2fbb9067dacbeb69252bd89ba5ca685e087d12172395f`
  (2 953 216 o), build `MUSE_WAKEWORD=1 tools/muse/board.sh build s3` sur la source copiÃ©e de `spykorbe`
  (commit `c6a0a2a`, `s_api=false` dans cette copie) â€” **non flashÃ©** (validation utilisateur requise).
- `firmware/` : source complÃ¨te (dont `components/picotts`, `main/llm`, `voix.c/h`, `repertoire.h`,
  `partitions_muse_175c_32mb.csv`) ; `outils/experts/` : scripts + Q8 headers + `experts.bin` ;
  `voice-samples/` : Ã©chantillons Piper fr (Tom, Gilles, UPMC, MLS, Siwis) pour tester les timbres.
- `reports/` : rapports, mesures (`voix-timbre`, `voix-pack-tuile`, `llm-p4`, `reentrainement-llm`,
  `campaign-175c-*`), plan fusion SNN/JEPA/LLM vocal, spÃ©cification du pas SNN Ã©vÃ©nementiel.
- Voir `firmware-bin/SHA256SUMS`. Photos et captures d'origine : `photos/` (assets, evidence, firmware).

## Photos
Dossier [`photos/`](photos/) :
- **Concept** : [`photos/assets/orbe-concept.webp`](photos/assets/orbe-concept.webp), [`photos/assets/orbe-iphone-capture.webp`](photos/assets/orbe-iphone-capture.webp), schÃ©mas `photos/assets/genesis-*.svg`
- **Ã‰cran / preuves** : [`photos/evidence/orbe-face-details-1280.png`](photos/evidence/orbe-face-details-1280.png), [`orbe-face-details-390.png`](photos/evidence/orbe-face-details-390.png), [`orbe-recrutement-20261214.png`](photos/evidence/orbe-recrutement-20261214.png), [`pulse-visible.png`](photos/evidence/pulse-visible.png)
- **Firmware** : [`photos/firmware/orbe-pulse.png`](photos/firmware/orbe-pulse.png)

![Orbe concept](photos/assets/orbe-concept.webp)

![Capture iPhone](photos/assets/orbe-iphone-capture.webp)

![DÃ©tails des faces â€” 1280](photos/evidence/orbe-face-details-1280.png)

![DÃ©tails des faces â€” 390](photos/evidence/orbe-face-details-390.png)

![Recrutement](photos/evidence/orbe-recrutement-20261214.png)

![Pulse visible](photos/evidence/pulse-visible.png)

![Orbe pulse (firmware)](photos/firmware/orbe-pulse.png)

![Architecture genesis](photos/assets/genesis-architecture.svg)

![Cycle genesis](photos/assets/genesis-cycle.svg)

![Modulaire genesis](photos/assets/genesis-modular.svg)

## Structure
Arborescence complète des 2 684 fichiers suivis : [`ARBORESCENCE.md`](ARBORESCENCE.md).

## Rapports
- `reports/RAPPORT-SESSION-2026-12-23.md`, `reports/PLAN-2026-12-23.md`,
  `reports/CROISEMENT-JEPA-2026-12-23.md`, `reports/audit-approfondi-2026-12-23.md`,
  `reports/PLAN_FUSION_SNN_JEPA_LLM_VOCAL_2026-12-23.md`, `reports/ISSUES_TRAITEMENT_2026-12-23.md`,
  mesures COM7 (`campaign-175c-*`, `monitor-snn-wm-*`).

## Sources
- `firmware/` : projet ESP-IDF (Waveshare 1.75C, composants `muse`, `muse_gadget_ble`, `main`),
  `components/muse/avatar/` inclus malgrÃ© le `.gitignore` amont.
- `protocols/`, `xplat/` : dÃ©pendances du build.
- Licences et copyrights d'origine conservÃ©s (`licenses/`, en-tÃªtes). Aucune clÃ© privÃ©e (`*.pem`) ni identifiant d'agent n'est inclus.
