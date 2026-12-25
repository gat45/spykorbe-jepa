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

## SENS embarqué (25/12) — `main/sens.c`, `main/sens_poids.h`
- Poids int8 exportés par `outils/experts/sens_export.py` (hash FNV-1a déterministe sur n-grammes de codepoints UTF-8 2–4, 1024 buckets signés ; U 8×1024, V 32×8, tête 12×32 ; 8 916 paramètres, ~8,9 Ko). Seuil 0,75 calibré validation (0 FA OOD val).
- Console : `>sens` (état), `>sens=phrase` → `@sens intention=... p=...` ou `inconnu`, `>sens.banc` (18 phrases connues + 8 OOD intégrées).
- Vérifié COM6 (build `2b1a66aa…`) : banc **justes=18/18, faux_accept_ood=0/8** ; `sens=mon chat ne s'appelle pas Gaston` → inconnu p=0,19 ; `sens=quel âge a mon chat` → inconnu p=0,42 ; `sens=raconte une vanne` → blague p=0,96 ; `sens=combien de neurones as tu` → neurones p=0,88 ; `sens=parle comme spykorbe` → mode_soutenu p=0,94.
- Limite : `sens=il fait beau demain` → temperature p=0,75 (accepté pile au seuil) : le seuil doit être monté (~0,80) ou une classe OOD apprise ajoutée ; ce n'est pas encore branché dans le harnais (les mots-clés restent utilisés).
- 1.75C reconstruit : `4fc60d87…` (3 084 288 o, non flashé sur COM7).

## Seuil 0,80 + branchement harnais (25/12)
- Classe OOD explicite testee (30 phrases) + seuil 0,80 : DEGRADE (test 96 phrases 77,1%, couverture 35,4%, 7/37 faux accept OOD) -> rejetee ; retour au modele 12 classes (85,4% test) avec seuil 0,80.
- sens=il fait beau demain -> inconnu p=0,75 (sous seuil 0,80) ; banc 18/18 justes, 0/8 OOD ; params=8916.
- ecoute.c::demande_texte appelle sens_classe() avant le Jaccard (mapping SENS->ec_nom {0,1,3,4,5,7,9,11,12,13,14,17}) ; en cas de doute (-1) -> mots.
- COM6 build 1a1d4d15. Quantification ternaire (zip) : I8_g64 4224 o quasi sans perte (25,24% vs 25,22%), T_g64 15,0% (-10,2 pts), mixte calibre 3646 o geste 0,0286 mais prevision 0,0847 -> I8 recommandé ; QAT/KD LMO1 non lance ici (torch CPU, pas de GPU).
