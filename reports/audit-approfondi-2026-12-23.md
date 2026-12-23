# Audit approfondi — son, lag, UI/SNN/wordmodel/JEPA, issues, API locale — 23/12/2026

Carte : Waveshare ESP32-S3-Touch-AMOLED-1.75C (COM7, PSRAM 8 Mo).
Arbre actif : WSL `/home/videl/spykorbe-perso/esp32` (SDK dfff3ea5, build wakeword 1.75C).
Dernier binaire **flashé** : `65ce0dd0…053c4f` (2 691 072 o).
Nouveau build **non flashé** (23/12, API locale coupée par défaut) : `0cb11c90319322bea4e7944f7cf32f7bc7dcf946902e8ff5be8ab531aeff2f46` (2 691 072 o).
Aucun commit, aucun push, aucune fermeture d'issue. Lecture et modifications sources uniquement.

---

## 1. Résumé exécutif

| Sujet | Verdict | Preuve principale |
|---|---|---|
| Gain haut-parleur | Chaîne DSP active sur 1.75C depuis le 23/12 (compresseur + limiteur, volume utilisateur intact) | `board_waveshare_s3_175c.c:413`, `muse_spk_dsp.c`, flash `65ce…`, `>spk.dsp?` |
| Limites audio | Plusieurs constantes fixes non exposées (plafond limiteur, attaque/release, pente HPF, plafond volume, AGC micro absent) | §2 |
| Lag | ~6 Hz de pas SNN mesurés (cible 10 Hz), p50 ≤ 184 ms ; pas de blocage sévère, mais marge interne faible (109 K min) | `audit-175c-com7-2026-12-22.txt:51-99` |
| UI | 25 fps normal / 10 fps lean, drop queue profondeur 1 ; pas de photo de latence tactile récente | `muse_pixel.c:645-699` |
| SNN / JEPA | Chemin actif : SNN 100 neurones + world model 11 canaux ; JEPA neuronal **non branché** (`hwj_step` jamais appelé) ; pas de wordmodel embarqué | `muse_pixel.c`, `jepa_hw_infer.h`, §4 |
| Issues | #4/#6/#8 partiellement corrigées (code + build), #1/#2/#3/#5/#7 restent partielles ou bloquées | §5 |
| API locale | **Bug corrigé : elle était active par défaut** (`s_api = true`) ; désormais désactivée par défaut, activable par `>api.on` / `bleu.api`, contrôle fail-closed côté PC, test ajouté | §7 |
| Binaire | Nouveau build OK avec API off par défaut, **à flasher seulement sur demande explicite** | §7 |

---

## 2. Son, gain, volume : constantes et limites

### 2.1 Chemin actif (1.75C, build wakeword)
`musegadgets` → BLE → PCM 16 kHz mono → FIFO/rééchantillonnage → `muse_audio_write` → `muse_spk_chain_run` (`muse_spk_dsp.c`) → I2S 16 kHz stéréo 16 bits → ES8311 → PA.
Le chemin M5Stick (`voice.c` / `headset.c`) n'est pas compilé sur 1.75C.

### 2.2 Tableau des valeurs codées en dur

