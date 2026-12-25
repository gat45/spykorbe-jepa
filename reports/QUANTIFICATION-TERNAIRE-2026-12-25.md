# Quantification ternaire — lecture du zip `Spykorbe_Quantification_Ternaire (1).zip` (25/12/2026)

Prototype CV 64×64 (graines 151–170, SIWIS 2 339 occurrences, 5 plis) ; poids décodés avant évaluation ; échelles par groupe de 64.

| Format | Octets | Gain stockage | Paires inédites | Connues | Bleu | Geste (RMSE) |
|---|---|---|---|---|---|---|
| FP32 | 16 384 | 0 % | 25,22 % | 42,70 % | 27,99 % | 0,02819 |
| **I8_g64** | **4 224** | 74,2 % | **25,24 %** | **42,71 %** | 28,02 % | 0,02816 |
| T_g64 (ternaire pur) | 1 152 | 93,0 % | 15,00 % | 26,69 % | 25,38 % | 0,23945 |
| T ajusté g8 | 1 390 | 91,5 % | 23,04 % | 40,13 % | 24,96 % | 0,22922 |
| Mixte ajusté g8 (ternaire+INT8) | 3 646 | 77,8 % | 23,04 % | 40,13 % | 27,52 % | 0,02856 |

## Conclusion
- **I8_g64 est recommandé** : quasi sans perte (25,24 vs 25,22), 4 224 o au lieu de 16 384.
- **Ternaire pur inutilisable ici** : −10,2 pts sur les paires inédites, geste ×8,5 plus mauvais.
- **Mixte calibré** : économise 578 o vs I8 mais l'erreur de prévision passe de 0,0356 à 0,0847 ; geste conservé (0,02856).
- Cohérent avec nos mesures LMO1 : int4 experts = 0,805 bits/lettre, int3 0,904 (+0,10), int2 3,40/2,70 → **garder int8 pour le tronc/espaces denses et int4 pour les experts ; ternaire seulement après QAT ciblé.**
- Les `.bin` du zip sont des poids sans en-tête, pas des firmwares ; rien à flasher.

## Pour Spykorbe
- Poids SENS (8 916 paramètres) : **int8 par ligne** (déjà en place, 8 864 codes + échelles).
- MoE LMO1 : tronc int8 + experts int4 par ligne (déjà en place, 3 172 000 o en flash `modeles` à 0xC30000).
- Si besoin de réduire encore : **QAT** (STE, fake-quant int4/int3) + distillation d'un professeur PC, pas de ternaire post-hoc.
