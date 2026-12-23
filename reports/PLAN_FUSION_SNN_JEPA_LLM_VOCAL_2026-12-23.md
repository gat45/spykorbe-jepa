# Fusion des poids SNN / JEPA et LLM vocal — plan chiffré (23/12/2026)

Rien n'est codé ni flashé à partir de ce plan. Chiffres de la carte mesurés sur COM7 le 23/12 (firmware ea108d31).

## 1. Ce que la carte peut accueillir (mesuré)

| Ressource | Libre | Marge gardée | Utilisable pour un modèle |
|---|---|---|---|
| RAM interne | 115 Kio (min 111 Kio) | tout | 0 (réservée à Wi‑Fi, audio, LVGL) |
| PSRAM (8 Mio) | 1 354 Kio | 400 Kio pour Muse/audio | **≈ 950 Kio** |
| Flash, partition `files` (4 Mio) | journal 1 Mio + notes 3 Mio (quelques Kio utilisés) | journal + 1 Mio de notes | **2 Mio** sans toucher la table des partitions |
| CPU | ≈ 70 % d'inactivité au total sur 2 cœurs | rendu + Muse | quelques % à 10 Hz |

**Taille maximale d'un modèle sur la carte** (int8, débit théorique ; la flash est lue en QSPI ≤ 40 MHz) :

| Paramètres | Où | Jetons/s max |
|---|---|---|
| 0,26 M | PSRAM | ~460 |
| 1 M | flash projetée en mémoire | ~20 |
| 2 M | flash projetée en mémoire | ~10 |
| 15 M et plus | ne tient pas | — |
| 1,5 G (LFM2.5‑Audio) | ne tient pas | — |

**Correction après lecture de gat45/p4 (`LLM_COMPARISON.md`)** : le tableau ci‑dessus suppose que tous les poids sont relus à chaque jeton. Ce n'est pas vrai pour les modèles à plongements par couche (PLE) : seule la partie dense (≈ 0,56 M pour TinyLM PLE) est calculée, les 25 M de plongements sont de simples lectures de lignes en flash. Avec la table des partitions actuelle (2 Mio libres), rien de plus gros ne tient. **En créant une partition `modele` dans les 16 Mio de flash non partitionnés (changement de table : ton accord est nécessaire, NVS et appairage gardés)**, ces modèles deviennent possibles :