| Élément | Fichier | Valeur / borne | Impact |
|---|---|---|---|
| Courbe volume haut-parleur | `boards/board_waveshare_s3_175c.c:317` | vol 0 → −38 dB ; vol 100 → +12 dB (linéaire 0,5 dB/pas) | Top +12 dB, déjà relevé de +12 dB par `s3_175.py` |
| Gain matériel | même fichier :305 | `pa_voltage 5.0`, `codec_dac_voltage 3.3` → `20·log10(3.3/5) ≈ −3,61 dB` | Atténue côté DAC, cohérent avec le PA 5 V |
| Boost `speaker_boost_db10` | `muse_board.h:134` | absent du board 1.75C (0) | Pas de boost numérique additionnel |
| Chaîne parole | `board…:413` | `speaker_speech_chain = true` (ajout 23/12) | Gain fixe sans toucher au volume utilisateur |
| HPF chaîne | `muse_spk_dsp.c` defaults | 700 Hz, Butterworth 4e ordre (2 biquads) | Coupe le grave inutile du petit HP |
| Compresseur | idem | seuil −30 dBFS, ratio 4:1, attaque 3 ms, release 120 ms | Relève la parole, risque de pompage si mal réglé |
| Makeup | idem | +20 dB | **Risque de souffle/whine amplifié** ; à écouter |
| Limiteur | idem | plafond −1 dBFS, look-ahead 32 éch. (2 ms), release 50 ms | Protège le PA ; plafond non réglable à chaud |
| Bornes `spk.dsp` | `muse_spk_dsp.c` | HPF 0 ou 50–4000 Hz ; THR −60–0 dBFS ; RATIO 1–20 ; MAKEUP 0–30 dB | Attaque/release/plafond non exposés |
| HPF micro | `muse_audio.c:46` | 80 Hz, 1 pôle | Supprime DC/rumble, pas de coupe-bas voix |
| Gain micro | `muse_settings.h:45-46` | défaut 30 dB (`MUSE_MIC_GAIN_TUNED`), max 36 dB, pas 3 dB | ES7210 ; 30 dB non mesuré sur 1.75C (commentaire board) |
| Volume utilisateur | `muse_settings.c` | 0–100, défaut `CONFIG_MUSE_DEFAULT_VOLUME` ; observé 49 | Inchangé par le correctif gain |
| I2S / DMA | `muse_audio_dma.h`, board | 16 kHz, 2 ch, 16 bits, 3×160 trames (30 ms) | Latence ~30 ms par sens |
| Seuil parole stats | `muse_spk_dsp.c` | −50 dBFS | Moyenne de GR calculée au-dessus |
| Fichier audio | `voice.c` (M5Stick) `/4` = −12,04 dB | **non compilé** sur 1.75C | Ne pas attribuer la faiblesse à cette atténuation |

### 2.3 Ce qui manque côté son
- **Validation acoustique réelle** du makeup +20 dB (niveau, saturation, souffle, intelligibilité) sur une vraie réponse Muse : non faite, nécessite une réponse vocale et un sonomètre/oreille.
- Pas de réglage à chaud du **plafond limiteur**, de l'attaque/release ou du nombre de pôles HPF via `spk.dsp` (seuls 4 paramètres exposés).
- Pas d'**AGC micro** ni de limiteur d'entrée côté 1.75C ; pas de mesure du gain micro 30 dB sur ce boîtier.
- Pas de test A/B automatisé (avant/après) ni de limiteur de volume max utilisateur.
- Le makeup +20 dB est un défaut unique (Mosaico) ; spécifique 1.75C non mesuré.

---

## 3. Lag : mesures et causes probables

Mesures du 22/12 (`audit-175c-com7-2026-12-22.txt`) :
- `rhythm 10s` : 60–64 pas/10 s (**6,0–6,4 Hz**), interval p50 ≤ 184 ms ; cible `vTaskDelayUntil(100 ms)` = 10 Hz.
- RAM interne libre ≈ 115 K, min 109 K ; DMA 107 K/62 K ; PSRAM 1432 K (lien monté) / 2344 K avant lien.
- `orb.status` (23/12) : `us=777` µs par pas, `lag_ms=2`, 100 neurones, 62 K bloc.

Points chauds identifiés dans le code :
1. **Tâche SNN** (`orb_worker`, priorité 5) : `vTaskDelayUntil(100 ms)` + coût du pas (SNN + world model + GHA/RLS + obs3 + logs). La cadence mesurée à ~6 Hz indique que le pas dépasse souvent 100 ms ou que le réveil est retardé par la charge audio/Wi-Fi/BLE.
2. **File d'entrée profondeur 1** (`xQueueOverwrite(inputs)`), compteur `orb_in_drop` ajouté (#8) : les poses écrasées sont maintenant visibles dans `rhythm 10s`.
3. **Rendu** : tâche `orbr` priorité 4 sur l'autre cœur, 25 fps normal / 10 fps lean, attend la notification de l'UI avant de dessiner la trame suivante (`muse_pixel.c:639-647`), grilles 224×224 en PSRAM.
4. **Instrumentation** : `obs3` un pas sur 10 + copie anneau, profil GHA/RLS par pas en RAM ; peu coûteux mais non nul.
5. **Énergie/radio** : Wi-Fi + BLE NimBLE partagent l'interne (109 K min) ; `CONFIG_FREERTOS_HZ=1000`, CPU 240 MHz.

