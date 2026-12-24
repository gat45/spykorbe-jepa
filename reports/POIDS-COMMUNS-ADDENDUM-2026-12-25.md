# Addendum 25/12/2026 — poids communs : littérature, convergence, reconstruction du passé

Complète `reports/POIDS-COMMUNS-POURQUOI-2026-12-24.md`. Les fichiers `Spykorbe_Poids_Communs.pdf`, `Spykorbe_Modele_Unique.zip` et `Spykorbe_Interactions_4096.csv` ne sont pas encore sur ce poste : les chiffres « 40 entraînements » ci-dessous sont ceux du rapport de Claude, attribués et non re-exécutés ici ; ceux marqués « vérifié » l'ont été sur les 20 runs français du banc `outils/labo_gestes/`.

## 1. Ce qui converge — vérifié et complété

| Mesure | Valeur | Source |
|---|---|---|
| Cosinus matrices W (20 runs fr) | **0,0147** | vérifié |
| Cosinus commandes motrices (5 cibles) | **0,9996** | vérifié |
| Coefficients de même signe sur 20 runs | **0 / 4096** | vérifié |
| Cosinus W à 0/100/350/700 pas (40 entraînements) | −0,0012 / −0,0002 / 0,0028 / **0,0123** | rapport Claude |
| Cosinus actions aux mêmes étapes | −0,0068 / 0,9981 / 0,9986 / **0,9986** | rapport Claude |
| Cosinus prédictions linguistiques | 0,0062 / 0,8834 / 0,9293 / **0,9287** | rapport Claude |
| Positions touchées par la tâche français | **4 096 / 4 096** | vérifié (abs > 1e-8) |
| Positions touchées par les 6 tâches | **4 096 / 4 096** | vérifié |

Lecture : dès le pas 100, les comportements (actions, prédictions) sont déjà quasi identiques d'un entraînement à l'autre, alors que les matrices ne se ressemblent pas encore. L'identité est **fonctionnelle**, pas numérique. Un poids « commun » n'est donc pas un poids moyen entre runs : c'est **la même matrice à l'intérieur d'un run**, lue plusieurs fois.

## 2. L'interaction locale W[56,11] → neurone 56 → W[12,56] (« e »)

Reproduction sur les 20 runs français (`runs/fr_11..30.npz`) :

| Corrélation entre W[56,11] et W[12,56] à travers les 20 runs | r |
|---|---|
| Valeurs finales W | **0,690** |
| Variation totale (W − init) | **0,608** |
| Variation due à la tâche **français** | **0,853** |
| Variation due à la tâche **latente** | 0,016 |

Les quatre lots de Claude donnaient 0,834 / 0,596 / 0,784 / 0,584 : même ordre de grandeur. Interprétation : quand l'entrée 11 change de poids vers le neurone 56, la lecture du neurone 56 vers la lettre « e » change **dans le même mouvement** (0,853 sous français, 0,016 sous latent). Les deux coefficients ne sont pas indépendants : ils portent ensemble un détecteur partagé entre le modèle du monde (neurone 56 = latent_23) et la lecture française. Leur influence sur la performance linguistique globale reste faible (contribution moyenne |0,0098| pour |logit e| 0,367), mais l'interaction est robuste.

Les ablations par neurones de Claude (remplacer les neurones linguistiques par ceux d'un modèle sans français → **+110 %** d'erreur motrice ; remplacer les neurones du monde → **+12,1 %** de perte linguistique) montrent une dépendance fonctionnelle bidirectionnelle. Notre ablation grossière (supprimer la tâche française, `muet`) ne change pas la motricité (0,0300 vs 0,0308) : le couplage passe par des neurones/coefficients précis, pas par la seule présence de la tâche.

## 3. Pourquoi mutualiser : la logique en quatre points