| Modèle (d'après gat45/p4, non mesuré ici) | Taille | Débit annoncé sur ESP32‑S3 | Langue |
|---|---|---|---|
| TinyLM PLE (0,56 M dense + 25 M PLE) | ~14 Mo | 9,5 jetons/s | anglais |
| Needle 2 (45 M, 2 bits) | 14 Mo | 1,9 jeton/s | anglais, appels d'outils |
| TinyTalk 2 (8 M, Q4) | 4,5 Mo | 5 jetons/s | anglais |
| Transformer maison (328 k, Q8) | 340 Ko | à mesurer | français |
| GRU (42 k, Q8) | 42 Ko | à mesurer | français |

Aucun n'est un modèle français conversationnel validé ; aucun n'est vocal. La carte P4 (PFor‑180M, 44 Mo sur SD, 9 jetons/s annoncés) pourrait servir de « cerveau texte » voisin, interrogé en Wi‑Fi par la 1.75C.

Un LLM **vocal** (reconnaissance + synthèse + langage) ne tient pas sur la carte. Au mieux, un micro‑modèle de **texte** de 0,26 à 2 M paramètres : intention, choix de réplique Ever‑Gost, décision d'initiative (c'est le « micro‑LLM français 260K–1M » de l'issue #1).

## 2. Fusion SNN / JEPA

### État actuel (lu dans le code du firmware 1.75C)
Quatre apprenants séparés, chacun avec ses poids :
- SNN : 300 cellules LIF (100 actives + 200 de la population candidate), synapses fixes, lecture RLS/NLMS 4 sorties (`cortex.h`) ;
- modèle du monde matériel : NLMS sur 11 canaux (`gov.h`) ;
- modèle des faces : 11 prédicteurs linéaires (`muse_pixel.c`, `fwm`) ;
- 4 axes GHA en ligne (`muse_pixel.c`).
**Le JEPA neuronal (`hwj_step`) n'est pas dans le firmware 1.75C** : seul `hwj_sample` est appelé (issue #8, confirmé).

### Ce que dit la littérature
- Moyenner les poids de SNN les détruit ; concaténer ou partager un encodeur les préserve (étude fédérée sur matériel neuromorphique Akida). → « Fusionner » = **partager un encodeur**, pas faire la moyenne.
- JEPA à pointes : encodeur à pointes + prédicteur dans le latent + cible EMA à gradient arrêté (SpikWM 2611.22981, SG‑JEPA 2607.18412). EPM‑JEPA (2606.12979) : cible EMA et prédicteur qui s'adapte en ligne.
- Fusion de modèles SNN adaptés (Spike‑SFT 2612.01617) : hors microcontrôleur, utile seulement côté PC.

### Proposition « JEPA du Bleu » (3 étapes, chacune désactivable et mesurée contre la persistance)
1. **Encodeur partagé** `z = E(x)`, 8 dimensions, à partir des 11 taux des faces du SNN et des 11 canaux matériels (prolonge les 4 axes GHA existants). Cible `E_ema` (τ = 0,99), gradient arrêté.
2. **Prédicteur** `ẑ(t+1) = P(z(t), mode, voix)` en NLMS ; erreur mesurée dans le latent contre `E_ema(x(t+1))`. La surprise du Bleu devient `‖ẑ − z_cible‖`.
3. **Têtes** : le modèle du monde (11 canaux), le modèle des faces et la lecture du SNN deviennent des têtes linéaires sur `z`. Les poids principaux sont alors partagés au lieu d'être en quatre copies.
- Garde‑fous : variance par dimension (anti‑effondrement), comparaison à la persistance, `w.snapshot`/`w.restore` avant chaque essai. Si ça ne bat pas la persistance, l'expérience reste désactivée et le résultat négatif est consigné.
- Coût : ≈ 600 flottants (2,4 Kio de PSRAM), ≈ 2 000 multiplications par pas à 10 Hz : moins de 0,1 % d'un cœur.
- **Prérequis à décider** : le SNN est muet au repos (`cortex.h:80` éteint les cellules au repos, entrée nulle sans son). Sans une petite activité spontanée, `z` est constant au repos et rien n'apprend.

## 3. LLM vocal

- **La voix reste celle de Muse** (règle du propriétaire : pas de voix synthétique de remplacement).
- **Sur la carte** : seulement le micro‑modèle de texte du §1 (≤ 2 M paramètres), qui aide Ever‑Gost à choisir quoi dire ; Muse le dit.
- **Sur le PC, en secours, via l'API locale** (désactivée par défaut, `>api.on` ou outil Muse `bleu.api`) : un modèle parole‑à‑parole local, quand Muse est injoignable. Candidat raisonnable : LFM2.5‑Audio‑1.5B (GGUF, CPU possible, licence à vérifier). MiniCPM‑o 4.5 demande un GPU de 12 Go ; Moshi 24 Go et anglais seulement. La carte ne ferait que relayer micro et haut‑parleur (PCM 16 kHz = 32 Ko/s en Wi‑Fi).
- Rien de cela n'est commencé : à décider (voix de secours sur PC oui/non, et le micro‑modèle de texte d'abord).

## Sources
- SpikWM : https://arxiv.org/pdf/2611.22981v1
- SG‑JEPA : https://arxiv.org/pdf/2607.18412
- EPM‑JEPA : https://arxiv.org/html/2606.12979
- Spike‑SFT : https://arxiv.org/pdf/2612.01617
- Codage prédictif et SNN, revue : https://arxiv.org/pdf/2409.05386
- Exécution INT8 de modèles de langage à pointes sur CPU : https://arxiv.org/pdf/2606.03026
- LFM2.5‑Audio‑1.5B : https://huggingface.co/LiquidAI/LFM2.5-Audio-1.5B
- Modèles parole‑à‑parole ouverts comparés : https://vdf.ai/blog/open-source-speech-to-speech-models/
