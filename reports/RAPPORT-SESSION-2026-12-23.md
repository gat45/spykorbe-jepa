# Rapport de session — SpykOrbe 1.75C (23/12/2026, soir)

Cible : Waveshare ESP32‑S3‑Touch‑AMOLED‑1.75C, port COM7, PSRAM 8 Mo.
Dernier binaire flashé : `a6474842d6f87bf439111f8d3c1d49742f65f4ba1ab02bb946b9c5bd4c583ab1`
(2 691 072 o, flash `0x20000`, « Hash of data verified », hard reset).
Captures : `campaign-175c-0cb1-2026-12-23.txt`, `…-6d4b-…`, `…-ea10-…`, `…-a647-…`, `monitor-snn-wm-2026-12-23.txt`.

## 1. Corrections appliquées

### 1.1 Les 11 faces redeviennent l'isoèdre propre (`scene.h`)
- `facet(core, f, 0/1)` est de nouveau utilisé pour dessiner les 11 faces du solide fixe de `shell.h`
  (aires égales 0,7789, 18 sommets, 27 arêtes), tourné par `shell_R`. Plus de dérive `sf_c`/`sf_b`,
  plus de blocs 4×4, plus de faces arrière rasterisées à tort.
- Le SNN ne module plus que la **lumière** : remplissage avant `34+36·√rate`, arrière `17`,
  arêtes avant `184+100·√rate+50·surprise`, arrière `66+30·surprise`.
- Le gouverneur `sf_governor()` est conservé (cadence + plafond `orb_gov_cells`), compteurs
  `orb_sec_us[7]` (faces) et `[8]` (gouverneur).
- Coût mesuré : `faces` ≈ **8,1–8,3 ms/frame**, `shape` ≈ 15–18 µs (contre 13–16 ms avant).

### 1.2 Cadence SNN 10 Hz autonome (déjà en place, validée ici)
- `orb_worker` possède son créneau de 100 ms (file profondeur 1, `xQueueOverwrite`), la pose est
  publiée à chaque appel UI ; `orb_active_step` figé par pas ; plafond `orb_gov_cells` unifié.
- Résultat : **100–101 pas/10 s**, p50/p95 ≤ 104 ms, **late = 0**, ring/input drops 0, migrations 0
  (contre 70–81 pas/10 s et 6–27 late avec le binaire `0cb1`).

### 1.3 Charge UI au repos : 8 → 5 images/s (`sf_governor`)
- `sf_rest_us = 1000000/5` quand la surprise est basse (repos), au lieu de `/8`.
- Effet mesuré (idle 40 s) :

| Indicateur | `ea10` (repos 8 i/s) | `a647` (repos 5 i/s) |
|---|---|---|
| `draw` | 80–81 images/10 s | 50 images/10 s |
| `render avg` | ~32 ms | ~32 ms |
| `scale` | 138–145 ms/s | 95–97 ms/s |
| `ui ticks/10 s` | 140–145 (14 Hz) | 177–185 (18 Hz) |
| `ui interval avg` | 70–71 ms | 54–57 ms |
| `swdraw/p3` | 36,7–37,6 % + 10–12 % | 23,4–25,2 % + 7,5–7,9 % |
| `lvgl/p5` | 23,4–23,5 % | 15,5–16,7 % |
| `lcd_send/p6` | 14,0–14,1 % | 9,0–9,5 % |
| `orbr/p4` | 16–26 % | 14,5–14,7 % |
| `IDLE0` / `IDLE1` | ~36 % / ~35 % | 54–58 % / 55–56 % |
| `rhythm` | 100 pas, late 0 | 100–101 pas, late 0 |

Le cœur UI passe de ~85 % d'occupation à ~60 %, avec 18 Hz de rafraîchissement UI et toujours
aucun retard de pas SNN.

## 2. Analyse demandée : SNN, world model, `faces wm`, `prof`

### 2.1 SNN silencieux à l'arrêt : comportement structurel, pas une panne
- Au repos (`a647`, `ea10`) : `obs3` → `potential=70` (0,070), `rates` 11×0, bitmap actifs vide,
  `neurons: 100`, `rhythm` stable.
- Cause : pas de biais ni de bruit dans `orb_current`/`orb_step` ; les entrées (voix, pose, mode)
  sont constantes, le réseau n'a rien de nouveau à propager. `orb_on` laisse les cellules au repos
  (`v=0`) sans spike.
