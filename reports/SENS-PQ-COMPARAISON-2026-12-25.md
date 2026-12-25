# SENS — comparaison de configurations (25/12/2026, PC)

`outils/experts/sens_pq2.py` : test élargi à **96 phrases** (48 + 48 nouvelles formulations), **37 négatifs durs/OOD** ; n-grammes de caractères 2–4 ou 1–4 hachés 1024, projection U/V, entraînement 350 pas (train 100 %). Seuil d'abstention : score le plus haut tel que **0 faux accept sur OOD validation**.

| Config (gram, rang r, dim d) | Params | Test exact | AUC softmax | Couverture (0 FA val) | Justes/couverts |
|---|---|---|---|---|---|
| 2–4, r=4, d=64 | 5 196 | 0,750 | 0,802 | 0,49 | 0,46 |
| 2–4, r=8, d=64 | 9 548 | 0,833 | 0,823 | 0,44 | 0,43 |
| 2–4, r=16, d=64 | 18 252 | 0,844 | 0,848 | 0,52 | 0,51 |
| 2–4, r=32, d=64 | 35 660 | 0,854 | 0,853 | 0,51 | 0,50 |
| 2–4, r=8, d=32 | **8 876** | **0,875** | 0,858 | 0,48 | 0,47 |
| 2–4, r=8, d=128 | 10 892 | 0,854 | 0,843 | 0,52 | 0,51 |
| 1–4, r=8, d=32 | 8 876 | 0,854 | **0,868** | 0,47 | 0,47 |
| Mots-clés (baseline) | — | 0,854 (82/96) | — | — (accepte tout) | **11/37 faux accept OOD (29,7 %)** |

- Le meilleur compromis taille/exactitude : **2–4 grammes, r=8, d=32 = 8 876 paramètres (~8,7 Ko)** → 87,5 % sur 96 phrases inédites ; AUC softmax 0,86–0,87 ; **0 faux accept OOD** au seuil validé.
- Les mots-clés égalent l'exactitude (85,4 %) mais acceptent **11 OOD sur 37** : l'abstention de la projection est le vrai gain (0 faux accept, couverture ~48 %).
- L'énergie (−logsumexp) donne l'AUC **inversée** (~0,15–0,22) : sous ce signe, ce n'est pas un bon score d'abstention ; la marge top1−top2 fait moins bien que le softmax max. À creuser : classe OOD explicite dans l'entraînement, température/calibration, plus d'exemples.
- La couverture (~50 %) reste le point faible : il faut soit accepter plus (seuil réglé pour un taux cible, ex. 5 % FA), soit enrichir le train (paraphrases), soit une tête OOD.

Recommandation : viser **r=8, d=32, 2–4 grammes (8,8 Ko)** pour `sens.c`, avec seuil softmax et, si besoin, une petite classe « inconnu » apprise.
