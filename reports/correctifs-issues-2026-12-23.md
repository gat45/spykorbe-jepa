# Correctifs et vérifications des issues #1–#11 — 23/12/2026

Build 1.75C actif (`MUSE_WAKEWORD=1 tools/muse/board.sh build s3`, SDK dfff3ea5) :
- taille : 2 691 072 octets
- SHA-256 : `65ce0dd0421d44296d629e075420723ca3db7ae6d70827e81445b4dfdb053c4f` (build final : chaîne de gain haut-parleur activée sur 1.75C, volume utilisateur inchangé)
- Taille : 2 691 072 octets.
- binaire copié dans `preuves/bin/muse-gadget.bin`, `preuves/sha256sums.txt`, `E:\temp\opencode\muse-gadget.bin`, `H:\memllm\.wsl-tmp\out-dfff-cr\muse-gadget.bin`.
- Flashé sur COM7 le 23/12/2026 à 0x20000 : `Hash of data verified`, hard reset.
- Contrôle série après flash : boot OK (ES8311/ES7210), commandes console `>spk.status` (volume=49 saved=49), `>spk.stats` et `>audio.stats` OK, `>orb.status` JSON complet (`temp_ok=1`, `temp_age_ms=337`, `batt_ok=1`, `rssi_ok=1`, `motion=-1`, `sd_drops=0`, `sd_busy=0`), `>bleu.status` OK.
- Aucun commit, aucun push.

## Issue #8 — Firmware JEPA / température / gouverneur / SNN

