# Correctifs 24/12/2026 — audit JEPA, gestes simulés, API remplaçant Muse

## 1. Correctifs firmware appliqués (dépôt `spykorbe-jepa`)

| Correctif | Fichier | Origine |
|---|---|---|
| `orb_pack` sauve le réseau réellement actif (`orb_pop.net` quand la population > 200) | `orb_memory.h`, `gov.h` | `spykorbe-jepa.patch` du ZIP Correctifs |
| Journal JEPA : séquence acceptée seulement après lecture + CRC + parité + santé ; refus avant tout effacement | `main/journal.c`, `bleu_jepa.h` (`bleu_jepa_buffer_sane`) | idem |
| Échéance du worker : un seul calcul du tick restant, sortie si `<= 0` (évite un délai `uint32` de 4 294 967 295 ticks) | `muse_pixel.c` | idem |
| Init JEPA `E` orthonormée déterministe (rang 8 au lieu de 4) ; `Et = E` | `bleu_jepa.h` | audit (rang initial 4/8) |
| `zvar` = variance centrée (moyenne lente `zm`) au lieu du second moment | `bleu_jepa.h` | audit |
| `orb.jepa` expose `gain_tetes` (= ancien `gain`, qui ne mesure pas `P`) et `err_latente_persist` + `p_skill` (P contre persistance du latent) | `bleu_jepa.h` | audit |
| Consignes de registre : Bleu 1980–2009, Spykorbe XIXᵉ (thèse/objection/exemple, pas d'attribution inventée) | `persona.h` | `spykorbe-registres.patch` |
| Permutation du contexte savoir sans point fixe (l'ancien `(7i+3) mod N` ne voyait que 2 indices sur 14) | `outils/experts/apprend_parler.py` | idem |

Appliqués à la copie publique 1.75C **et** à la variante S3-18 (`/home/videl/spykorbe-moi/variante-s3-18/esp32`).

### Builds et vérification carte
- 1.75C : `faa27cb1c799a97794836333bd35bf630714ec9fca812bd021fdeb4b3132e49d` (3 018 752 o) — **non flashé sur COM7**.
- Variante COM6 : `3a3584bc5f903791a96f74d876d4cc20e2a98941bcf1458b3711701cbe3f116e` — flashée puis `experts.bin` reflashé à `0xC30000`.
- COM6 après `>orb.jepa=reset` : `n=53 gain=-0.012 gain_tetes=-0.012 p_skill=+0.048 surprise=0.226 zvar=0.032,0.040,0.113,...` (variance centrée non nulle) ; `>pack` 4 fichiers `crc=ok` ; `>savoir=biais de confirmation` OK.
- Limite connue inchangée sur 1.8 : pendant PicoTTS, `sdmmc_cmd: allocate_dma_buf: not enough mem` (RAM interne ~9 Ko) — la voix sort, la SD est indisponible pendant la synthèse.
- `s_api=false` conservé ; aucun fichier supprimé.

## 2. Gestes simulés (ZIP `Spykorbe_Essais_JEPA` + `Spykorbe_JEPA_Gestes.pdf`)

Importé dans `outils/labo_gestes/` (scripts, `choix.c`, projections, CSV des 4 096 poids ; les 40 `runs/*.npz` restent dans l'archive de 15,5 Mo).
Vérifications refaites ici :
- `verifier_c.py` : **81 920 choix C identiques à Python** (20 480 par bruit σ = 0 / 0,01 / 0,03 / 0,06 ; RMSE 0,03581 / 0,04264 / 0,04910 / 0,05164).
- CSV : `W = initial + somme des deltas` à l'erreur max **9,6e-16** près ; W ∈ [−0,2660 ; +0,2179], RMS 0,0543.
- Rôles des lignes de W : 0–1 commandes p,q (128 poids, 3,125 %) ; 2–6 reconnaissance des 5 voyelles (320, 7,8125 %) ; 7–32 prochain caractère (1 664, 40,625 %) ; 33–63 prédiction du monde JEPA (1 984, 48,4375 %).
- Parts absolues des mises à jour (20 runs fr) : français 59,70 %, latent 13,78 %, inversion 11,12 %, rappel 7,75 %, écoute 6,08 %, voisinage 1,57 %.

### Correction importante du rapport précédent
L'ancien résultat « JEPA choisit le geste → +60 % d'erreur » venait d'un **mauvais sélecteur** (minimum brut d'une cible latente mal normalisée). D'après le nouveau PDF (mesures du laboratoire, non refaites ici sur les 20 480 cibles) :
- sélecteur corrigé + pénalité `0,5·‖d‖²` : **0,04200** contre 0,06241 pour le geste direct (**−32,7 %**) et 0,10577 pour l'ancien JEPA (**−60,3 %**) ; 20/20 initialisations progressent ;
- si le modèle propose lui-même ses gestes : direct 0,05290, minimum brut 0,05439 (−2,8 %), pénalisé **0,03836** (−27,5 %) ;
- autoécoute locale pénalisée : 0,05194 → 0,03497 (**−32,7 %**), 10 aggravations sur 20 480 ; sous bruit σ = 0,03 : gain 18,4 % et 3 984 aggravations ; avec marge `4σ‖dJ‖` : 57 aggravations, gain 9,1 % ; σ = 0,06 : −23,6 % sans marge.
- Règle retenue : **avant émission, choisir pénalisé ; après la première autoécoute fiable, estimer localement l'effet (Jacobien 2×2) et garder le geste courant si le gain prévu est trop faible.**

## 3. Poids communs — voir `reports/POIDS-COMMUNS-POURQUOI-2026-12-24.md`
Résumé : les matrices divergent (cos 0,0147, 0 signe commun/4096) mais les commandes motrices convergent (0,9996). Lecture transposée imposée après coup = 4,7 % ; **lecture liée entraînée (mêmes colonnes de W) = 35,49 % / 2,935 bits contre 37,96 % / 2,765 bits** en lecture libre (20 graines ; −6,5 % relatif, +0,170 bit ; témoin fréquent 22,5 % / 3,856 bits).

## 4. API `outils/api/api_bleu.py` (remplace Muse)
- Outils Claude conservés + options 725eea3 : 28 outils + `git_note` optionnel (`--git`).
- `POST /v1/chat/completions` : boucle LLM local (Ollama/llama.cpp compatible OpenAI) → outils carte → réponse ; `--voice` fait dire la réponse par `bleu.dis`.
- Fail-closed : `tune.list` doit renvoyer `api=1` pour tout ce qui n'est pas lecture d'état ; arguments bornés, sans caractère de contrôle ; `stream:true` refusé.
- Test local `test_api_bleu.py` : PASS (fail-closed, 17 entrées invalides, outil carte JSON, boucle chat/outils).
- Smoke test sur COM6 : `/health` 200 sans clé ; `/tools` 28 ; `bleu_status`, `bleu_etat`, `savoir` (« biais de confirmation ») OK.
