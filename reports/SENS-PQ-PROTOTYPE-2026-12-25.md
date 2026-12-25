# Compréhension d'intentions hors ligne : lecture des sources + prototype pQRNN/PRADO (25/12/2026)

## 1. URLs lues et vérifiées (API arXiv / ACL Anthology)
| Source | Référence | Ce qui est retenu |
|---|---|---|
| pQRNN (Distilling LLMs into Tiny Students using pQRNN) | arXiv:2101.08890 | Projections sans table d'embeddings (n-grammes hashés + projection), encodeur minuscule, distillation |
| pNLP-Mixer (all-MLP, embedding-free) | arXiv:2202.04350 · ACL Industry 2023 (`2023.acl-industry.6`) | Modèle ~1 Mo, sans embeddings, bat pQRNN 2× plus gros de +7,8 % sur MTOP ; **la page ACL `2023.acl-industry.6` est pNLP-Mixer, pas TinyS2I** |
| Lightweight Convolutional Representations for On-Device NLP | arXiv:2002.01535 | Projections + encodeur convolutif léger pour classification/étiquetage |
| A character representation enhanced on-device Intent Classification | arXiv:2101.04456 | Caractères + embeddings de mots ; minuscule pour l'intention sur appareil |
| SoDA: On-device Conversational Slot Extraction | SIGDIAL 2021 (`2021.sigdial-1.7`) | Projections **sans embeddings** + caractères, BiLSTM + self-attention + CRF ; comparable à BERT/DistilBERT, plus rapide, petit |
| Speech Understanding on Tiny Devices with A Learning Cache | arXiv:2311.18188 | Cache des inférences récentes sur microcontrôleur : réutiliser un résultat pour une entrée proche au lieu de recalculer/déporter |
| TinyS2I | Amazon Science (`cdn.amazon.science`, 2023 ACL Industry) | non lu (page non résolue par l'API) ; chiffres de taille non confirmés |
| PRADO | non retrouvé sous ce titre exact sur arXiv (recherche « PRADO projection » sans résultat pertinent) ; le principe projection est couvert par pQRNN/SoDA | — |

## 2. Problèmes identifiés dans le Todo v2 (§P1)
1. **Seuil réglé sur l'apprentissage** (E16 : 59 %, 0 faux positif) → fuite de protocole ; il faut validation + test séparés et négatifs durs.
2. **États figés du LLM décodeur** = mauvaise représentation de phrase (20–31 %) ; un modèle de langue causal n'a aucune raison de rapprocher « matou » et « chat ». La littérature ne fait pas cela : elle apprend une **projection** (n-grammes/char hachés) de bout en bout.
3. **Pas d'abstention mesurée** (AUROC / couverture) ni de négatifs durs (« mon chat ne s'appelle pas Gaston », « l'âge de mon chat »).
4. **Une seule mémoire** : l'Engram/LLM n'est pas modifié par ces prototypes (sa perplexité doit rester stable).
5. **Taille** : le budget 944–963 Ko PSRAM du Todo est très au-dessus du nécessaire : un projection hash + tête tient en **< 10 Ko**.

## 3. Prototype exécuté (`outils/experts/sens_pq.py`)
- 12 intentions de `ecoute.h` (`salut, ca_va, batterie, temperature, neurones, blague, tais_toi, merci, au_revoir, mode_bleu, mode_soutenu, humeur`) ; 3 jeux de formulations disjoints train/validation/test + OOD validation/test (dont les négatifs durs).
- Caractères n=2..4 hachés dans **1 024 buckets signés**, projection bas rang 1024→8→64 (ReLU) → 12 classes : **9 548 paramètres (≈ 9,5 Ko int8)** ; entraînement CE 400 pas sur CPU (2 s).
- Résultats :
  - exactitude **train 100 % / validation 89,6 % / test 81,2 %** (48 phrases test jamais vues) ;
  - seuil d'abstention 0,78 calibré sur validation (0 faux accept OOD val) : **0/11 faux accept OOD test**, **50 % de couverture**, 24/48 justes couverts ;
  - **baseline mots-clés** sur le même test : **66,7 %** (32/48) et **4/11 faux positifs OOD** (36 %).
- Conclusion : **9,5 Ko** battent déjà les mots-clés (+14,5 pts) avec **0 faux positif OOD contre 4**, même si la couverture avec abstention est encore faible (50 %) — il faut plus d'exemples/paraphrases et une meilleure calibration (énergie/marge, pas seulement softmax), puis la tête d'intention réelle et le prototype SENS en C.

## 4. Suite (Todo)
- P1 : élargir à 300 phrases, 3 paquets séparés, négatifs durs, comparer figé/last/3 couches/tout et pondération de couches (128) ; tester la projection sur char n-grams (résultat ci-dessus) ; garder la perplexité du LLM intacte.
- P2 : porter en C `sens.c` avec les tables hachées (9,5 Ko) dans la même matrice que le LLM ? Non : mémoire séparée minuscule (PSRAM), ou table statique en flash ; commandes `>sens=`/`>sens.banc` ; le harnais demande au sens avant les mots-clés.
- P6 : CKA/Procrustes seulement après cette projection apprise.
- AIL : porter les 5 outils manquants de la variante (`bleu.latent/examen/liens/discute/nouvelle_demande`).
