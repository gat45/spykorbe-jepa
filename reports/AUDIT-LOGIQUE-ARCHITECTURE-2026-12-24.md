# Audit logique & architecture — `spykorbe-jepa` (24/12/2026)

## 1. Problèmes corrigés pendant l'audit

### 1.1 Fuite de données dans `apprend_parler.py` (corrigé)
- **Bug** : chaque carte de savoir et chaque référence produisait 2 paraphrases mises dans la même liste ; le split aléatoire par index pouvait placer la paraphrase 1 en train et la paraphrase 2 en test → le test mesurait de la mémorisation, pas une généralisation.
- **Correctif** : chaque exemple porte un `item_id` (`savoir:i`, `ref:j`, `style:...`, `dialogue:k`) et le split 5/6–1/6 se fait **par item** (11/71 cartes, 12/72 refs, 28/171 styles, 376/2260 dialogues en test).
- **Nouveaux chiffres honnêtes** (100 pas, 3,6 s CPU, adapter 41 472 param.) :
  | groupe tenu à l'écart | avant | après |
  |---|---|---|
  | savoir (11 cartes inédites) | 7,983 | **6,905** bits/jeton |
  | références (12 inédites) | 8,373 | **6,721** |
  | style | 7,509 | **6,531** |
  | dialogues | 6,930 | **6,283** |

### 1.2 Adaptateur d'état sans effet (corrigé partiellement)
- **Cause 1** : aucun exemple n'avait de sortie dépendant de l'état → le modèle n'avait aucune raison d'utiliser le contexte ; contexte correct et permuté donnaient exactement le même résultat.
- **Cause 2** : adaptateur d'état en deux facteurs `C x Wc` initialisé à zéro → signal négligeable.
- **Correctif** : `Wctx[22 x V]` direct + corpus à deux registres pour la même question (réponse « bleu » vs « spykorbe »), l'état encodant le registre.
- **Résultat** : `savoir=6,905` vs `savoir_ctx_permute=6,910` — l'adaptateur commence à utiliser l'état, mais l'effet reste faible (0,005 bit) : le contexte est synthétique (hash de catégorie/registre) et redondant avec le texte. **Il manque de vrais états JEPA/SNN enregistrés sur carte.**

### 1.3 Pont JEPA → LLM/outils manquant (corrigé)
- `bleu_jepa.h` n'exposait que `skill/surprise/ready` ; le vecteur latent `zp[8]` existait mais n'était pas lisible.
- Ajout de `void bleu_jepa_latent(float *z)` (lecture seule, 8 dims) et du tableau `latent` dans l'outil `bleu.jepa` (`bleu_outils.c`).
- Build OK : **`6d1d5e8530155cee832535f098e8e0f2fac13e27df51331b5b10f9371c951cfc`**.

### 1.4 Base de connaissances vérifiée
- `savoir.h` (71 cartes) testé sur PC (gcc) : « biais de confirmation », « paradoxe du menteur », « anaphore », « modus ponens », « comment utiliser la concession » → bonnes cartes ; « inexistant xyz » → aucune ; `>savoir=paradoxe de Fermi` OK.
- Câblage vérifié : `bleu_outils_console` est bien appelé par `bleu_console` (`bleu.c:456`), donc `>savoir=` et `>savoir` sont accessibles au port série ; `bleu.savoir` est dans la table annoncée à Muse.

## 2. Problèmes de logique / intégration restants

