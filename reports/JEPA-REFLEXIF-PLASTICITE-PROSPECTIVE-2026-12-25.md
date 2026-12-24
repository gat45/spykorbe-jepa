# JEPA réflexif à plasticité prospective — analyse critique et expériences V0→V5

Date : 25/12/2026. Réponse au rapport « prédire les conséquences de ses actions et de ses propres modifications synaptiques » (JEPA + PPE + MIR + MER + e-prop). Aucun firmware modifié pour cette note.

## 1. Vérification des références (fait le 25/12)

Toutes les URL arXiv fournies ont été résolues via l'API arXiv ; les titres correspondent :

| Réf. | Identifiant | Statut |
|---|---|---|
| Learning from Error Predictions Rather Than Prediction Errors (Meirhaeghe) | DOI 10.1523/JNEUROSCI.1809-25.2026 | Crossref : « Learning from Error Predictions Rather Than Prediction Errors: A Perspective on Self-Supervised Learning in the Brain », 28/10/2026, Nicolas Meirhaeghe — valide |
| Learning Loss for Active Learning | arXiv:1905.03677 | valide |
| MIR | arXiv:1908.04742 | valide |
| La-MAML | arXiv:2007.13904 | valide |
| MER | arXiv:1810.11910 | valide |
| GEM / OGD / GPM | 1706.08840 / 1910.07104 / 2103.09762 | valides |
| I-JEPA / V-JEPA 2 / Value-guided JEPA | 2301.08243 / 2506.09985 / 2601.00844 | valides (« Value-guided action planning with JEPA world models », 28/12/2025) |
| Natural Continual Learning | arXiv:2106.08085 | valide |
| E-prop | Nature s41467-020-17236-y (Bellec, Scherr, Subramoney, 17/07/2020) | valide |
| E-prop étendu / événementiel / BPTT alternatif | 2512.24506 / 2511.21674 / 1901.09049 | valides |
| PCGrad | arXiv:2001.06782 | valide |

## 2. Lecture critique

