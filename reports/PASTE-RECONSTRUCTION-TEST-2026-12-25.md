# Reconstruction du passé : test apparié (10 graines) — 25/12/2026

Question : « prédire ce qu'il y avait avant » améliore-t-il les décisions futures, comme l'affirme le rapport de Claude ? Test hors carte sur le banc 64×64 (W unique, lecture française liée W^T), script `outils/labo_gestes/poids_communs/noyau_commun.py`, résultats bruts `reports/noyau_commun_passe.json`.

## Protocole
- Mêmes 700 cycles, mêmes hyperparamètres, graines 11 à 20 appariées.
- **base** : tâches du banc français, lecture liée.
- **contrôle** : + une tâche inverse sur gestes **indépendants** `encode(1,m2) → m2` (même calcul supplémentaire, aucune information sur le passé).
- **passé** : + reconstruire le geste précédent `m_{t-1}` depuis le geste courant `m_t` sur une trajectoire lisse (`m_t = clip(m_{t-1} + N(0, 0,18))`), via `encode(1, m_t) → m_{t-1}`.
- Évaluation sur 512 cibles inédites par graine : sélection pénalisée `z + 0,5‖d‖²`, geste direct, et erreur de reconstruction du passé sur une trajectoire lisse inédite.
- IC 95 % par bootstrap apparié (20 000 rééchantillonnages des 10 graines).

## Résultats

| Condition | Sélection pénalisée (RMSE) | Geste direct (RMSE) | Reconstruction du passé |
|---|---|---|---|
| base | 0,0394 | 0,0506 | 0,776 |
| contrôle | 0,0387 | 0,0500 | 0,241 |
| passé | 0,0390 | 0,0508 | 0,243 |

| Comparaison | Sélection future | Reconstruction du passé |
|---|---|---|
| passé vs base | **−0,95 %** IC95 [−3,91 ; +1,48] | **−68,7 %** IC95 [−70,5 ; −66,5] |
| passé vs contrôle | **+0,84 %** (moins bon) IC95 [−1,15 ; +3,12] | +0,88 % IC95 [+0,38 ; +1,45] |
| contrôle vs base | −1,77 % IC95 [−4,91 ; +1,17] | −69,0 % IC95 [−70,9 ; −66,7] |

Arrondi int8 par ligne de W (graine 11) : sélection 0,0342 → 0,0340 ; direct 0,0417 → 0,0418 ; reconstruction 0,2401 → 0,2399 (aucune perte mesurable).

## Lecture

1. **La reconstruction du passé s'améliore (−69 %)**, mais le **contrôle fait exactement pareil (−69 %)**. Tout le gain vient de l'entraînement supplémentaire des lignes 0–1 sur l'entrée `encode(1, ·)` : la tâche « passé » apprend surtout que `m_{t-1}` est proche de `m_t` (identité bruitée), ce que le contrôle apprend aussi.
2. **Aucun gain sur la décision future** : −0,95 % contre base (IC inclut 0), et +0,84 % (moins bon) contre le contrôle. Sur ce banc, « reconstruire le passé » n'apporte rien de démontré pour choisir le geste suivant.
3. Pour tester l'idée correctement, il faut un passé **non déductible du présent** : état caché (articulateur, phonème précédent, mémoire de tour), observation masquée ou ambiguë. Si `m_{t-1}` est presque une copie de `m_t`, la reconstruction n'est qu'une seconde identité et le contrôle la reproduit.
4. Ce qui reste établi en revanche : convergence fonctionnelle (actions 0,9996 vs matrices 0,0147), interaction W[56,11]–W[12,56] (r = 0,85 sous français), lecture liée apprenable (35,49 % vs 37,96 %, −6,5 % relatif), et arrondi int8 sans perte mesurable.

Conclusion : **partager les poids est utile et démontré ; reconstruire le passé pour mieux décider n'est pas démontré par ce test** — il faut un banc à information cachée avant d'en faire une règle de conception.