| # | Problème | Où | Impact |
|---|---|---|---|
| A1 | **Aucun chargeur carte pour les adaptateurs** : `apprend_parler.py` écrit un `.npz` (b, U, W, Wctx) ; le firmware n'a ni format C/header ni code d'inférence pour ces tenseurs ; `orbe_apprend.h` est un autre format (non déployé) | `outils/experts/apprend_parler.py`, `main/llm/` | les progrès hors carte ne sont pas utilisables sur l'Orbe |
| A2 | **État synthétique, pas les vrais JEPA/SNN** : `etat_texte()` hashe catégorie/texte ; le latent `bleu_jepa_latent` et `rates[11]` ne sont pas journalisés avec les dialogues | `apprend_parler.py`, `bleu_jepa.h`, `ecoute.c` | l'adaptateur d'état n'apprend rien de réellement transférable |
| A3 | **`savoir` inaccessible en écoute locale** : seuls la console et l'outil Muse (`bleu.savoir`, avec `dire=on`) l'utilisent ; les 22 intentions DTW n'ont pas de « philo / biais / paradoxe / référence » ; une demande vocale hors Muse tombe dans « pas compris » | `main/ecoute.c/h`, `outils/voix/intentions.py`, `main/bleu.c` | « il doit connaître et utiliser » n'est vrai qu'avec Muse ou le port série |
| A4 | **Deux bases non unifiées** : `refs_annees.h` (72) pour `bleu.culture`/`aiguilleur`, `savoir.h` (71) pour `bleu.savoir` ; pas de recherche croisée ni de priorité | `main/refs_annees.h`, `main/savoir.h`, `main/bleu.c` | réponses/références cloisonnées, doublons possibles |
| A5 | **Recherche heuristique sans confiance** : `savoir_trouve` compte des sous-chaînes ; requêtes ambiguës (« paradoxe », « rouge ») peuvent mal classer ; pas de seuil affiché | `outils/experts/genere_savoir.py`, `main/savoir.h` | réponses hors sujet possibles |
| A6 | **Génération manuelle** : `savoir.h` est généré par `genere_savoir.py` mais aucun test CI ne vérifie la synchro JSON→header ni les recherches | `outils/experts/`, `.github/workflows` | dérive possible entre `savoir_philo.json` et le firmware |
| A7 | **`bleu_jepa_latent` sans verrou** : copie de `bj.zp` pendant que le worker SNN écrit (torn read possible, 8 floats) | `avatar/bleu_jepa.h` | valeur de log/adaptateur ponctuellement incohérente, pas de crash |
| A8 | **Nom d'entrée legacy** `voix-gilles` dans `banque_voix.py` et `fabrique_voix.py` alors que la voix peut être une autre voix cible | `outils/voix/` | confusion ; ne pas renommer sans changer `main/voix.c` |
| A9 | **`savoir_console` placé dans `bleu_outils_console`** après `sound_play_banc` ; toute nouvelle ligne `savoir...` interceptée avant les autres consoles | `main/bleu_outils.c` | faible ; préfixe `savoir` réservé |
| A10 | **Capacité du LLM** : 327 k paramètres, 8 tok/s, ne raisonne pas ; même avec adaptateurs, l'évaluation reste à ~6,5–6,9 bits/jeton (loin d'une génération fiable) | `main/llm/` | « apprendre à parler, comprendre, raisonner » exige soit un modèle plus grand (3–8 Mo Q8, place dans `modeles` : ~7,1 Mo libres), soit du RAG/templates systématique |
| A11 | **Copie de sécurité divergente** : `s_api=false` dans notre copie alors que le dépôt source `spykorbe` a `s_api=true` | `firmware/main/notes.c` | tout resync depuis `spykorbe` doit re-appliquer le patch (étape automatisée dans nos scripts) |
| A12 | **Risque de suppression lors d'une synchro** : `rsync --delete` supprime les fichiers ignorés par git (`fr-FR_*.bin`, `epd420_cjk.bin`) voire des ajouts non suivis | nos scripts de copie | ne jamais utiliser `--delete` ; restaurer les binaires PicoTTS ; vérifier `git status` avant commit |

## 3. Ordre recommandé
1. Enregistrer sur carte des triplets `(latent JEPA 8, rates SNN 11, surprise/skill/potentiel, texte entendu, réponse)` — privé, sans distiller Muse — et remplacer `etat_texte()` par ces vecteurs réels.
2. Exporter `parle_adaptateur.npz` vers un header C + chargeur/branchement dans `bleu_llm.c` (format unique avec `orbe_apprend.h`), avec porte d'adoption : ne déployer que si les bits/jeton baissent sur des items inédits sans régression sur le reste.
3. Ajouter une intention locale `savoir` (ou router les inconnues locales vers `savoir_texte` avant « pas compris ») + une famille de phrases « philo/biais/paradoxe » dans `intentions.py` et le pack voix.
4. Unifier `refs_annees.h` + `savoir.h` derrière une seule API `savoir_chercher()` avec score et seuil, et ajouter un test CI JSON→header→requêtes.
5. Protéger `bleu_jepa_latent` par un snapshot (ex. `_Atomic` / double tampon) ; renommer `voix-gilles` seulement avec mise à jour simultanée de `voix.c`.