Pistes (non implémentées, à mesurer avant/après) :
- Profiler `rhythm` avec `orb_in_drop` et coût par composant (déjà instrumenté) sur 60 s avec/sans rendu Orbe.
- Vérifier si le pas SNN dépasse 100 ms (GHA/RLS) ou si l'attente est préemptée (audio, Wi-Fi, BLE).
- Prioriser audio/UI vs `obs3` (passer à 1/20 ou désactiver hors USB), réduire fréquence de sauvegarde d'état (actuellement 30 s / 128 pas).
- Mesurer la latence tactile → affichage (aucune mesure récente dans `mesures/`).

---

## 4. UI, SNN, world model, JEPA, wordmodel

### UI (`components/muse/avatar/`)
- Grille Orbe `ORB_G 224`, rendu 2×2 par bloc ; `frame_ms = 40` (25 fps) ; mode lean 10 fps.
- Pas de mesure récente de latence perçue (touch → frame), ni de coût détaillé hors `draw parts us/frame` (loggé toutes les 10 s quand le rendu tourne).
- Ponts/tests Python `src/ui` non audités ici (hors firmware).

### SNN / cortex (`cortex.h`, `pop.h`, `model.h`, `scene.h`)
- `ORB_POP_MIN 50`, `ORB_POP_MAX 4000` ; `OrbNet net[2]` avec `cells[300]` et `fired[2][25]` (200 bits par réseau) : la population au-delà de 200 est un clonage par blocs de 200.
- `pop.h` déclare explicitement **non implémentés** : synapses apprises, pruning/regrowth (étapes B/C) ; la précision adaptative est présente dans `cortex.h`.
- `scene.h` : `SF_N 400` points (PSRAM), `sf_rest_us` 8–12 fps selon budget.
- Poids SNN quasi nuls au repos (`wmax` ~0,039) et `spikes=0` au repos : le cortex n'apprend pas sans entrée ; learner faces (11×4) et world model (11 canaux) sont les seuls réellement actifs.
- Limite connue #1 : correspondance exacte des 11 faces / aires (écart 8,17–9,72 % vs cible 9,09 %) déjà mesurée le 22/12.

### World model / JEPA (`gov.h`, `hw_probe.h`, `jepa_hw_infer.h`, `forecast.h`)
- Chemin actif : `observe_device` (11 canaux matériels) → world model NLMS 11×4 → gouverneur (`orb_govern`) → seuils `[12, 24, 150]`.
- **JEPA neuronal non branché** : `hwj_sample` est appelé, mais `hwj_step` n'est appelé nulle part dans le chemin actif ; `jepa_hw_infer.h` n'est donc pas exercé en production.
- `forecast.h` : prédiction de ressources (3 canaux, 19 entrées) derrière `ORB_FORECAST_V1` ; à vérifier selon configuration.
- Aucun **wordmodel** embarqué (pas de tokenizer/embedding/langage sur la carte) ; le « word model » n'existe que côté hôte/Python (`spykorbe/cognition/body_world.py`, ridge, horizons 1/5/15), et `body_world.py` impose encore 4 canaux type Hexora (corrigé partiellement par le contrat natif `native_s3.py`, mais l'encodeur amont n'est pas branché).
- Issue #3 (Roll-JEPA multiétape) : non commencée ; aucun banc comparatif.

---

## 5. Vérification des issues ouvertes (9 ouvertes le 23/12)

