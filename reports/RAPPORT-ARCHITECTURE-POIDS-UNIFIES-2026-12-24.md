# Rapport complet — corrections git, poids unifiés JEPA/SNN/LLM/audio, apprendre à parler par imitation et autoécoute

Date : 24/12/2026.
> **Correction du 25/12/2026 (voir `CORRECTIFS-JEPA-GESTES-API-2026-12-24.md` et `POIDS-COMMUNS-POURQUOI-2026-12-24.md`)** : le « +60 % d'erreur si le JEPA choisit le geste » concernait l'ancien sélecteur (minimum brut d'une cible latente mal normalisée). Avec la cible continue isométrique, les écarts entre voisins et la pénalité motrice `0,5·‖d‖²`, le choix pénalisé fait **−32,7 %** face au geste direct et **−60,3 %** face à l'ancien sélecteur ; l'autoécoute locale pénalisée donne 0,03497 contre 0,05194. Le JEPA **peut donc choisir** un geste, avec la règle : choix pénalisé avant émission, puis correction locale prudente après la première autoécoute fiable. Les corrections firmware (sauvegarde, journal, horloge, init E orthonormée, variance centrée, `p_skill`) et l'API locale `outils/api/api_bleu.py` sont intégrées.
 Cible : un seul ESP32‑S3 (1.75C COM7 ou variante 1.8 COM6 avec microSD).
Références principales : **Georges, Diard, Girin, Schwartz, Hueber (2022), « Repeat after me: Self‑supervised learning of acoustic‑to‑articulatory mapping by vocal imitation », arXiv:2204.02269** ; V‑JEPA 2‑AC ; Kahl & Kopp 2018 ; Tani 2009 ; SG‑JEPA 2026 ; MA‑JEPA 2026 ; Embedded Universal Predictive Intelligence 2025 ; Butlin et al. 2023.

---

## 1. Corrections des dépôts git

### 1.1 `gat45/spykorbe-jepa` — synchronisé avec le dernier `spykorbe` (`725eea3`)
Importés dans la copie publique (`firmware/`, `outils/`, `reports/`) sans aucune suppression de fichier :
- **Page MESURES, 2ᵉ vue SAVOIR** (`muse_stats_tile.c`, `bleu_stats.h`) : Flash, Modèles, JEPA, Écoute, Miennes (demandes du propriétaire), Examen, Goûts, Prof, Neurones, Liens, LLM ; bouton **Prof Muse** ; **interrupteur Muse** (Muse → Muse+Bleu → Bleu seul avec voix locale) ; `bleu.etat` expose `flash_ko` ; `bleu.lecon` (enrôlement de la demande la moins apprise).
- **Mode prof** : Muse n'enseigne que par la **voix du propriétaire** (transcription), jamais par ses propres réponses (interdiction de distillation dans ses conditions) ; phrases gardées en NVS (`bleu/phrases`).
- **État vivant** (`vivant.h`) : cortex complet, modèle du matériel, faces lentes, population (taille, précision INT16/8/4/2, cellules, lecture), temps vécu, sauvés toutes les 5 min dans 2 emplacements en queue de `modeles` (`0xF80000`), gabarits voix déplacés à `0xF00000`.
- **Liens** (`liens.h`) : 24 signaux corrélés à 1 Hz, directs et indirects (`>orb.liens`, `bleu.liens`).
- **Poids lisibles/modifiables** : `>orb.poids`, `bleu.poids`, `>orb.poids=jepa.P,0,0,0.5` ; `bleu.latent` (8 axes latents).
- **Demandes personnalisées (+32)** : `>ecoute.nouvelle=` / `bleu.nouvelle_demande`, NVS `bleu/dem_x`, mémoire DTW dynamique.
- **Examen** : `bleu.examen` / `>ecoute.examen=` (synthèse muette, reconnaissance avec les gabarits) ; correctif anneau muet PicoTTS 128 Ko.
- **11 faces égales à l'écran** : `shell.h` réoptimisé (`bleu/opt_faces.py`, `bleu/faces.py`) — chaque face 9,09 % de la sphère, aires planes 0,7628–0,7641.
- **LLM Carnet** (hors carte, RTX 3060) : 839 k denses + 2 M Engram, 2,063 bits/jeton Q8, fluide sur histoires mais pas meilleur que l'ancien 327 k sur les phrases inédites (3,229 vs 3,221 b/c) ; récite les phrases apprises.
- **Références externes lues** : `78/xiaozhi-esp32` (MIT ; carte 1.75C : MCLK GPIO16, 24 kHz, AEC, ES8311/ES7210) et `iamankushpandit/esp_ai` (GPL‑3.0 : rien copié ; LLM 19,7 M Q4, 5,4–5,9 jetons/s, PicoTTS 1,1 Mo réservé).
- **Sécurité conservée** : `firmware/main/notes.c` → `s_api = false` (opt-in `>api.on` / `bleu.api`).
- **Ressources PicoTTS** (`fr-FR_ta.bin` 381 936 o, `fr-FR_nk0_sg.bin` 833 236 o) restaurées et suivies malgré `.gitignore`.
- **`orb.jepa=reset`** ajouté à `bj_console()` (le README le promettait, absent du code) ; `bleu_jepa_latent()` déjà couvert par `bleu.latent`.
- **`conscience.h`** bien présent dans `components/muse/avatar/` et compilé (le rapport d'audit précédent se basait sur un état antérieur).
- Build 1.75C : **`74d1b34385ffd0875be1e212d303947732d64a28f49f2da35842899e31b30e1e`** (3 018 752 o), **non flashé sur COM7** (interdit).

### 1.2 Variante S3‑18 (COM6, microSD) — dossier `variante-s3-18/`
- Identité déclarée : `CONFIG_MUSE_DEVICE_MODEL_ID="muse-gadget-waveshare-s3-175c"`, nom `Waveshare ESP32-S3-Touch-AMOLED-1.75C` (la carte 1.8 se présente comme une 1.75C ; le pilote reste `board_waveshare_s3_18`, écran 368×448).
- **Audio réparé** : `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=256` + pile de la tâche PicoTTS en PSRAM (`xTaskCreatePinnedToCoreWithCaps(..., MALLOC_CAP_SPIRAM)`) ; vérifié sur COM6 : `muse_audio: audio ready: 16000 Hz, 2 ch, vol 70, mic gain 30 dB`, puis `>dis=Bonjour…` → PicoTTS `Task started`, `@spk stats frames=41600 writes=130 errors=0 gaps=0 drops=0 peak_dbfs=-1.0 rms_dbfs=-21.7`.
- **SD** : `bleu_pack.c` de la variante lit en plus `/sdcard/orbe/modeles.bin` et `/sdcard/orbe/experts.bin` ; gabarits DTW sur `/sdcard/orbe/gabarits.bin` quand la partition `modeles` n'existe pas (table 16 Mo de la 1.8 vérifiée : `files` 0xA30000 4 Mo → pack experts à `0xC30000`).
- **Ordre de flash important** : flasher l'app (`0x20000`) **puis** le pack `experts.bin` (`0xC30000`) — un boot intermédiaire sans pack efface/rend le pack absent ; `bleu_pack` a une recharge paresseuse du pack PicoTTS.
- **Limite constatée** : après démarrage de PicoTTS, la RAM interne tombe à ~9 Ko et `sdmmc_cmd` échoue (`allocate_dma_buf not enough mem`) pendant la synthèse ; le son sort, mais la SD est indisponible tant que la voix tourne. À corriger en libérant ~16 Ko DMA (buffers LVGL/panneau en PSRAM, `muse_ui` objets, ou audio en PSRAM).
- Binaire variante : **`9d5d683051f542687e8fb8b7b19884e74bde4e15ecabc24607e758fedfe1cbc0`**, flashé sur COM6, `>pack files/... crc=ok`, `>savoir=` OK, `sd=1`, `api=0`.

### 1.3 Audit CLAUDE — ce qui est repris / corrigé
- Repris : page SAVOIR et interrupteur Muse (option « ne pas utiliser Muse » : `>muse=off`, `duo=on`, bouton de la page Mesures), état vivant, liens, poids modifiables, demandes personnalisées, examen, shell égal, fiches `savoir_philo.json` (71 cartes déjà intégrées, reprises par Claude sous `savoir.h`).
- Corrigé côté `spykorbe-jepa` : `s_api` (sécurité), `orb.jepa=reset`, ressources PicoTTS, variante 1.8 audio/SD/identité, ordre flash pack.
- Limites de Claude confirmées : `vivant.h` écrasait les gabarits à `0xF00000` (déplacé `0xF80000`) ; l'examen par synthèse PicoTTS donne 0/10 (la voix de synthèse est trop loin des gabarits de la voix réelle : DTW 11–16 vs seuil 6,32) ; « plus de neurones ne prédit pas mieux » (100 INT16 q=0,891 vs 122 INT8 q=0,979) ; le LLM 327 k ne converse pas, et le modèle Carnet récite mais ne généralise pas mieux.
- `CLAUDE.md`/travaux non commités dans `spykorbe` (`shell.h`, `bleu_outils.c`, `noise_control.cpp`, `outils/carnet/*`) : non repris tels quels.

---

## 2. Ce que dit la référence arXiv:2204.02269 (« Repeat after me »)

- **Modèle** : synthétiseur articulatoire pré-entraîné (paramètres interprétables) + **modèle direct (forward)** qui prédit les conséquences sensorielles des commandes articulatoires + **modèle inverse** récurrent qui récupère les commandes articulatoires depuis le son. Les deux sont entraînés **auto-supervisés sur du son brut multi-locuteurs**.
- **Résultats** : imitation vocale encourageante ; selon le locuteur imité, voyelles reconnues à **94 %, 54 %, 72 %** ; consonnes **~60 %** (d'où : tester les consonnes séparément).
- **Leçon pour l'Orbe** : donner une **bouche artificielle réglable** (gestes continus, ex. F1/F2/durée) sans donner les correspondances lettres→gestes ; montrer « A » + prononcer /a/ ; l'agent essaie un geste, compare le résultat à la voix entendue, apprend le geste, puis retrouve le geste quand on remontre « A » en silence. Les lettres seules ne portent aucune information sur le son.
- **Pour nous** : le « geste » peut être une consigne compacte pour PicoTTS (timbre/étirement/hauteur/phonèmes) ou un petit décodeur neuronal ; l'autoécoute fournit la cible. Le forward model prédit ce que l'action va produire **et l'erreur attendue** ; l'inverse model corrige.

### Banc C11 fourni (à intégrer comme test de non-régression)
- Bouche simulée inconnue : `z0 = g0 + 0,10·g1²`, `z1 = g1 − 0,12·g0·g1` ; 5 cibles F1/F2 (A, I, O, U, OU) ; réseau à impulsions IF (64 unités, 6 micro-pas), lecture par la même matrice `W`, gradient de substitution.
- Résultat annoncé sur 10 graines : retrouve les 5 cibles, mais **l'ajout de la tâche JEPA augmente l'erreur moyenne de 12,2 %** → à vérifier sur de vraies voix.
- Test complémentaire : le prédicteur JEPA réduit l'erreur latente de **89 %** contre une moyenne fixe sur 1 024 gestes inédits, mais choisir parmi 32 gestes via JEPA dégrade l'erreur F1/F2 de **0,067 à 0,107 (+60 %)**.
- **Décision de conception** : le JEPA prédit le **résultat auditif attendu et l'erreur** (monitoring, surprise, confiance) ; le **geste** est choisi par la boucle inverse directe, ensuite validé par l'autoécoute réelle et la correction humaine.

---

## 3. Peut-il prédire les erreurs de ses actions, ce qu'il doit dire, entendre, comprendre, trouver un sens et répondre avec une intention ?

**Oui, opérationnellement — pas comme conscience subjective.** Décomposition :

| Fonction | Mécanisme embarqué | Ce que l'on mesure | Limite |
|---|---|---|---|
| **Prédire les conséquences d'une action** | Forward model `P_fwd(z_t, a_t) → ẑ_{t+1}` (JEPA conditionné par l'action, comme V‑JEPA 2‑AC) | erreur latente `‖z_{t+1} − ẑ‖` vs persistance/moyenne | 8 dims = petit espace ; à valider sur gestes réels |
| **Prédire l'erreur de l'action** | tête d'erreur `e_hat = g(z_t, a_t)` ; calibration de `e_hat` vs `e` réelle (Brier/ECE), surprise | baisse de l'erreur avec l'apprentissage ; la surprise pilote l'essai/la correction | ne pas confondre erreur prédite et vérité |
| **Entendre** | front-end audio 16 kHz (ou 24 kHz comme xiaozhi), mel/cepstre + F1/F2, VAD, AEC (canal de référence HP) ; DTW 22+32 demandes ; examen par synthèse | taux de reconnaissance, refus (0 faux), latence | le DTW ne généralise pas encore à une autre voix (0/10 à l'examen) |
| **Comprendre** | mots/phonèmes → embeddings du LLM (327 k ou Carnet) + RAG `savoir.h` (71 cartes) + `refs_annees.h` (72) + `aiguilleur` SNN/JEPA | bonne carte/ref/réponse sur items tenus à l'écart ; bits/jeton | le LLM 327 k ne converse pas ; Carnet récite sans mieux généraliser |
| **Trouver un sens** | couplage sensori-moteur : mot ↔ conséquences auditives/articulatoires prédites + mémoire associative (état vivant) | capacité à retrouver le geste d'un son, à nommer ce qu'il entend, à prédire avant de parler | « sens » = structure prédictive, pas subjectivité (Butlin et al. 2023) |
| **Répondre avec une intention** | état d'intention explicite (`répondre`, `demander`, `plaisanter`, `enseigner`, `répéter`, `se taire`, `réparer`) → choix de l'énoncé (LLM/RAG/répertoire) → voix locale → vérification par autoécoute → réparation si échec | intention correcte, réponse pertinente, reprise après erreur | intentions à apprendre des réactions de l'utilisateur (goûts) |

**Boucle complète proposée (un seul ESP32)**
```
Contexte/conversation ──► Intention + sens (LLM/RAG/savoir + JEPA z)
        │                                     │
        ▼                                     ▼
  Plan moteur (phonèmes/formants/prosodie) ──► Bouche (TTS/PicoTTS ou décodeur)
        │  copie d'efférence                          │
        ▼                                             ▼
  Forward JEPA: ẑ_{t+1}, erreur attendue ◄──── Autoécoute (micro + AEC)
        │                                             │
        ▼                                             ▼
  Erreur réelle ──► surprise/confiance ──► corriger le geste (inverse) / apprendre
        │
        └──► réponse (dite) ou demande de précision/refus
```

**Ce qu'il doit dire / entendre / comprendre** :
1. **Entendre** sa propre voix (autoécoute) et celle de l'utilisateur ; séparer les deux (AEC, VAD, canal de référence).
2. **Prédire** ce que son geste va faire entendre (forward) et l'erreur attendue.
3. **Comparer** le prédit au réel ; la surprise déclenche l'essai suivant ou une demande de répétition.
4. **Comprendre** la demande : intention + entités (référence, notion, mesure) via DTW/ASR + RAG `savoir.h/refs_annees.h`.
5. **Répondre** avec une intention explicite et la voix locale (PicoTTS/timbre grave ou banque pré-rendue), puis se réécouter.
6. **Mémoriser** les succès/échecs (état vivant, goûts, phrases) et réutiliser ce qui a marché.

---

## 4. Architecture « poids unifiés » JEPA / SNN / LLM / audio sur un ESP32‑S3

### 4.1 Principe : un tronc latent partagé, des têtes spécialisées — pas une moyenne de poids
Moyenner des poids SNN/JEPA/LLM détruit leurs dynamiques. On partage **un espace latent** et des **adaptateurs d'alignement** :

- **Entrées audio** (16 kHz) → front-end mel 40 + formants F1/F2 + estimation de hauteur → encodeur audio léger (convolution/DTW/embedding) → **z_audio**.
- **SNN** (100–400 cellules, poids quantifiés INT16/8/4/2) : encodeur d'événements/efférence → **z_snn** (taux des 11 faces + potentiel).
- **JEPA** (8 dims extensible 16) : encodeur GHA + cible EMA + prédicteur latent conditionné par l'action `a_t` → **z_jepa** = espace partagé.
- **LLM** (Transformer Q8 + Engram, 327 k ou Carnet) : embedding de tokens **e_token** aligné sur z_jepa par une projection apprise (petite matrice 96×8 ou adaptateur rang R) ; le décodeur génère des tokens/phonèmes.
- **Tête motrice / bouche** : inverse model `z* → a_t` (consigne PicoTTS : phonèmes, étirement, hauteur, F1/F2 cibles) ; option future : petit décodeur neuronal 3–5 Mo.
- **Forward model** : `(z_jepa, a_t) → ẑ_{t+1}` + tête d'erreur `ê`.
- **Mémoire** : `vivant.h` (cortex, world model, population, temps vécu), `bleu_jepa` persisté, goûts, gabarits voix, phrases.

Alignement des espaces : chaque paire (z_jepa, z_snn), (z_jepa, z_audio), (z_jepa, e_token) est reliée par une **projection linéaire/low-rank entraînée** (pas de synchronisation des poids). C'est ce qui permet « un seul modèle » sans perdre l'individualité.

### 4.2 Apprentissage par imitation + autoécoute (français)
1. **Phase 0 — bouche réglable** : PicoTTS/timbre par registre (étirement `E`, hauteur `P`) + plus tard décodeur de formants ; **on ne donne pas** de table lettre→geste.
2. **Phase 1 — imitation de voyelles** : l'utilisateur (ou une voix de référence) dit /a, i, o, u, y/ ; l'Orbe lit le son (F1/F2), essaie un geste `a_t`, s'écoute, compare, met à jour l'inverse et le forward. Tester **A/I/O/U/OU** puis **consonnes séparément** (occlusives, fricatives : transitions courtes, pourquoi ~60 % dans la littérature).
3. **Phase 2 — autoécoute réelle** : l'Orbe dit une phrase connue (PicoTTS), capte sa propre voix au micro (AEC + annulation par référence du signal joué), extrait F1/F2/phonèmes, compare à `ẑ` ; **n'utiliser JEPA que pour prédire/erroner**, pas pour choisir le geste (résultat du banc : +60 % d'erreur si JEPA choisit).
4. **Phase 3 — mots et sens** : associer séquences de phonèmes ↔ concepts (lexique compact : refs, savoir, mesures, intentions) ; LLM/RAG choisit la réponse ; l'autoécoute vérifie que la phrase dite correspond à l'intention.
5. **Phase 4 — dialogue et mémoire** : réponses avec intention, correction des erreurs, mémorisation des succès (goûts), état vivant ; professeur = **voix de l'utilisateur uniquement** (jamais les réponses de Muse comme cible d'entraînement — conditions Muse).
6. **Phase 5 — extension** : petit TTS neuronal/local ou adaptateur vocal (voix cible pré-rendue ou licenciée), LLM plus grand (Carnet D128/L4/V2048 ~2–4 Mo Q8) et porte d'adoption : ne déployer que si les items inédits progressent sans régression.

### 4.3 Ce que la littérature impose de garder
- Tester le **forward** et l'**inverse** séparément ; JEPA = prédiction latente, pas décideur du geste (banc simulé).
- Évaluation **par locuteur tenu à l'écart** et **consonnes séparées** (Repeat after me : 94/54/72 % voyelles, ~60 % consonnes).
- Distinguer propriétés computationnelles (prédiction, erreur, mémoire, auto-modèle) et conscience subjective (Butlin et al. 2023) : ne jamais titrer « conscience prouvée ».
- Pour le duo futur : deux réseaux complets reliés par **ESP‑NOW** (1 Mbit/s suffit : 64 octets × 10 Hz × 2 ≈ 1 280 o/s), pas par USB‑C direct (les 1.75C ont R1/R2 = 5,1 kΩ → consommateur, pas hôte OTG). Échanger latents (8 dims) d'abord, impulsions/hybride ensuite ; préserver la mémoire de l'autre après déconnexion (niveaux 1–6 : individualité, attribution causale, reconnaissance, anticipation, permanence, coopération).

### 4.4 Budget mémoire/flash (état mesuré)
- **1.75C (32 Mo)** : app ~3,0 Mo par slot OTA (×2) ; `files` 4 Mo (pack 1,98 Mo : LLM 340 Ko + Engram 412 Ko + PicoTTS 1,22 Mo) ; `modeles` 16 Mo : voix enregistrée 8,85 Mo, gabarits voix 0,5 Mo (`0xF00000`), état vivant 0,5 Mo (`0xF80000`) → **~6,1 Mo libres** dans `modeles` (limite script 15 Mo).
- **1.8 (COM6, 16 Mo + SD)** : `modeles` absente → voix/gabarits/modèles lourds sur **SD** (`/sdcard/orbe/{modeles.bin,gabarits.bin,experts.bin}`), LLM/Engram/PicoTTS dans `files` (0xC30000) ; RAM interne tendue après PicoTTS → SD en erreur DMA pendant la synthèse (à libérer).
- **Poids à ajouter** : adaptateurs d'alignement/forward/erreur ≈ **10–50 k paramètres** (10–50 Ko Q8) ; un petit décodeur vocal neuronal 3–5 Mo tiendrait dans les ~6,1 Mo libres ; le LLM Carnet (2 Mo de plus) demanderait de réduire le pack de phrases ou d'utiliser la SD.
- **JEPA actuel** : 826 coefficients ≈ 3,3 Ko (208+208+72+286+52) — assez léger pour ajouter `P_self`, `P_other`, `P_fwd` (quelques centaines de coefficients).

### 4.5 Protocole d'évaluation (à exécuter avant tout déploiement)
1. **Banc simulé C11** (déjà fourni) : 10 graines, JEPA on/off, erreur d'imitation des 5 cibles ; consigner le +12,2 % et l'écart 0,067→0,107.
2. **Imitation réelle sur COM6** : PicoTTS émet /a,i,o,u,y/ (ou enregistrements), micro capture (AEC), F1/F2 mesurés ; apprentissage en ligne du geste ; test sur mots tenus à l'écart. Critère : baisse de l'erreur F1/F2 ≥ 30 % vs persistance, sans dépasser 12 Kio DMA.
3. **Prédiction d'erreur** : ECE entre erreur prédite et erreur réelle ; le forward doit battre la moyenne fixe (comme le banc : −89 % sur gestes inédits) mais **le choix du geste reste inverse** ; ne déployer le JEPA comme décideur que si un test réel montre une amélioration (le banc dit non).
4. **Langage** : `apprend_parler.py` avec vrais couples (état JEPA/SNN loggé, phrase, réponse), split par item, contexte permuté ; reprendre les chiffres actuels (savoir 7,98→6,91 b/jeton sur 11 cartes inédites, refs 8,37→6,72, dialogues 6,93→6,28, Δ contexte encore faible 0,005).
5. **Intention** : jeu tenu à l'écart de 30 demandes → intention correcte + réponse dite + autoécoute OK ; si échec, réparation demandée.
6. **Duo ESP‑NOW** (plus tard) : séries A/B isolés, connectés, décalage, rejeu, bruit, déconnexion 24 h, reconnexion, partenaire C, identifiant supprimé — comparer interaction réelle vs série enregistrée vs bruit.

---

## 5. Conclusion
- **Prédire les conséquences et les erreurs de ses actions** : oui, avec un forward model conditionné par l'action et une tête d'erreur calibrée ; le JEPA est bon pour **prédire le latent** (banc : −89 %), pas pour **choisir** le geste (+60 % d'erreur s'il décide).
- **Apprendre à parler en français par imitation et autoécoute** : faisable sur un ESP32‑S3 en commençant par une bouche réglable (PicoTTS/timbre), des voyelles puis des consonnes séparées, l'autoécoute réelle au micro avec AEC, et en n'utilisant que la voix de l'utilisateur et nos données comme professeur.
- **Unifier les poids** : partager le latent `z` (8→16 dims) et des adaptateurs d'alignement entre SNN, JEPA, audio et LLM ; ne jamais moyenner les poids ; le LLM 327 k reste un aide-texte limité (Carnet 2 Mo ne généralise pas mieux pour l'instant) et le savoir/refs passent par le RAG et les cartes `savoir.h`/`refs_annees.h`.
- **Intention et sens** : états d'intention explicites + boucle perception→prédiction→action→autoécoute→correction ; c'est un modèle de **comportement prédictif et communicatif** — pas une preuve de conscience subjective.
