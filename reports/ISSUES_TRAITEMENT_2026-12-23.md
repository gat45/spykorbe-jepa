# Traitement des issues gat45/spykorbe (23/12/2026)

Réponses prêtes à poster, **pas encore postées**. Vérifié dans le code de la version flashée (`firmware-deux-personnalites`, binaire ea108d31) et sur la carte (COM7) sauf mention contraire. Binaire corrigé prêt, **non flashé** : 2023D6BF (`H:\memllm\.wsl-tmp\out-dp-shell\muse-gadget.bin`).

## #8 — Firmware 1.75C : chemins actifs JEPA, température, gouverneur, SNN
- **P0 JEPA neuronal : confirmé absent.** Seul `hwj_sample` est appelé (`muse_pixel.c:285`, `:521`) ; aucun `hwj_step`. Ce qui tourne est le modèle du monde adaptatif de `gov.h` (NLMS, 11 canaux). Proposition d'un vrai JEPA léger : `docs/PLAN_FUSION_SNN_JEPA_LLM_VOCAL_2026-12-23.md` §2.
- **P0 `hw_probe.h` : déjà corrigé dans l'arbre** : `temp_ok/batt_ok/rssi_ok`, horodatages `*_us`, `uninstall` si `enable` échoue (lignes 36‑60).
- **Constat supplémentaire** : sur la 1.75C, le code marqué « carte 1.8 » est compilé (`components/muse/CMakeLists.txt:514` définit `CONFIG_MUSE_BOARD_WAVESHARE_S3_18=1`). À garder en tête pour tout `#ifdef`.
- Reste : `gov_force` contre la garde thermique (P0), `sd_store.h` (P1, sans SD sur la 1.75C : `ORB_NO_SD=1`).

## #6 et #4 — Voix Muse faible et hachée
- **Chemin réel sur la 1.75C** : Muse (Wi‑Fi) → décodeur → `muse_spk_dsp` → I2S → ES8311 → ampli NS4150B → haut‑parleur. **Pas de Bluetooth classique** (l'ESP32‑S3 n'a que le BLE) : les preuves du M5Stick (÷4 = −12 dB, plafond 100 %) **ne s'appliquent pas** à cette carte.
- `muse_spk_dsp.c` est le traitement d'origine du SDK : passe‑haut **700 Hz**, compresseur −30 dBFS 4:1, +20 dB, limiteur −1 dBFS. Le passe‑haut à 700 Hz coupe le fondamental de la voix : candidat sérieux pour « voix faible et mince ». À mesurer avant de toucher.
- Reste, **avec toi pendant un appel Muse** : `spk.stats` (niveau, limiteur), comparaison passe‑haut 700 / 300 Hz au même volume 75, comptage des coupures. Muse est de nouveau joignable (`ws=up`).

## #3 — Roll‑JEPA multi‑étape
- Tests existants rejoués le 23/12 : `node scripts/build-orbe.cjs --check` OK (2 fichiers), `tests/config-contract.cjs` OK (9 invalides rejetés, déterministe), `tests/world-v2-and-io.cjs` OK (aller‑retour, 8 invalides rejetés).
- L'expérience n'est pas créée. Le plan « JEPA du Bleu » (encodeur partagé, cible EMA, têtes) en est la version carte, chiffrée à ~2,4 Kio et < 0,1 % CPU.

## #1 — Audit global
- Mesures carte faites : interne 115 Kio (min 111), PSRAM libre 1 354 Kio, 81 images/10 s, rendu 34 ms.
- Budget d'un micro‑LLM chiffré (plan §1) : ≤ 0,26 M paramètres en PSRAM, ≤ 2 M en flash sans changer la table ; davantage (modèles PLE ~14 Mo) seulement avec une partition dédiée.
- Le reste (protocole sémantique, corpus français, comparaison LIF/ALIF…) est du travail côté PC, non commencé ici.

## #2 — Carte 1.8 (COM6)
- Non traitée : la carte 1.8 n'a pas été branchée pendant cette session.

## #5 — Sécurité GitHub
- Réglages (rulesets, secret scanning) : nécessitent le propriétaire dans l'interface GitHub (l'API a répondu 403/404/422 à l'autre agent).
- Vérifié localement : aucun vrai jeton dans le dépôt (seulement des jetons de test `mgst_FAKE…`, `mgst_YOUR_TOKEN`), mot de passe Wi‑Fi vide dans les `sdkconfig`. `.agentschat/` et `.moltbook/` (identifiants) n'étaient pas ignorés : corrigé.

## #7 — Architecture SNN/JEPA côté PC (`spykorbe/`)
- Hors firmware ; non traitée dans cette session.

## #11 — Jev local
- Jev est un service commercial distant (pas de poids locaux) : rien à mettre sur la carte. La tête de décision locale envisagée rejoint le micro‑modèle du plan §1.