| # | Titre | État réel au 23/12 | Manque |
|---|---|---|---|
| 1 | Audit global neuro-symbolique / langue / mémoire / SNN | Partiel : plusieurs correctifs batterie/mémoire/audio ci-dessous | Pas de validation embarquée complète ; peut rester ouverte |
| 2 | Waveshare 1.8 : valider voix, appairage, mémoire | Bloqué matériel (carte 1.8 non testée ici) | Tests physiques |
| 3 | Roll-JEPA multiétape | Non commencé | Expérience isolée + banc |
| 4 | Voix Bluetooth faible/hachée (gain, volume, continuité) | Code gain + instrumentation faits et flashés (`65ce…`); volume utilisateur intact | Validation acoustique et non-régression ; ne pas fermer sans validation |
| 5 | Sécurité GitHub | Partiel : SECURITY.md, Dependabot, lockfile, actions SHA, npm ci | `torch` CPU non épinglé ; protection `main`/rulesets impossible via API (403) → manuel Settings |
| 6 | Correctif audio natif 1.75C | Même état que #4 : chaîne DSP active, `spk.stats`/`audio.stats`, build OK | `audio.stats` limite : `mg_ble_call_stats` absent car `CONFIG_MUSE_GADGET_BLE_AUDIO` non activé dans ce build ; validation physique |
| 7 | Architecture SNN/JEPA, contrats natifs, coûts | Partiel : `native_s3.py`, tests état incrémental, JEPA garde-fous | Sources C/C++ toujours hors arbre du dépôt public (H: oui, GitHub non listé) ; encodeur 4→n canaux réel non branché ; coûts de calcul non mesurés |
| 8 | Audit chemins actifs JEPA/température/gouverneur/SNN | Corrigé côté code (capteurs validité/âge, budget sécurité, SD drops, `orb_in_drop`) | Pas de validation longue durée ; `ORB_NO_SD=1` sur 1.75C (pas de carte SD) |
| 11 | Jev local (décisions rapides) | `jev_head.py` + tests faits | Pas intégré au chemin embarqué/Muse |

---

## 6. Recoupement Internet (références utiles)