- `jepa_hw/hw_probe.h` : validité et âge des mesures (`temp_ok`, `temp_age_ms`, `batt_ok/batt_us`, `rssi_ok/rssi_us`), uninstall si l'activation de la température échoue, `motion` copié uniquement si `muse_motion_accel` réussit, repli `{0,0,0}`.
- `jepa_hw/gov.h` : température périmée (>10 s) refusée, batterie/RSSI invalides refusés, `hot` conditionné à `temp_ok`, plancher de sécurité `if ((hot||low) && want<1) want=1` (le forçage normal/cells ne contourne plus la protection), JSON `orb.status` enrichi (`temp_ok`, `temp_age_ms`, `batt_ok`, `rssi_ok`, `sd_drops`, `sd_busy`).
- `jepa_hw/jepa_hw_infer.h` : rejet des entrées/écarts-type non finis ou trop faibles avec reset propre, contrôle de finitude sur embeddings/surprise, `hwj_norm` renvoie un statut, reset sur NaN/gap.
- `jepa_hw/sd_store.h` : compteurs `sd_drops`, `sd_busy`, `sd_alloc_fail`, `sd_io_err`, double tampon PSRAM alloué une fois (plus de `malloc` 8 Kio par flush), `sd_len` lu sous mutex, `fflush`/`fsync` vérifiés. Sur 1.75C `ORB_NO_SD=1` : ce chemin SD n'est pas compilé (état en NVS), conforme au BSP sans microSD.
- `avatar/muse_pixel.c` : compteur `orb_in_drop` (poses écrasées avant consommation, file profondeur 1), affiché dans la ligne `rhythm 10s` à côté des pertes d'anneau.
- Vérifié par grep : aucun appel `hwj_step` dans le chemin actif (`muse_pixel.c` n'utilise que `hwj_sample`) ; le JEPA neuronal reste hors du chemin actif.
- Compilation 1.75C réussie.

## Issue #5 — Sécurité GitHub

- Alertes vulnérabilités + security updates automatiques activées via API (204).
- `SECURITY.md` ajouté (versions supportées, signalement privé, périmètre, bonnes pratiques).
- `.github/dependabot.yml` ajouté (npm, pip, github-actions ; hebdomadaire).
- `package-lock.json` généré ; workflow passé à `npm ci --ignore-scripts --no-audit --no-fund`.
- Actions épinglées par SHA : checkout `11d5960a…` (v4), setup-node `49933ea5…` (v4), setup-python `a26af69b…` (v5), upload-artifact `ea165f8d…` (v4).
- Workflow exécute les nouveaux tests Python (`test_native_s3`, `test_jev_head`, `test_cortex_incremental`).
- Limites : dépôt privé, `private-vulnerability-reporting`/`secret-scanning` indisponibles (404/422), protection `main` via API refusée (403) → à configurer dans Settings ; `torch` CPU toujours non épinglé dans le workflow pour éviter un échec de résolution.

## Issues #4 / #6 — Audio Muse 1.75C

- Chemin actif identifié (1.75C, `CONFIG_MUSE_BOARD_WAVESHARE_S3_175C=y`, `CONFIG_HOMEHUB_VOICE` non activé) : client musegadgets → BLE (`mg_ble.c` player) → décodage 16 kHz mono → FIFO → rééchantillonnage → `mg_boost` (inactif sur 1.75C car `speaker_boost_db10=0`) → pas de `speaker_speech_chain` → `muse_audio_write_chained` → I2S/ES8311 (courbe volume −38…+12 dB, déjà relevée de +12 dB).
- `voice.c` (M5Stick Plus2, `/4` = −12,04 dB) et `headset.c` ne sont **pas** compilés sur la cible 1.75C ; l'atténuation −12 dB n'est donc pas active par ce chemin.
- Instrumentation ajoutée : `muse_audio_stats_t` (`frames`, `writes`, `errors`, `gaps`, `drops`, `peak_dbfs`, `rms_dbfs`) dans `muse_audio.h/.c` ; commande console `spk.stats` et alias `audio.stats` (`bleu.c`) imprimant les statistiques et, si `CONFIG_MUSE_GADGET_BLE_AUDIO=y` (non activé dans ce build wakeword), `mg_ble_call_stats` (`play`, `stream`, `underruns`, `depth_ms`, `silence_ms`, lien, intervalle, mode). Aucune allocation bloquante ni log par échantillon.
- **Gain (23/12, demande « corrige le son, le gain, pas le volume »)** : `board_waveshare_s3_175c.c` active `.speaker_speech_chain = true` (comme la 1.8 et la Mosaico). La chaîne fixe (`muse_spk_dsp.c`) s'applique au flux vocal actif (`muse_audio_write` → `muse_spk_chain_run`) : passe-haut 700 Hz, compresseur −30 dBFS 4:1 (+20 dB de makeup), limiteur −1 dBFS. Le volume utilisateur n'est pas touché (`volume=49 saved=49`). Réglable à chaud par `>spk.dsp=on|off|HPF,THR,RATIO,MAKEUP` (persisté en NVS). Contrôle après flash : `>spk.dsp?` → `on: high-pass 700 Hz ... makeup +20.0 dB, limiter -1.0 dBFS`, `>spk.status` → volume=49 inchangé, `>spk.stats` OK (`errors=0`). Validation acoustique à l'oreille/au sonomètre restant à faire sur une réponse réelle.
- Restent à faire (validation matérielle) : mesure réelle avant/après sur même flux, même volume, A/B boost/chaîne, et non-régression #4.

## Issue #7 — Contrats SNN/JEPA

- Nouveau contrat natif ESP32-S3 : `spykorbe/body/native_s3.py` (`parse_hwj`, disponibilité par canal, `None` si capteur absent/invalide, source `native:s3:esp32s3-175c`) + tests `spykorbe/tests/test_native_s3.py`.
- Tests état incrémental/parité/reset : `spykorbe/tests/test_cortex_incremental.py`.
- Les anciens checkpoints/contrats Hexora ne sont pas modifiés.

## Issue #11 — Tête décisionnelle Jev locale

- `spykorbe/cognition/jev_head.py` : calibration de Platt déterministe, seuil F1 choisi sur la calibration uniquement, bande d'abstention, métriques F1/Brier/ECE/couverture/risque ; validation des entrées (non finis, labels non binaires, longueurs).
- Tests `spykorbe/tests/test_jev_head.py` : réduction Brier/ECE sur split séparé, arbitrage couverture/risque, rejet des entrées invalides. 12 tests verts.

## Issue #3 — Roll-JEPA multiétape

- Non commencé : expérience isolée et banc comparatif restent à réaliser.

## API locale — option activable (23/12, après build 65ce)

- Constat : `main/notes.c` initialisait `s_api = true` (API locale active par défaut, seule la clé Bearer protégeait).
- Correctif : `s_api = false` dans les 4 copies (`spykorbe-perso`, `try-dfff`, `bleu/notes.c`, `firmware-deux-personnalites`). Activation explicite : `>api.on|off`, outil Muse `bleu.api`, NVS `bleu/api`.
- `api_bleu.py` : contrôle fail-closed (`tune.list` doit répondre `api=1`, sinon refus de tout sauf `bleu_status`), horloge monotone, volume entier strict.
- Test ajouté : `muse-evergost/test_api_bleu.py` -> PASS (fail-closed coupée/muette/sans drapeau, 9 entrées invalides refusées, aucun `git_note` sans `--git`).
- Build non flashé : `0cb11c90319322bea4e7944f7cf32f7bc7dcf946902e8ff5be8ab531aeff2f46` (2 691 072 o). La carte reste sur `65ce0dd0…053c4f` tant que ce build n'est pas flashé.
- Rapport détaillé : `mesures/audit-approfondi-2026-12-23.md`.

- **Mise à jour 23/12 (flash effectué sur accord « go »)** : build `0cb11c90319322bea4e7944f7cf32f7bc7dcf946902e8ff5be8ab531aeff2f46` flashé sur COM7 (`Hash of data verified`). Vérifié sur carte : `api=0` au boot, `api.on` → `api=1`, `api.off` → `api=0` ; `spk.dsp?` actif ; `spk.status` volume=75 saved=75 ; `spk.stats` sans erreur. Capture : `mesures/campaign-175c-0cb1-2026-12-23.txt`. Livrable `preuves/bin/muse-gadget.bin` et `sha256sums.txt` mis à jour.
