# Poids communs : la logique, et pourquoi ça marche

Date : 24/12/2026. Source : banc `outils/labo_gestes/` (W 64×64, 4 096 poids, 6 tâches, 20 graines 11–30) et CSV `Spykorbe_Poids_4096.csv`.
Scripts reproductibles : `outils/labo_gestes/poids_communs/` (`analyse_poids_communs.py`, `train_tied.py`, `exp_tie20.py`). Travail hors carte, aucun firmware flashé.

## 1. La question

Pourquoi vouloir **une seule matrice W** pour écouter, prédire, parler et se relire ? Et que signifie « les poids convergent » quand les matrices, elles, ne se ressemblent pas ?

## 2. Ce que mesurent les 20 entraînements français

| Grandeur | Valeur |
|---|---|
| Similarité cosinus moyenne entre les 20 matrices W | **0,0147** (centrée 0,0136) |
| Similarité des **commandes motrices** (5 cibles, 10 valeurs) | **0,9996** (écart-type inter-runs 0,012) |
| Similarité de la sortie complète de la tête motrice | 0,656 |
| Coefficients de même signe dans les 20 runs | **0 / 4096** |

Conclusion : ce qui converge, c'est **la fonction produite** (les gestes), pas les coefficients. Les réseaux sont dans des jauges différentes : permutations, rotations, échelles. Deux conséquences :
- il ne faut jamais moyenner les poids de plusieurs entraînements ;
- « poids communs » veut dire **une même matrice à l'intérieur d'un réseau**, partagée entre plusieurs rôles, pas des valeurs identiques d'un run à l'autre.

## 3. Pourquoi partager les poids

### 3.1 Même coefficient, deux rôles complémentaires
Dans le banc, pour chaque entrée : `b = 0,35 + x·Wᵀ`, `h = φ(b)`, puis `score = h·Wᵀ`. Un coefficient `W[i,j]` agit donc :
1. sur la pré-activation du neurone `i` (poids d'entrée) ;
2. sur la sortie `i` quand on relit `h` (poids de lecture).

Exemple mesuré (graine 11, français) : `W[56,11] = +0,03641` (entrée 11 → neurone 56 « latent_23 ») et `W[12,56] = +0,02250` (neurone 56 → sortie 12 = lettre **e**). La contribution du neurone 56 au logit de « e » vaut en moyenne |0,0098| pour un logit moyen |0,3668| : petite, mais réelle et active. `W[56,12] = −0,03614` : la symétrie n'est **pas** naturelle, elle doit être apprise.

### 3.2 Transfert : ce qui est appris en écoutant modifie ce qui sert à parler
Toutes les tâches écrivent dans **la même** W. Parts des mouvements absolus sur les 20 runs français :
français **59,70 %**, prédiction latente 13,78 %, inversion 11,12 %, rappel 7,75 %, écoute 6,08 %, écarts locaux 1,57 %.
Un apprentissage de lecture français remodèle donc directement les coefficients qui servent au geste et à la prédiction du monde. C'est l'inverse d'un système où un module « lecture » séparé apprendrait sans jamais aider la bouche.

### 3.3 Régularisation et cohérence
- **Moins de degrés de liberté** : une matrice au lieu de six jeux de poids ; chaque exemple entraîne les six tâches à la fois.
- **Cohérence** : le code interne qui sert à reconnaître doit être le même que celui que la lecture décode ; le réseau ne peut pas apprendre une représentation d'un côté et une lecture incompatible de l'autre.
- **Boucle fermée** : `x → W → h → W → sortie`. L'inverse (retrouver le geste derrière un son) et le forward (prévoir le retour d'un geste) sont deux lectures de la même transformation. Pour « prédire ce qu'il y avait avant », on cherche l'entrée qui, passée par W, reproduit l'observation : l'adjoint de la transformation est disponible sans second modèle.

### 3.4 Pourquoi ça ne suffit pas de l'imposer après coup
Test : lire les caractères français avec les **colonnes** de W (`h·W[:, 7:33]`, donc Wᵀ) au lieu des lignes 7..32 apprises.
- Symétrie de W : `‖W − Wᵀ‖ / ‖W‖ = 1,40`, `cos(W, Wᵀ) = 0,025`.
- Lecture transposée à chaud : **4,7 %** de précision (hasard ≈ 3,8 %), 5,62 bits/jeton — inutilisable.
- W n'a aucune raison d'être symétrique si rien ne l'y force.

### 3.5 Le test décisif : entraîner avec les mêmes poids (tied readout)
On remplace la lecture française par **les colonnes 7..32 de W** : le poids qui amène l'information de l'entrée `k` vers le neurone `j` (`W[j,k]`) sert aussi à lire le neurone `j` pour la sortie `k`. Gradient complet (chemin lecture + chemin entrée), mêmes 700 cycles, mêmes hyperparamètres, 20 graines :

| Lecture français | Précision test | Bits/jeton | Écart vs lecture apprise |
|---|---|---|---|
| Lignes apprises `W[7:33]` (référence) | **37,96 % ± 0,39** | **2,765 ± 0,009** | — |
| **Transposée imposée** `W[:,7:33]` (mêmes poids, entraînés liés) | **35,49 % ± 0,31** | **2,935 ± 0,007** | −6,5 % relatif (IC95 [−8,6 ; −4,4]) ; +0,170 bit (IC95 [+0,150 ; +0,187]) |
| Symbole fréquent (témoin) | 22,5 % | 3,856 | −41 % |

Lecture : partager strictement les poids coûte **2,5 points de précision et 0,17 bit**, mais reste très loin au-dessus du témoin. Autrement dit, la contrainte de partage est **apprenable** ; elle n'est pas gratuite (le réseau doit organiser W pour qu'une même valeur serve dans les deux sens) mais elle ne casse pas la fonction.

### 3.6 Ce que le français change à la motricité (mesure dans nos runs)
`diag_final.csv` : erreur motrice (rappel des 5 cibles) = 0,0308 avec français, 0,0300 sans langue (`muet`), 0,0301 en continu. L'ablation « sans français » ne change donc pas la motricité dans ces runs. L'interaction indirecte plus forte décrite par Claude (remplacer les neurones du langage par ceux d'un entraînement sans français double l'erreur motrice) est une ablation **par neurones**, plus fine que la simple suppression d'une tâche : elle est compatible avec un partage où seuls quelques coefficients portent le couplage (ex. le chemin 11 → 56 → « e »).

## 4. Ce qu'il faut retenir pour l'Orbe

1. **Un seul W par réseau, utilisé deux fois** (courant + lecture) : c'est déjà le cas du banc ; c'est le principe à conserver dans le noyau embarqué (SNN partagé, code de tâche en entrée).
2. **Ne pas copier les poids d'un autre réseau** (ils sont dans une autre jauge) ; seule la fonction se reproduit (commandes 0,9996).
3. **Si l'on veut que la même valeur serve au forward et à l'inverse**, il faut l'entraîner liée (Wᵀ) ; l'imposer après coup donne 4,7 %.
4. **Tied readout est viable** : 35,5 % vs 38,0 %, à 0,17 bit près.
5. **Prédire l'avant** (geste ou caractère précédent) se fait avec le même W en inversion : pas de second modèle ; c'est la contrepartie du partage.

Limites : simulation 64×64 sur deux coordonnées, corpus français minuscule (2 phrases réservées, 142 transitions), aucun test sur carte ni sur voix réelle.