- **PPE** : la perspective de Meirhaeghe distingue PE (prédit − observé) et PPE (prédit − désiré, avant l'action). C'est proche de ce que le RL appelle l'erreur de valeur/avantage ou l'erreur attendue d'un modèle de transition. L'article est une **perspective** (pas une validation expérimentale d'un algorithme embarqué) : le mécanisme est plausible, pas un résultat prêt à copier.
- **MIR** : l'approximation `ΔL_ancien ≈ −η g_ancienᵀ g_nouveau` est une approximation **du premier ordre**, valable seulement pour η petit et sans tenir compte de la courbure ni de la dérive des représentations. Elle reste utile comme *détecteur de conflit* peu coûteux. MIR sélectionne ensuite les souvenirs les plus interférés (rejeu ciblé), au lieu de tous les rejouer.
- **Notre banc** utilise déjà des gradients/updates par tâche partagés dans une seule W (6 tâches, 4096 poids). Le saut « méta-JEPA » (prédire l'effet différé de la récurrence) n'est pas démontré ; il faut le traiter comme une hypothèse à falsifier.
- **e-prop** s'applique aux réseaux récurrents impulsionnels ; sur la carte, les poids du cortex SNN (1800) sont **figés** ; seuls la lecture (64 poids RLS/NLMS) et les blocs JEPA (774 poids float) apprennent en ligne. La plasticité prospective doit d'abord être testée sur ces blocs, pas sur un cortex qu'on n'entraîne pas.

## 3. Ce que le budget 72 Kio signifie sur nos cartes

| Poste proposé | Taille | Sur 1.75C (32 Mo, 8 Mo PSRAM) | Sur S3-18 (16 Mo + SD) |
|---|---|---|---|
| W active 64×64 FP32 | 16 Kio | PSRAM OK | PSRAM/SD OK |
| Modification candidate W′ | 16 Kio | PSRAM | PSRAM |
| Gradient des acquis | 16 Kio | PSRAM | PSRAM |
| Traces d'éligibilité FP16 (64×64) | 8 Kio | PSRAM | PSRAM |
| Mémoire épisodique (256 épisodes × 64 o) | 16 Kio | PSRAM | PSRAM ou SD |
| **Total** | **72 Kio** | PSRAM libre ~117 Ko après boot/voix (relevé issue 16) : **tient, mais marges faibles** | PSRAM partagée avec PicoTTS/MoE : **à garder sur SD** pour la mémoire épisodique ; ne pas empiéter sur l'arène de 1,1 Mo |

Le budget **ne tient pas en RAM interne** (28 Ko libres mesurés) : tout doit rester en PSRAM, et l'état « apprentissage » doit continuer d'être sauvé avec les poids (nouveau format `JPB2`).

## 4. Expériences V0→V5 proposées SUR LE BANC D'ABORD (64×64, hors carte)

| Variante | Ajout | Mesure principale | Critère de décision |
|---|---|---|---|
| V0 | réseau actuel (résultat 37,96 % lettres, 0,0624 geste direct) | référence | — |
| V1 | JEPA conditionné par l'action | erreur latente avec action réelle vs action permutée/nulle | l'action doit réduire l'erreur latente de façon significative (≥ 10 %) |
| V2 | PPE : classer les gestes candidats par erreur prédite | corrélation erreur prédite / erreur réelle ; ECE ; **erreurs évitées** vs réactif à budget égal | gain ≥ 25 % sur cibles inédites, calibration pente ≈ 1 |
| V3 | MIR : avant mise à jour, `g_old·g_new` sur tampon de 256 anciens épisodes ; si `g_old·g_new < 0` → projeter `g_new` (PCGrad/OGD) ou rejouer les épisodes les plus interférés | oubli de l'ancienne tâche à gain égal sur la nouvelle ; matrice d'oubli | oubli réduit ≥ 50 % sans perdre > 2 pts sur la nouvelle tâche ; témoin « rejeu aléatoire » et « sans tampon » |
| V4 | Métaplasticité : `ΔW = −η e_ij δ_j (1 − r_ij)`, `r_ij = clip(−g_old_ij g_new_ij / norme, 0, 1)` | calibration du risque r (ECE), erreurs évitées, nouveau apprentissage | risque calibré (ECE < 0,1) et apprentissage non bloqué (gain nouvelle tâche ≥ 90 % de V3) |
| V5 | tout dans la même W | total paramètres entraînables | aucun second réseau ; écart V5/V0 sur les 6 tâches |

Règles communes : évaluateur **indépendant** (jeu tenu à l'écart, jamais les prédictions du réseau) ; même budget de calcul pour le témoin réactif ; 20 graines appariées ; IC bootstrap ; test d'ablation (retirer PPE, retirer MIR, retirer le gating) ; mesure du coût (multiplications par pas).

## 5. Red team (dérives à surveiller)
- Le réseau sous-estime ses erreurs → toujours confronter à une observation indépendante (jeu caché, test moteur/lettres).
- Sur-confiance → suivre la calibration (Brier/ECE), pas seulement l'erreur moyenne.
- Protection excessive → mesurer le gain sur la nouvelle tâche ; si < 90 % du témoin, le gating est trop fort.
- Oubli de la méta-compétence → réévaluer la prédiction de risque sur des tâches nouvelles.
- Optimisation de la mesure interne sans gain réel → le critère final est le taux d'erreurs évitées mesuré par le monde, pas le score interne.

## 6. Recommandation d'ordre
1. V3 (MIR) sur le banc : le plus rentable et le plus testable avec `outils/labo_gestes/poids_communs/`.
2. V2 (PPE) : calibration + erreurs évitées vs réactif (déjà un sélecteur pénalisé proche).
3. V4 (gating) sur la lecture SNN (64 poids) puis JEPA (774).
4. V5 seulement après deux critères réussis sur le banc.
5. Rien de tout cela dans le firmware avant ces résultats ; la carte doit d'abord garder ses acquis : SD, MoE LMO1 sur SD pour la S3-18, `JPB2` stats avec les poids.

Limites : simulation 2 coordonnées / 26 lettres ; aucun signal audio réel ; la « Value-guided JEPA » et « Event-driven e-prop » sont jeunes (fin 2025) et non reproduites ici.