- `faces wm … pooled 0 moving` en découle : sans changement de taux, `fwm.perr=0` et aucun canal
  n'est évalué.
- En activité (session précédente, `monitor-snn-wm`) : 125 neurones, `faces wm` pooled 11 moving
  gated **+0,282**, raw **+0,454**, linear **−1,960**, gate 0,28 ; `world skill` canal 3 +0,40,
  canal 5 +0,23, canal 6 +0,07.
- Décision à prendre (P1-1 du plan) : acter le silence au repos, ou ajouter une veille bornée
  (jamais de spike/growth inventé côté rendu, règle propriétaire respectée).

### 2.2 Signification exacte des métriques `faces wm`
- `raw` : erreur du modèle NLMS non porté, comparée à la **persistance du taux** (`Δ=0`).
- `gated` : erreur du modèle avec porte de confiance (`surprise` fondée sur `eg`), vs persistance.
- `linear` : extrapolation linéaire **du changement** (`Δ_t = Δ_{t-1}`), pas persistance du taux.
  Les taux du SNN étant oscillants/bruités, cette base est très mauvaise (−1,96) : ce n'est pas un bug,
  mais le libellé du log « vs persistence » est trompeur (P1-2).

### 2.3 `world skill` (11 canaux matériels)
- `wm.skill[j] = 1 − err_mix/err_hold` avec `err_mix` = erreur EMA du prédicteur retenu (`next`).
- Au repos, les canaux constants (`us`, `int`, `blk`, `psram`, `rssi`…) donnent 0 ; `tx`/`lag`
  peuvent afficher −0,25/−0,02 ou +0,34/+0,49 de façon transitoire car le mix est choisi sur des
  EMA lentes (2 %). Aucune anomalie de calcul relevée ; amélioration possible : afficher `err_cand`
  ou masquer sous `seen` faible (P1-5).

### 2.4 `prof 10s` et pics `over512`
- Coût par pas en régime établi (`a647`, 20–30 s) : `obs3` ~62–66 µs (max 457–461), `gha` ~61–65 µs
  (max 94–330), `rls` ~170–200 µs (max 422–424), **`over512 = 0`** pour les trois.
- Le premier bilan 10 s (`obs3` max 73 ms, `over512=5–6`) et les pics initiaux viennent de la
  première construction/copie de `obs3`, des logs et de la préemption ; les pics restants sous
  charge (binaire `ea10`) disparaissent quand la charge UI baisse (`a647`).
- Les fenêtres mesurent encore les impressions (log RLS 10 s, `orb_ring_printf`) : à isoler (P1-3).

## 3. Ce qui manque encore (résumé)

Voir `PLAN-2026-12-23.md` pour le détail et les critères d'acceptation.
- **P0** : contrôle visuel des faces, campagne activité/voix sur `a647`, validation acoustique réelle
  du gain (volume utilisateur inchangé), #4/#6 non-régression voix native, API locale sur carte.
- **P1** : décision SNN au repos, libellé `faces wm`, profil hors logs, pré-scale UI 448×448
  (~14 % de cœur déplaçable), formule `world skill`.
- **P2** : JEPA neuronal hors chemin actif, Roll-JEPA #3, WeightBank #10, Settings GitHub manuels,
  `UnicodeEncodeError` discover Windows, politique `.gitignore` sur `preuves/bin`, push branche.
- **Bloqué externe** : Muse distant HTTP 502 (`bleu.notes`/`evergost.consult`), Wi‑Fi intermittent.

## 4. Preuves et fichiers

- Sources actives WSL `spykorbe-perso/esp32` : `components/muse/avatar/{scene.h,gov.h,cortex.h,muse_pixel.c}`.
- Livrable : `projet/firmware/esp32s3-175/firmware-deux-personnalites/firmware/components/muse/avatar/scene.h`,
  `preuves/bin/muse-gadget.bin` (`a6474842…`), `preuves/sha256sums.txt`.
- Mesures : `campaign-175c-{0cb1,6d4b,ea10,a647}-2026-12-23.txt`, `monitor-snn-wm-2026-12-23.txt`.
- Rapports : `audit-approfondi-2026-12-23.md` (§11 ajouté), `correctifs-issues-2026-12-23.md`,
  ce rapport et `PLAN-2026-12-23.md`.
