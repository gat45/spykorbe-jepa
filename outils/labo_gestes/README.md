# Spykorbe | Choix des gestes simulés

Code de laboratoire indépendant des deux dépôts. Aucun audio, modèle préentraîné externe ou accès réseau nécessaire. Tests sous Linux x86, Python 3.12.16, NumPy 2.3.5. Le test C demande GCC. Lancer les commandes dans une copie décompressée, dans ce répertoire. Les fichiers de résultats locaux y seront régénérés.

## Vérification rapide

Les vingt réseaux français, leurs cibles lentes et leurs contributions par tâche sont inclus dans runs. Le test C compile temporairement une bibliothèque puis compare chaque indice au calcul de référence FP64. Les quatre niveaux utilisent les mêmes cibles.

```bash
python verifier_c.py
python analyse.py
```

## Reproduction complète sous Bash

```bash
export OPENBLAS_NUM_THREADS=1
python modele.py {1..10}
python diagnostic.py
python comparer.py
python continu.py {1..10}
python continu.py
python preparer.py {11..30}
python test_final.py {11..30}
python test_final.py
python retour.py
python analyse.py
python verifier_c.py
```

Les valeurs historiques avec.csv et sans.csv viennent du banc original livré avec le PDF antérieur. Pour les recalculer, exécuter imitation.py dans une copie séparée. diagnostic.py vérifie avec.csv. Les résultats peuvent varier selon les bibliothèques numériques et les seuils des neurones. Les scripts sont des outils à lancer explicitement, sans dépendance à pytest.

## Où lire les résultats

- diagnostic.csv reproduit les témoins. validation.csv et validation2.csv contiennent les recherches de variantes, le même lot de 384 cibles pour les dix entraînements. Le modèle final a été défini avant le premier test des graines 11 à 30.
- test_final.csv, diag_final.csv et langue_final.csv contiennent les mesures par graine. Les fichiers moy_ donnent les moyennes. corr est la corrélation locale des distances quadratiques. local_acc est la proportion d'ordres corrects, avec demi-crédit pour égalité prédite. top1 est la fréquence de sélection du vrai minimum. Ces trois mesures décrivent le score brut. La fréquence de positions au premier rang ne mesure pas l'ampleur de l'erreur. f1 et f2 sont des écarts absolus moyens convertis en hertz simulés. p95 est le 95e centile de la norme de l'écart. Les candidats sont bornés et peuvent se répéter aux limites.
- commun garde les propositions du témoin pour tous les réseaux. propre utilise le centre de chaque modèle. direct conserve le centre. brut prend le minimum. penalite ajoute 0,5 fois la distance motrice au carré. souple est une moyenne pondérée de largeur 0,08. quart parcourt le quart du déplacement vers le minimum. centre prend la moyenne non pondérée. oracle connaît les conséquences. Les versions q8 et q16 testent un stockage arrondi puis déquantifié, avec les candidats générés en précision complète.
- temoin reproduit le réseau initial. fin ajoute le potentiel résiduel, local alloue deux sorties physiques et classe avec ces sorties. sanslatent supprime en plus la prédiction latente et la perte par paires. Ces deux changements sont confondus. lisse conserve 31 sorties, impose une cible continue isométrique et change le taux d'apprentissage latent. continu ajoute la perte par paires. fixe remplace la cible lente par une projection fixe. muet retire la tâche de langue. fr remplace la suite alphabétique par la prédiction d'un caractère. Les variantes ne doivent pas être interprétées comme des changements isolés sauf si le code ne modifie qu'un facteur.
- retour.csv explore une autoécoute sur un autre tirage avec les mêmes poids français. rotation.csv réentraîne les réseaux après rotation orthogonale des observations et des cinq cibles. confirmation.csv réentraîne sur les graines 31 à 50. Les fichiers _detail contiennent les effectifs et les sommes des erreurs au carré. jac estime une transformation locale. jac_pen ajoute une pénalité. garde ajoute la marge pour le bruit, explorée après lecture de la confirmation et non validée à l'aveugle. retour utilise directement les différences de prédictions. identite classe les candidats sous une hypothèse approximative d'identité. simple et inverse_delta créent des gestes libres. Les cibles sont propres. Seule l'autoécoute du centre est bruitée.
- gains.csv indique les réductions relatives en pourcentage. Une valeur négative signifie une dégradation. Les intervalles sont calculés par bootstrap des 20 couples entraînement et lot de cibles. Le banc principal emploie la moyenne des RMSE par graine et le banc retour une RMSE regroupée. Les expériences ne sont pas des mesures sur matériel.

## Paramètres et constantes

Les fichiers poids_fr_11.csv et poids_continu_11.csv décrivent chaque synapse du premier entraînement de test, choisi par numéro. La version française figure aussi dans le fichier indépendant Spykorbe_Poids_4096.csv. Chaque ligne donne les deux indices à partir de zéro, le rôle de lecture, la valeur initiale, W et T, puis les variations signées nettes et les sommes des variations absolues pour chacune des six tâches. Le bilan signé reconstitue W à 1e-12 près. Les fractions de partage.csv sont des proportions, directions.csv donne le cosinus entre variations nettes et non entre gradients simultanés.

Les 40 fichiers runs/*.npz fournissent pour chaque graine 11 à 30 les tableaux W, T, init, changes, absolute, tasks, fin et l. matrices_fr.npz et matrices_continu.npz regroupent les W et T par modèle. code_C.csv contient les 2 560 signes fixes. projection_fr_11.csv et projection_continu_11.csv contiennent Q. La matrice intermédiaire B = 0,65 C[4:6] T[:31]ᵀ est décomposée en U S Vᵀ et Q = U Vᵀ. Aucune matrice supplémentaire n'est optimisée. Q est recalculable depuis T. Les textes, le contexte de trois caractères et les codes de personnalité se trouvent dans langue.py. Le français utilise l'espace et les lettres a à z sauf w, sans accents. La tâche alphabet utilise les 26 lettres. Les deux tâches occupent les mêmes lignes dans des entraînements distincts.

Les taux appliqués par cycle sont 0,042 pour l'inversion, 0,036 pour la cible latente corrigée, 0,012 pour les écarts entre voisins, 0,03 pour le rappel et 0,02 pour la reconnaissance. La suite alphabétique utilise 0,06. Le français utilise une mise à jour de facteur 0,035 avec softmax sur des scores multipliés par 5. T suit W avec un coefficient de 0,01. Les taux n'ont pas la même signification pour toutes les pertes.

## Portage

choix.c prend W, C, Q, 32 gestes, la cible, la mesure du centre et un écart-type de bruit en unités normalisées. sigma=0 applique jac_pen. La fonction renvoie un indice et peut renvoyer -1 en cas d'erreur numérique. Valider les entrées en amont et rejeter toute autoécoute contaminée. Ce noyau ne gère ni acquisition, ni synthèse, ni apprentissage. Aucune dépendance ESP-IDF, aucune mesure de latence ou d'énergie sur carte.

## Références de principe

- https://arxiv.org/abs/2506.09985
- https://github.com/facebookresearch/eb_jepa/tree/main/examples/ac_video_jepa
- https://huggingface.co/docs/transformers/fr/model_doc/vjepa2

Le mini-modèle et les chiffres proviennent du banc local. Les références expliquent la prédiction conditionnée par l'action et la planification, sans valider une voix sur microcontrôleur.
