# Apports du dépôt `gat45/spykorbe` au projet `spykorbe-jepa` — 23/12/2026

## Intégré dans mon projet
- **`conscience.h` révisé** (version intégrée au dépôt `spykorbe`, commit `207d6b0`) :
  - `self_skill` comparé à la **meilleure** des références persistance / moyenne lente (`err_mean`), car +0,5 contre la
    persistance seule peut venir de bruit sans structure ;
  - `initiative` ne compte plus les événements extérieurs (console, conversation Muse, pose) pendant 3 s via
    `conscience_external()` (appelé dans `orb_console` de mon `gov.h`) ;
  - `metacog`, `continuity`, `mirror*` renvoient `null` tant que le SNN est muet ;
  - `mirror_lag` (prédiction retardée de 50 pas) comme vrai contrôle en plus de `mirror_other` permuté ;
  - détecteur à deux chemins conservé (`events`, `ev_fast`, `ev_slow`).
- Build : **`e7dc27254710a9289628dc5dab79fe46d273529c2a9659b8835c1331d000b8e9`**, non flashé.

## À reprendre (utile, pas encore intégré)
1. **Voix locale française sans Muse — PicoTTS** (`components/picotts/`, `main/voix.c/h`, pack `voix-ta` 381 936 o +
   `voix-sg` 833 236 o en flash) : `>dis=<texte>`, `>voix`, `>voix=on|off`. Mesuré : phrase 1 = 5 832 ms de son,
  moteur prêt 73 ms, premier son 710 ms, trous 0 ; ~63 % d'un cœur sur `picotts/p3`. Alternative sérieuse aux
  voix Piper pour les tests de timbre sur la carte.
2. **Conscience de soi et style dans `main/persona.h`** : `EG_CONSCIENCE_SOI` (qui parle, deux registres Bleu /
   Spykorbe, SNN + JEPA comme corps mesuré) et refonte du registre soutenu (constat → distinction → ouverture,
   2–4 phrases, une notion philosophique). Matière directe pour la charte d'éloquence/cohérence de l'agent.
3. **`bleu_jepa.h` 26 entrées** (11 faces + 11 matériel + 4 traces de conversation Muse), état de la base dans
   `evergost.consult` (`jepa_surprise`, `jepa_skill`, `elan`), persistance NVS (`n_demarrage`, `repris`),
   et outils `api_bleu.py` : `jepa`, `poids`, `notes_cherche` (lecture seule).
4. **Croissance du SNN quand le CPU est libre** (`gov.h`, commit `51f58c8`) : >40 % d'inactivité pendant 10 s →
   `orb_boost()` (+25 %, ×4 max), garde au-dessus de 30 %, console `>orb.grow`. À croiser avec nos marqueurs
   `conscience` (initiative / auto-prédiction) pour voir si la croissance aide l'auto-prédiction.
5. **LLM local P4 + Engram** (`main/llm/`, 327 k param. Q8 + 411 k Engram en flash, KV en PSRAM, tâche dédiée,
   console `llm.*`) : 8,3 jetons/s sans Engram, 7,3 avec ; 26/26 bit-exact ; **style TinyStories, pas de
   conversation, aucune émergence** — utile pour générer du texte local, pas pour la voix.
6. **Page « Mesures »** (`muse_stats_tile.c`, `bleu_stats.h`) : CPU, RAM/PSRAM, température, batterie, neurones,
   croissance, gain JEPA, surprise, historique 60 points.
7. **Résultat négatif de réentraînement LLM** (`mesures/reentrainement-llm-2026-12-23.json`,
   `outils/experts/reentraine.py`) : gains ciblés (répliques/docs) mais récits +7 %, **non adopté** — bon exemple
   de protocole multi-tirages à conserver.
8. **`docs/SPEC_PAS_EVENEMENTIEL_SNN_2026-12-22.md`** : spécification non implémentée pour un pas SNN événementiel
   (ne mettre à jour que les neurones actifs / `in` touché) — piste de gain CPU/énergie à côté du détecteur
   deux chemins.

## Notes
- Le dépôt `spykorbe` a des modifications non committées dans `voix.c/h`, `muse_voice.c`, `bleu.c`,
  `muse_stats_tile.c`, `bleu_jepa.h`, `gov.h`, `muse_chat_session.cpp` + `main/repertoire.h` (travail en cours
  de l'autre agent, non repris ici).