1. **Un coefficient, deux rôles.** `W[i,j]` règle l'entrée du neurone `i` **et** sa relecture vers la sortie `i`. Le réseau ne peut pas cacher une connaissance de lecture dans des poids que la bouche n'utilise pas : apprendre à lire modifie directement ce qui sert à parler et à prédire.
2. **Transfert immédiat.** Chaque exemple met à jour la même matrice : les parts des mouvements sont 59,7 % français, 13,8 % latent, 11,1 % inversion, 7,8 % rappel, 6,1 % écoute, 1,6 % voisinage. Une correction venue de l'écoute atteint donc le geste et la prédiction au pas suivant.
3. **Cohérence et parcimonie.** Une seule transformation au lieu de six jeux de poids : moins de degrés de liberté, et un code interne qui doit être compatible avec toutes ses lectures (reconnaissance, production, inverse, futur).
4. **Boucle fermée à deux sens.** La même W sert au forward (`x → W → h → W → sortie`) et à l'inverse : pour « prédire ce qu'il y avait avant », on cherche l'entrée/action qui reproduit l'observation à travers W. Pas de second modèle ; c'est la cohérence cyclique (CCWM) et l'apprentissage contrastif d'action (A²-JEPA, AC-MTM).

### Ce que la littérature apporte (tableau de Claude, reformulé)

| Référence | Idée reprise |
|---|---|
| Weight Tying (Press & Wolf 2016), ALBERT, Universal Transformer, UniLM | Mêmes poids entre entrée/sortie, couches ou compréhension/génération : moins de paramètres, cohérence, réutilisation |
| CCWM, Reverse Modeling in LLMs | Reconstruire l'état précédent et imposer la cohérence temporelle : le passé comme signal d'apprentissage |
| A²-JEPA, AC-MTM, V-JEPA 2 | Prédire la conséquence **et identifier l'action** qui a causé la transition ; planifier avec le modèle latent |
| SpikeGPT, WTA Spiking Transformer | Langage avec des neurones impulsionnels : plausible sur SNN, mais échelle bien supérieure à 4 096 poids |
| Repeat after me, DIVA, FACTS | Boucle forward/inverse sensorimotrice de la parole : geste prévu → son attendu → autoécoute → correction |

## 4. Reconstruction du passé : ce qui est établi, ce qui reste à prouver

- **Établi (Claude, non re-exécuté ici)** : sur les paires de voyelles réservées, la version à matrice unique qui réutilise ses poids pour « premier/dernier », choisir la voyelle et proposer un geste passe de **83 % à 98,75 %** ; elle tombe à **36,5 %** sur « gauche/droite », mots jamais enseignés pour cette tâche. Donc la reconstruction/le réemploi aident quand les mots ont été vus dans ce rôle, pas pour un transfert sémantique libre.
- **Établi ici** : imposer la lecture transposée **après** entraînement donne 4,7 % (hasard) ; l'entraîner liée (mêmes colonnes de W) donne **35,49 % / 2,935 bits** contre **37,96 % / 2,765 bits** en lecture libre (20 graines, IC du gain relatif [−8,6 ; −4,4] %), très au-dessus du témoin fréquent (22,5 % / 3,856). Le partage strict est donc **apprenable**, avec un coût modéré de 0,17 bit.
- **À vérifier** : la phrase « la reconstruction du passé améliore les décisions futures » doit se mesurer par une ablation : même modèle, même budget, avec/sans perte de reconstruction (geste précédent, caractère précédent), sur cibles inédites. Le gain doit survivre au contrôle « sans la réponse future dans l'entrée » (déjà imposé par Claude).

## 5. Décision de conception pour l'Orbe

1. Garder **un seul W** par réseau, utilisé pour le courant et la lecture (codes de tâche HEAR/EXPECT/SAY/LANG/INVERSE sur l'entrée).
2. Pour toute nouvelle tête devant partager, l'entraîner **liée** (colonnes de W) plutôt que d'imposer la symétrie après coup.
3. Ajouter les tâches **inverse** (action précédente) et **reconstruction du caractère précédent** comme pertes séparées, avec budget de pas égal, et mesurer le gain sur cibles inédites.
4. Ne pas moyenner les poids entre runs ; ne comparer que les fonctions (commandes motrices, réponses linguistiques).
5. Sur carte : le SNN (1 800 poids cortex + 64 lecture) et le JEPA (774 poids) sont aujourd'hui **séparés** ; le banc montre qu'un noyau unique 64×64 est faisable hors carte. Prochaine étape raisonnable : un noyau commun SNN/JEPA de petite taille (par ex. 32×32 ou 64×64) en PSRAM, entraîné hors carte puis quantifié, AVANT de modifier le firmware 1.75C.
