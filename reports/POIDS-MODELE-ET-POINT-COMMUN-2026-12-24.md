# Tous les poids du modèle, et ce que le SNN, le modèle du monde, le JEPA et le LLM ont en commun

Date : 24/12/2026. Sources : firmware 1.75C (`spykorbe-jepa`, commit `86d4170`, synchro `spykorbe` `725eea3`) et dossier `Spykorbe_Correctifs_et_Essais.zip` + PDF `Spykorbe_Parole_JEPA_S3.pdf`.
Aucun flash effectué. Les comptes de poids ci-dessous sont ceux des en-têtes réellement compilés, pas des ordres de grandeur.

---

## 1. Inventaire détaillé des poids

### 1.1 SNN — cortex (`components/muse/avatar/model.h`, `cortex.h`, `pop.h`)

**Réseau entraîné (en dur dans `model.h`, 200 neurones, 11 faces) :**

| Élément | Taille | Rôle |
|---|---|---|
| `orb_offset[201]` | 201 uint16 | Fan-in cumulé par neurone (0 → 1000) |
| `orb_source[1000]` | 1000 uint8 | Source de chaque synapse récurrente |
| `orb_face[200]`, `orb_kind[200]`, `orb_decay[200]` | 200 chacun | Face (0..10), type (0..3), décroissance |
| `orb_pos[600]` | 600 int8 | Positions d'affichage des 200 neurones |
| **Poids du cortex** | **1 800 poids** | 800 entrées (4 par neurone) + 1 000 récurrents |
| Banques quantifiées | 2 bits : 225 uint16 = 450 o · 4 bits : 450 uint16 = 900 o · 8 bits : 900 uint16 = 1 800 o · 16 bits : 1 800 uint16 = 3 600 o | **6 750 o** au total, les 4 précisions coexistent en flash |
| `orb_q16` / `orb_q8` / `orb_q4` / `orb_q2` | 1 800 poids chacune | Chaque neurone choisit sa précision (`precision`), le module sonde 1/5 des cellules par pas et bascule INT2↔4↔8↔16 selon l'erreur vs la banque INT16 |
| `orb_decay` × 0,01 | facteur de fuite | `orb_kind` 0/1 intègre-feu, 2/3 résonateurs |
| `ORB_SCALE` | 0,549607192 | Échelle INT16 (repliée /32767 pour l'unité) |

**Lecture / apprentissage en ligne (`OrbNet`, `cortex.h`, 2 réseaux `net[2]` ; `ORB_RLS38 = 0` par défaut) :**

| Élément | Taille | Rôle |
|---|---|---|
| `w[4][16]` | **64 poids float32** | Lecture des 11 taux de faces + entrées → 4 sorties (prédictions des 4 prochains taux / 4 canaux) |
| `last/trend/mean/residual[4]`, `error[4][5]`, `recall[4]`, `history[16][4]` | ~124 floats | Suivi d'erreur, mémoire courte |
| Variante `ORB_RLS38=1` (non active) | `w[4][38]` = 152 + covariance `ORB_TRI` = 741 floats | Moindres carrés récursifs avec oubli 0,998 |

**Population (`pop.h`, 50..8000 neurones, plafond réel mesuré) :** aucun poids nouveau entraîné ; les blocs > 200 clonent les motifs entraînés avec ±25 % (hash déterministe `orb_w16_clone`), 1 synapse sur 4 relie le bloc précédent. Précision mixte choisie à chaque reconstruction (INT16/8/4/2, échelle unique). La lecture (64 poids) est transportée telle quelle quand `n` change.

**État des cellules :** `OrbCell cells[300]` (v, a, x, y, refractory, spike, precision, stable) — état, pas poids.

> **Total SNN entraîné : 1 800 + 64 = 1 864 poids** (≈ 7,5 Ko en float32 équivalent ; 6,75 Ko de banques + 256 o de lecture). Les poids du cortex sont **figés** sur carte ; seul le readout apprend (RLS/NLMS) et la précision des banques s'adapte.

### 1.2 Modèle du monde matériel (`components/muse/avatar/gov.h`, `forecast.h`, `conscience.h`)

**`OrbWorld` (gouverneur, dans `gov.h`) — 11 canaux :** 0 coût pas (µs), 1 RAM interne libre, 2 plus grand bloc, 3 PSRAM libre, 4 RSSI Wi‑Fi, 5 paquets reçus, 6 envoyés, 7 retard d'ordonnancement, 8 température, 9 batterie, 10 mouvement.
**Entrée `WM_X = 16 + 2×11 = 38` :** biais, 11 taux de faces du SNN, 4 valeurs de pose, 11 canaux maintenant, 11 variations.

| Poids | Taille | Rôle |
|---|---|---|
| `w[11][38]` | **418** | Prédicteur NLMS par canal (`orb_lr_wm = 0,1`) |
| `a[11][5]` + `lag[11][4]` | 55 + 44 | AR(4) sur les variations propres du canal |
| `wm_mu[11]`, `wm_merr[11]` | 22 | Référence « moyenne » (`>w.*` réglables) |
| `err[11][3]`, `guess[11][3]`, `skill[11]`, `err_mix[11]`, `cand[11]`, `err_cand[11]` | ~102 | Mélange des 3 candidats (hold, NLMS, AR), score avant apprentissage |

**`OrbForecast` (`forecast.h` v2, 3 ressources) :** `w[3][19]` = **57** + `a[3][5]` = **15** = **72 poids** ; `pick[3]`, erreurs.
**`OrbConscience` (`conscience.h`) :** `W[11][23]` = **253 poids** (auto-prédiction des 11 taux : `[r(11), Δr(11), biais] → r(t+1)`), `hist[50][11]` = 550 floats d'historique, `trait[11]`, `mu[11]`.

> **Total famille « modèle du monde » : 418 + 55 + 253 = 726 poids** (+72 si `forecast.h` v2 est compilé à côté). Tout est en float32 en PSRAM.

### 1.3 JEPA du Bleu (`components/muse/avatar/bleu_jepa.h`)

`BJ_X = 26` canaux (11 faces SNN + 11 matériels + 4 traces de conversation Muse : entendu, réponse, fin, erreur), `BJ_Z = 8` latent, `BJ_U = 11` (latent 8 + biais + x_j(t) + x_j(t−1)).

| Poids | Taille | Mise à jour | Rôle |
|---|---|---|---|
| `E[8][26]` | **208** | GHA de Sanger, η = 1e‑3 | Encodeur latent (8 axes, init déterministe `((i·7+j·3)%5−2)·0,1`) |
| `Et[8][26]` | **208** | EMA τ = 0,99, sans gradient | Cible lente (stop-gradient) |
| `P[8][9]` | **72** | NLMS η = 0,05 | Prédicteur latent `z(t) → z_cible(t+1)` |
| `H[26][11]` | **286** | NLMS η = 0,05 | Têtes : `[z(t), 1, x_j(t), x_j(t−1)] → x_j(t+1)` pour chacun des 26 canaux |
| `mu[26]`, `var[26]` | 52 | EMA 0,01 | Normalisation en ligne |
| **Total appris** | **774 poids** | | **+ 52 stats = 826 floats = 3 304 o** persistés (`BleuJepaAcquis`, tient dans `BLEU_JEPA_MAX`) |
| Runtime (`BleuJepa`) | `xp/xpp[26]`, `zp[8]`, `eh/ep/em[26]`, `zvar[8]`, `e_lat`, `surprise`, `hist`, `n_boot` | | ~3,8 Ko en PSRAM (`EXT_RAM_BSS_ATTR`) |
| Second buffer `bj_buf` | 3 304 o | | Échange avec la tâche du journal (copie atomique, CRC) |

Score : `gain = 1 − Σ err_tête / Σ min(err_persistance, err_moyenne)` ; erreurs prises **avant** l'apprentissage du pas ; `surprise = sqrt(err_latente)`. **Coût ≈ 774 MAC par pas** (416 pour E+Et, 72 pour P, 286 pour H).

### 1.4 LLM embarqué (pack flash `files`, `main/llm/llm_poids.h`, `orbe_engram.h`)

**Transformer P4 :** V = 1024, T = 64, D = 96, L = 3, H = 4, HD = 24, F = 192, Q8 par ligne/tenseur.

| Bloc | Poids (int8) | Échelles float32 |
|---|---|---|
| `TR_WTE[1024×96]` (embedding, partagé avec la sortie) | 98 304 | 1 024 |
| `TR_WPE[64×96]` (position) | 6 144 | 64 |
| 3 × couche : WQ, WK, WV, WO (4×96×96) | 36 864 / couche | 4×96 = 384 |
| 3 × couche : W1 (96×192), W2 (192×96) | 36 864 / couche | 96 + 192 |
| 3 × couche : LN1g/b, LN2g/b, B1, B2 | 96×4 + 192 + 96 = 672 / couche | 6 scalaires |
| LN finale (g, b) | 192 | 2 |
| **Sous-total Transformer** | **327 840 int8** | **3 124 float32 (12 496 o)** |

**Engram P4 (mémoire de 3-grammes conditionnelle) :** table 4096×96 = 393 216, gate 96×96 = 9 216, gate_b 96, proj 96×96 = 9 216 → **411 744 int8** + 4 échelles = **411 760 o**. Table lue en flash par ligne de 96 o ; gate/proj en PSRAM.

> **Total LLM : 739 584 poids int8 + 3 128 float32 = 752 096 o ≈ 734,5 Kio** (332,4 Kio Transformer + 402,1 Kio Engram). **Aucun apprentissage sur carte** : poids figés dans le pack flash.

**Adaptateurs hors carte (`outils/experts/apprend_parler.py`, sauvegarde `.npz`) :** socle Q8 figé + `b[V]`, `U/W` de rang R, `Wctx[22×V]` = **41 472 paramètres** entraînés (AdamW) ; état de contexte 22 dims = 8 JEPA + 11 faces + surprise + skill + potentiel. Non chargés par le firmware aujourd'hui (pas de chargeur carte).

### 1.5 Banc de simulation (dossier ZIP fourni)

| Fichier | Poids | Détail |
|---|---|---|
| `W_demo.npy` | **4 096 float32** (16 384 o) | Matrice W 64×64 : courant des neurones IF **et** lecture des traces ; min −0,368, max +0,212, moyenne 0,0016, écart-type 0,056 |
| copie lente `slow` | 4 096 float32 (16 384 o) | Cible JEPA, EMA 0,01 de W |
| codes d'entrée | déterministes (hash) | 4 rôles : HEAR, EXPECT, SAY, LANG |

Résultats (`imitation.txt`, 10 graines) : erreur de rappel 0,0379 ± 0,0070 avec JEPA vs 0,0337 ± 0,0062 sans (JEPA meilleur sur 3/10) ; gain latent +0,890 (puis −0,954 en ordre inversé) ; rang de participation 2,58 ; choix parmi 32 gestes 0,0672 → 0,1075 (+60 %) → **le JEPA prédit l'erreur, l'inverse choisit le geste**.
`audit.txt` : sur 4 996 pas, `P` nul laisse le gain des têtes identique (0,99952) et l'erreur latente passe de 0,198297 à 0,494961 → le score affiché ne mesure pas P. `intention.txt` : coût 0,0383 (avec contexte+question) vs 0,0817 (sans contexte) vs 0,0708 (sans question).

### 1.6 Ce qui n'est PAS un poids

- **PicoTTS** : deux ressources fixes `fr-FR_ta.bin` (381 936 o) + `fr-FR_nk0_sg.bin` (833 236 o) = 1 215 172 o, tables de synthèse, pas de réseau appris.
- **Banque de voix pré-rendue** : 280 phrases, 8,86 Mo (IMA‑ADPCM), données audio, pas des poids.
- **Savoir / références** : `savoir.h` (71 fiches), `refs_annees.h` (72 entrées) = texte indexé (RAG), pas des poids.
- **État vivant** (`vivant.h`, 2 emplacements `0xF80000`) : sérialise l'état appris (cortex, world, JEPA, population), ce n'est pas un modèle séparé.

### 1.7 Récapitulatif

| Bloc | Poids appris | Précision | Où | Apprentissage carte |
|---|---|---|---|---|
| SNN cortex | 1 800 | INT2/4/8/16 (4 banques) | flash (model.h) | figé ; précision adaptative |
| SNN lecture `OrbNet` | 64 (×2 réseaux) | float32 | RAM | RLS en ligne |
| Monde `OrbWorld` | 473 (418+55) | float32 | PSRAM | NLMS en ligne |
| Conscience | 253 | float32 | PSRAM | NLMS en ligne |
| Forecast (option) | 72 | float32 | PSRAM | NLMS en ligne |
| JEPA | 774 (+52 stats) | float32 | PSRAM + flash journal | GHA + NLMS en ligne |
| LLM Transformer | 327 840 | int8 + 3 124 échelles | flash `files` | figé |
| Engram P4 | 411 744 | int8 + 4 échelles | flash + PSRAM | figé |
| Adaptateurs PC | 41 472 | float32 `.npz` | PC | hors carte |
| **Total appris sur carte** | **≈ 3 436** | mixte | | oui |
| **Total figé embarqué** | **739 584 int8 + ~3 180 float32** | Q8 | flash | non |
| Banc simulation | 4 096 (+4 096 cible) | float32 | PC | gradient approché |

---

## 2. Ce que le SNN, le modèle du monde, le JEPA et le LLM ont en commun

### 2.1 Le vrai socle commun : les 11 taux de faces
Les 11 taux de faces du SNN sont la **modalité partagée** :
- sortie du SNN (comptage d'impulsions par face) ;
- entrée du modèle du monde (`wm_step`, canaux 1..11 sur 38) ;
- entrée du JEPA (canaux 0..10 sur 26) ;
- entrée de la conscience (`W[11][23]`) et de `forecast` (11 sur 19) ;
- les 4 canaux de conversation complètent le JEPA (26 = 11 + 11 + 4) ;
- l'adaptateur PC ajoute ces 11 faces à l'état de 22 dims.
**Aucun autre bloc n'est partagé par les quatre.**

### 2.2 Les 11 canaux matériels : le modèle du monde est un cas particulier du JEPA
- Le modèle du monde prédit les **11 canaux matériels** (µs, RAM, bloc, PSRAM, RSSI, rx, tx, retard, température, batterie, mouvement).
- Le JEPA prédit **26 canaux** = 11 faces + **ces mêmes 11 canaux matériels** + 4 traces de conversation, via ses têtes `H[26][11]`.
- Les deux utilisent la même référence : comparer l'erreur à la **persistance** (dernière valeur) et à la **moyenne** (0 après normalisation), erreur mesurée **avant** la mise à jour, avec un mélange par canal.
- Le modèle du monde est donc le JEPA « sans latent » (prédiction directe NLMS + AR4 par canal) ; le JEPA ajoute l'encodeur GHA 8 axes, la cible lente `Et` et le prédicteur latent `P`.
- Nuance mesurée : sur le banc, le gain affiché par les têtes ne dépend pas de `P` (`audit.txt` : gain 0,99952 avec P nul) ; `P` ne change que l'erreur latente (0,587→0,495 sur sinusoïdes, 0,198→0,495 dans l'audit). D'où : renommer le score `gain_tetes` et mesurer `P` à part.

### 2.3 Même règle d'apprentissage (sauf le cortex SNN)
Tous les blocs qui apprennent en ligne utilisent un **LMS normalisé (NLMS)** avec erreur avant mise à jour, sans rétropropagation, sans Adam :
- JEPA `P`, `H` : η = 0,05 ;
- `OrbWorld.w` : η = 0,1 ; `OrbForecast` : 0,12 ;
- `OrbConscience.W` : NLMS 11×23 ;
- lecture SNN : RLS/NLMS (variante `ORB_RLS38`).
Le cortex SNN est l'exception : poids **pré-entraînés figés** ; seul le readout apprend. Le banc proposé (un seul W pour HEAR/EXPECT/SAY/LANG) va plus loin : **une seule matrice 64×64** sert au courant ET à la lecture, avec gradient approché sur le taux — c'est le seul endroit où un poids est réellement partagé entre plusieurs tâches.

### 2.4 Même paradigme : prédire le pas suivant et se noter contre la persistance
- SNN readout : prédit 4 sorties à partir des taux + entrées ;
- Monde : prédit 11 canaux matériels (`hold` vs NLMS vs AR4) ;
- Conscience : prédit ses propres 11 taux (`self_skill` vs persistance vs moyenne) ;
- JEPA : prédit 26 canaux et un latent 8D ;
- LLM : prédit le token suivant (mais hors ligne, non appris sur carte).
Tous partagent la même triade de mesure : **erreur, référence naïve, surprise = erreur / erreur courante**.

### 2.5 Goulots d'étranglement — des dimensions différentes, pas de poids communs
| Bloc | Entrée | Latent / cache | Sortie |
|---|---|---|---|
| SNN | 4 entrées + 1 000 synapses | 11 taux de faces | impulsions |
| Monde | 38 (biais, 11 taux, 4 pose, 11 canaux, 11 Δ) | 11 canaux (pas de latent) | 11 canaux suivants |
| JEPA | 26 | **8 axes** (`z`) | 26 canaux + 8 latents |
| LLM | tokens (V = 1024) | **96 dims** (embedding, Engram 96) | logits V |
Il n'y a **aucune matrice de poids partagée** entre SNN, monde, JEPA et LLM dans le firmware. Le lien est :
- interface (11 taux, 11 canaux, 4 traces de conversation) ;
- même famille d'algorithme (NLMS, EMA, erreur avant apprentissage) ;
- même mécanisme de sauvegarde/restauration (état vivant, journal 2 secteurs, CRC) ;
- alignement **seulement hors carte** par adaptateurs : `Wctx[22×V]` (22 = 8 JEPA + 11 faces + surprise + skill + potentiel) et, dans le banc, un W unique avec codes de tâche.

### 2.6 Quantification et mémoire
- SNN : seule partie vraiment **multi-précision** (4 banques INT2/4/8/16 coexistantes, choix par neurone, 6,75 Ko).
- LLM/Engram : **INT8** avec échelles float32 par ligne/tenseur (752 096 o).
- Monde/JEPA/conscience : **float32 pur**, pas encore de quantification.
- Persistance : cortex+readout dans `OrbMemory` (schéma + checksum) ; JEPA dans le journal (2 secteurs alternés, n° + CRC, CRC après parité) ; monde/JEPA/population dans `OrbSdState`/`vivant.h` (`0xF80000`) ; LLM figé dans le pack flash.
- **Paliers** (`PAL_*`, `gov.h`) : table 32 paliers × 4 précisions, budget max 8 000 neurones.

### 2.7 Synthèse en une phrase
Le SNN fournit les **11 taux** qui sont l'entrée commune ; le modèle du monde prédit les **11 canaux matériels** ; le JEPA prédit **ces mêmes canaux + les 11 taux + 4 traces** via un latent de 8 axes ; le LLM ne partage aucun poids et n'apprend pas sur carte — il ne communique avec l'ensemble que par les **traces de conversation** (4 canaux du JEPA) et par les **adaptateurs PC 22×V**. Les quatre partagent la même **règle** (prédiction du pas suivant, NLMS/EMA, score contre persistance/moyenne) et la même **mémoire** (état vivant), pas la même matrice.

---

## 3. État des correctifs du ZIP (rappel)

- `spykorbe-jepa.patch` : `orb_net_for_save` (sauver `orb_pop.net` quand > 200 neurones), `journal.c` (accepter la séquence après CRC + parité + `sane`, refuser avant effacement), `muse_pixel.c` (un seul calcul du tick restant). **Non appliqué dans notre copie `spykorbe-jepa` à ce jour** (grep : absent de `gov.h`, `orb_memory.h`, `journal.c`, `muse_pixel.c`).
- `spykorbe-branche-jepa.patch` : même logique pour la branche `jepa` (commit `6eee758`), sélecteur `orb_net_for_save` + garde pause. Non applicable tel quel à notre arborescence.
- `spykorbe-registres.patch` : consignes de registre (XIXᵉ vs 1980–2009), détection du nom avant Spykorbe. À intégrer à `persona.h`/`repertoire.h` si retenu.

Limites : comptes établis par lecture des en-têtes (pas de compilation Xtensa de vérification de `sizeof`), `ORB_RLS38` supposé 0 (valeur par défaut, non redéfinie dans `sdkconfig`), `forecast.h` v2 à confirmer compilé. Le banc ne mesure aucune voix réelle ; les fréquences sont simulées.