- **ES8311 + NS4150B / ESP32-S3** : chaîne codec + PA classe D courante sur cartes ESP32-S3 (Waveshare ESP32-S3-AUDIO-Board, ESPHome) ; la quantification DAC du ES8311 (0,5 dB/pas, 0x00…0xFF) confirme la logique `muse_spk_vol_db`/`muse_spk_dac_reg_of_db`. Pour un petit HP, DRC/AGL + limiteur est la pratique standard (ex. Esparagus : 3-band DRC + AGL).
- **JEPA** : architectures actuelles = prédiction latente avec encodeurs/EMA, énergie (EB-JEPA), masquage ; notre `jepa_hw_infer.h` (énergie/embeddings matériels) est cohérent, mais **non exercé** dans le chemin actif ; Roll-JEPA multiétape (#3) reste une expérience à isoler.
- **ESP-IDF** : l'authentification HTTP de base est désactivée par défaut ; `esp_http_server` n'impose pas d'auth par défaut. Notre API locale PC reste donc sur le bon modèle : **loopback par défaut, Bearer ≥ 24 caractères, opt-in carte**.

---

## 7. Option API locale activable — corrigée et testée

Constat avant correction : `main/notes.c:32` initialisait `s_api = true` → l'API locale était **active par défaut** (seule la clé Bearer protégeait). Ce n'était pas une option activable.

Modifications appliquées :
1. `s_api = false` (opt-in) dans les 4 copies de `notes.c` (WSL `spykorbe-perso`, WSL `try-dfff`, dépôt `bleu/notes.c`, livrable `firmware-deux-personnalites/firmware/main/notes.c`). Persistance NVS `bleu/api` inchangée.
2. `muse-evergost/api_bleu.py` :
   - contrôle **fail-closed** : tout outil autre que `bleu_status` exige que la carte réponde `tune.list` avec `api=1` ; carte muette, réponse sans champ `api` ou `api=0` → refus ;
   - horloge `time.monotonic()` (au lieu de `time.time()`) ;
   - volume strictement entier 0..100 (`type(v) is int`, refuse `True`/`1.5`/`"50"`).
3. `muse-evergost/test_api_bleu.py` ajouté : 9 entrées invalides refusées, fail-closed (coupée/muette/sans drapeau), `bleu_status` toujours lisible, aucun `git_note` sans `--git`. Résultat : `PASS`.
4. `README.md` mis à jour : API locale **coupée par défaut**, `>api.on|off` ou outil Muse `bleu.api`, clé ≥ 24 caractères, 127.0.0.1 par défaut, `--lan` explicite.

Activation :
```
>api.on            (ou demander à Muse d'appeler bleu.api etat=on ; NVS bleu/api)
set BLEU_API_KEY=... (>=24 caractères)
py -3.12 orbe-muse-s3-claude\muse-evergost\api_bleu.py --port COM7
```
Désactivation : `>api.off` ou `bleu.api etat=off`.

Build : `MUSE_WAKEWORD=1 tools/muse/board.sh build s3` → OK, SHA-256 `0cb11c90319322bea4e7944f7cf32f7bc7dcf946902e8ff5be8ab531aeff2f46` (2 691 072 o).
**Non flashé** : la carte reste sur `65ce0dd0…053c4f` (API encore active par défaut tant que le nouveau binaire n'est pas flashé). À flasher uniquement sur accord explicite.

---

## 8. Liste des manques priorisés

| Priorité | Manque | Action proposée |
|---|---|---|
| P0 | Valider acoustiquement gain/makeup +20 dB sur 1.75C | Écouter/ME mesurer une réponse vocabulaire, ajuster `spk.dsp=700,-30,4,X` |
| P0 | Flasher le build `0cb11c90…` pour rendre l'API off par défaut effective sur la carte | Sur accord explicite ; garder le SHA courant à jour |
| P0 | #4/#6 : ne pas fermer sans validation matérielle ; test A/B continuité PCM | Capture `rhythm`, `spk.stats`, `draw:` avant/après |
| P1 | Lag 6 Hz vs 10 Hz : identifier si c'est le pas ou la préemption | Profil `prof 10s` 60 s avec/sans rendu et `obs3` |
| P1 | Valider latence tactile/UI | Mesure log horodatée touch→frame |
| P1 | JEPA neuronal inactif | Décider : brancher `hwj_step` en tâche basse priorité ou retirer du chemin déclaré |
| P1 | Pas de wordmodel embarqué | Spécifier un modèle lexical compact (n-gram/embeddings) ou acter la limite |
| P1 | #7 : source C/C++ empaquetée dans le dépôt + encodeur 4→n canaux | Publier l'arbre firmware ou pointer le dépôt source dans le README |
| P2 | Plafond limiteur/attaque/release non exposés à chaud | Étendre `spk.dsp` (5e/6e paramètres) si besoin |
| P2 | #3 Roll-JEPA non fait | Expérience isolée + comparaison sur surprise |
| P2 | #5 protection branche `main` impossible par API | Activer dans Settings GitHub (manuel) |
| P2 | Pas d'AGC micro / mesure gain 30 dB | Mesure dBFS micro sur 1.75C |

---

## 9. Preuves et fichiers touchés

- Sources WSL modifiées : `main/notes.c` (s_api=false), `components/muse/boards/board_waveshare_s3_175c.c` (déjà, chaîne DSP), `components/muse/muse_spk_dsp.c` (déjà).
- Miroir WSL `try-dfff` : `main/notes.c` aligné, `board_waveshare_s3_175c.c` déjà patché.
- Dépôt H: : `orbe-muse-s3-claude/muse-evergost/api_bleu.py`, `test_api_bleu.py`, `README.md`, `projet/firmware/esp32s3-175/bleu/notes.c`, `.../firmware-deux-personnalites/firmware/main/notes.c`, `mesures/audit-approfondi-2026-12-23.md`.
- Build : `/home/videl/spykorbe-perso/esp32/build-muse-waveshare-s3-175c-wakeword/muse-gadget.bin` (non flashé).
- Rapports liés : `mesures/correctifs-issues-2026-12-23.md`, `mesures/test-serie-2026-12-23.txt`, `docs/RAPPORT_DETAILLE_2026-12-22.md`.

---

## 10. Campagne sur COM7 après flash du build `0cb11c90…` (23/12)

Flash : `write-flash 0x20000`, 2 691 072 o, `Hash of data verified`, hard reset. Binaire livrable mis à jour (`preuves/bin/muse-gadget.bin`, `sha256sums.txt`). Capture complète : `mesures/campaign-175c-0cb1-2026-12-23.txt` (279 lignes, 93 s).

### API locale (vérifié sur carte)
- Au boot : `>tune.list` → `… api=0` (**coupée par défaut**, NVS respectée).
- `>api.on` → `@api on` puis `>tune.list` → `… api=1`.
- `>api.off` → `@api off` puis `>tune.list` → `… api=0`.
- `api_bleu.py` : test unitaire `test_api_bleu.py` PASS (fail-closed).

### Audio (vérifié sur carte)
- `>spk.dsp?` → chaîne active : HPF 700 Hz, compresseur −30 dBFS 4:1, makeup +20 dB, limiteur −1 dBFS.
- `>spk.status` → `volume=75 saved=75 ram=0 speaker=1 quiet=0` (volume NVS à 75 au boot ; il était 49 lors du contrôle précédent : non modifié par le correctif, à confirmer si ce n'est pas toi qui l'as réglé sur l'écran).
- `>spk.stats` → `frames=0 writes=0 errors=0 gaps=0 drops=0` (aucun son joué depuis le boot ; validation acoustique toujours en attente d'une réponse vocale réelle).

### Lag / charge (mesures fraîches, 78–79 pas/10 s)
- `rhythm 10s` : 77–79 pas/10 s (~7,8 Hz), interval p50 ≤ 128–136 ms, p95 ≤ 136–200 ms, max 160–202 ms ; `late(>150ms awake)` 1 hors initiative, **27** pendant l'initiative I07 ; `ring drops 0`, `input drops 0`, `core migrations 0`.
- `prof 10s` : coût par pas ≈ 0,3 ms seulement — obs3 ~60 µs, GHA ~55 µs, RLS ~165 µs (max ~838 µs). **La lenteur à 7,8 Hz n'est donc ni le calcul SNN ni les learners.**
- `tasks 1s` : `orbr/p4=55 %`, `swdraw/p3=35 %`, `lvgl/p5=19–21 %`, `lcd_send/p6=13–14 %`, `IDLE1=36–42 %`, `IDLE0=12–15 %`.
- `draw` : **77–79 images/10 s (≈7,8 i/s)**, `render avg=75–79 ms`, max 117 ms ; `scene=62–65 ms`, `cloud=4,2–4,8 ms`, `links=4,7–5,3 ms`, `anchors=1,2–1,5 ms`, `px/frame=32 ms`. La cible 25 i/s (40 ms) est dépassée par le seul rendu Orbe.
- `ui` : 156–158 ticks/10 s (≈15,8 Hz), intervalle moyen 63 ms, max 94–124 ms.
- `lcd_bands` : refresh 16,6 ms, bande UI ~3 ms, ~1 400/7 001 tenues pour le scan.
- Ressources : interne `115 K` libre, `min=111–113 K`, bloc `62 K`, DMA `108/62 K`, PSRAM `1 346–1 353 K` ; température 54–56 °C, batterie ~4 048–4 053 mV, `chg=1`.
- Initiative I07 à t=61,9 s : neurones 100 → **125** (SNN réveillé), `world skill` et `rls skill lag1=+0,54` bougent, puis retour progressif.

### Conclusion lag
Le goulot est le **rendu Orbe** (`scene` ~65 ms + mise à l'échelle ~32 ms par image, 55 % d'un cœur), pas le SNN ni le world model. Prochain gain mesurable : réduire `SF_N`/la grille ou déplacer le rendu (cache, rendu partiel, 12 i/s constant), puis éliminer les `late` pendant les initiatives (priorité/affinité).

---

## 11. Suite du 23/12 au soir — faces, cadence 10 Hz, charge UI, SNN/WM (binaire `a6474842…`)

### 11.1 Erratum du §10 (conclusion « lag »)
Le §10 concluait que le goulot était le rendu Orbe avec `sf_draw_` (blocs 4×4, ~62 ms de `scene`).
C'était vrai du binaire `0cb1…`. La suite a montré deux causes distinctes :
1. **La cadence des pas SNN** était bridée par la pose (`pose->t - last >= .099` sur des ticks UI à
   ~68 ms → 2 ticks = 136 ms → 7,8 Hz). Corrigé : le worker `orb_worker` possède son créneau de
   100 ms, la pose est publiée à chaque appel UI, `orb_active_step` est figé par pas et
   `orb_gov_cells` sert de plafond unique. Résultat : **100–101 pas/10 s, late 0**.
2. **La géométrie des faces** : `sf_draw_` (plans dérivants `sf_c`/`sf_b`, blocs 4×4, alpha
   d'arêtes incomplet) ne remplaçait pas fidèlement `facet()`. Les 11 faces sont redevenues
   l'isoèdre fixe de `shell.h`, le SNN ne modulant que la lumière (remplissage + arêtes).
   Coût : `faces` ≈ 8,1–8,3 ms/frame, `shape` ≈ 15–18 µs.

### 11.2 Charge UI au repos (5 i/s au lieu de 8)
`sf_governor()` fixe `sf_rest_us = 1/5 s` au repos (contre 1/8). Mesures COM7 idle 40 s :

| Indicateur | `ea10` (8 i/s) | `a647` (5 i/s) |
|---|---|---|
| `draw` images/10 s | 80–81 | 50 |
| `scale` | 138–145 ms/s | 95–97 ms/s |
| `ui` ticks/10 s | 140–145 (14 Hz) | 177–185 (18 Hz) |
| `ui` interval avg | 70–71 ms | 54–57 ms |
| `swdraw/p3` | 36,7–37,6 % + 10–12 % | 23,4–25,2 % + 7,5–7,9 % |
| `lvgl/p5` | ~23,4 % | 15,5–16,7 % |
| `lcd_send/p6` | ~14 % | 9,0–9,5 % |
| `orbr/p4` | 16–26 % | 14,5–14,7 % |
| `IDLE0/IDLE1` | ~36 % / ~35 % | 54–58 % / 55–56 % |
| `rhythm` | 100 pas, late 0 | 100–101 pas, late 0 |

Captures : `campaign-175c-ea10-2026-12-23.txt`, `campaign-175c-a647-2026-12-23.txt`.

### 11.3 SNN et world model
- **Au repos le SNN est muet par construction** : `obs3` potentiel 0,070, `rates=0`, aucun actif ;
  entrées constantes, pas de biais/bruit dans `orb_step`/`orb_current`. Le rendu ne fabrique ni
  spike ni croissance (règle propriétaire respectée). Conséquence : `faces wm pooled 0 moving`,
  `rls skill +0,000`.
- **En activité** (session `monitor-snn-wm`) : 125 neurones, `faces wm` pooled 11 moving
  gated +0,282, raw +0,454, linear −1,960, gate 0,28.
- **Métriques `faces wm`** : `raw` = modèle non porté vs persistance du taux (`Δ=0`) ; `gated` =
  modèle avec porte de confiance vs persistance ; `linear` = extrapolation linéaire du changement
  (`Δ_t = Δ_{t-1}`). Le libellé « vs persistence » du log est ambigu pour `linear` (à renommer).
- **`world skill`** : `1 − err_mix/err_hold` par canal (0..1) ; négatifs transitoires normaux
  (EMA 2 %, signal constant). Les canaux utiles ne se révèlent qu'en activité.

### 11.4 Profil `prof 10s`
En régime établi (`a647`, 20–30 s) : `obs3` 62–66 µs, `gha` 61–65 µs, `rls` 170–200 µs par pas,
`over512 = 0` pour les trois. Les pics initiaux (obs3 max 73 ms, `over512` 5–6) et les pics sous
charge `ea10` viennent du premier `obs3`, des logs `orb_ring_printf` inclus dans les fenêtres et de
la préemption. À isoler (fenêtre hors logs). Le calcul SNN/learners n'est pas le goulot.

### 11.5 Reste à faire
Voir `mesures/RAPPORT-SESSION-2026-12-23.md` §3 et `mesures/PLAN-2026-12-23.md` (P0 validation
visuelle/acoustique/activité, P1 SNN repos + libellés + pré-scale UI, P2 JEPA/GitHub/livraison).

