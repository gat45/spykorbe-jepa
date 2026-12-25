# Issue #16 — « divergence des canaux » : ce que c'était vraiment, et la correction intégrée

Date : 25/12/2026. Réponse au rapport `convergence-poids-2026-12-24` (issue #16). Aucun poids écrit sur COM7 ; COM7 n'a pas été touché. Variante testée sur COM6 uniquement.

## 1. Le P0 « face8 = −4 293 → −1 220 419 » n'est pas une divergence des entrées

Les nombres `face*=…` affichés par `bleu.latent` (section `canaux:`) ne sont **pas** les entrées normalisées `x[j]` : c'est le gain par canal `1 − eh[j] / min(ep[j], em[j])` (erreur de la tête comparée à la meilleure référence naïve). Pour un canal **constant ou quasi constant** (face8, mouvement, canaux Muse à zéro), `min(ep, em)` tend vers ~0 et le ratio `eh / r` dérive sans borne : d'où −4 293 puis −1 220 419, une valeur qui « explose » à l'affichage sans qu'aucune entrée ne sorte de [−4, +4].

Preuve dans le code (`bleu_jepa.h`, déjà présent en 725eea3) :
```c
x[j] = d / sqrtf(a->var[j] + 1e-4f);
x[j] = x[j] > 4 ? 4 : x[j] < -4 ? -4 : x[j];   /* |x| <= 4 */
```
Une entrée normalisée ne peut donc jamais valoir 10^6. Le vrai bug est le **ratio affiché pour un canal constant** (corrigé par Claude dans `8d9e5db` : afficher `constant`). Les autres constats du rapport restent valables (variance effondrée sur z2…z7, P qui dérive, H concentrée, canaux morts, stats runtime remises à zéro au boot) ; la persistance `mu/var` est bien dans `BleuJepaAcquis` avec les poids, mais le rejeu d'un instantané de 30 min explique le recul des compteurs (n 135 596 → 131 947).

## 2. Correction intégrée dans `spykorbe-jepa`

Dans `components/muse/avatar/bleu_jepa.h` (copie 1.75C **et** variante S3-18) :
- **Affichage** : `canaux:` affiche `constant` quand `min(ep, em) < 1e-3` ; tout gain est borné à ±99 (plus de −1 220 419).
- **Plancher de variance** : `varj = max(var, 1e-6)` avant le z-score, et `var` re-planchée après mise à jour ; le clip ±4 est conservé.
- **Décorrélation douce du latent** (terme covariance VICReg, petit pas `2e-4`, repris de `8d9e5db`) : chaque ligne de `E` s'écarte des axes corrélés quand `hist > 200`, sans casser l'ordre de Sanger.
- **Métriques de l'issue 16** ajoutées à `bleu.latent` : `rang_effectif`, `part_z0`, `correlation_max(z_i,z_j)`, `ecart_E_Et` (calculés sur la covariance **centrée** `zc`).

Non repris du rapport (non mesuré ou risqué) : borne spectrale de `P` (SVD en C), suppression de `H`, élagage des colonnes mortes, STDP/MoE — à faire un par un avec ablation témoin.

## 3. Builds et vérification
- 1.75C : `a6a2b52e2cef7d7f90f09ff61684842bb61bed5698e37f8a0efe4c3a0604937f` (3 018 752 o) — **non flashé sur COM7**.
- Variante COM6 : `135e87535a0975c07524c3f26e1cb0e256705c8f5ec9e39673713db98905cd36` — flashée sur **COM6**, `experts.bin` reflashé à `0xC30000`.
- COM6 : `orb.jepa=reset` puis `orb.jepa` → `n=53 gain=+0.129 gain_tetes=+0.129 p_skill=+0.307 err_latente=0.0146 err_latente_persist=0.0210 zvar=0.004,0.014,0.020,0.001,0.003,0.004,0.015,0.002` ; `>pack` 4 fichiers `crc=ok`.
- La variante n'a pas `bleu.latent` (copie plus ancienne) ; la fonction corrigée est compilée dans le 1.75C public et la variante.

## 4. Ce que dit la littérature, appliqué / pas appliqué
- DreamerV3 (symlog) : borne les entrées — déjà ±4 ici ; ajout du plancher de variance.
- VICReg / Barlow Twins : terme covariance intégré (décorrélation douce) ; le terme variance (hinge γ) reste à tester, car forcer la variance sur des canaux constants fabrique du bruit.
- BYOL / I-JEPA : cible EMA et perte latente ; métrique `ecart_E_Et` désormais exposée.
- Jacob et al. (quantification) / Switch (MoE équilibré) / STDP trois-facteurs : après les étapes 1–2, avec ablation témoin.

## 5. Retour du 25/12 : « constant » masque un signal prévisible + mesure à n=53 avant hist>200

Corrigé :
- Le libellé `constant` repose maintenant sur la **variance nulle** (`em[j] = E[x_j^2] < 1e-6`), pas sur `min(ep, em) < 1e-3`. Un canal variable mais très persistant (faible erreur de persistance) est affiché `lent` ; les autres gardent leur gain borné ±99.
- Les métriques `rang`, `z0`, `corrmax`, `ecart_E_Et` et `hist` sont désormais aussi imprimées par `>orb.jepa` (les deux copies), donc visibles seulement après `hist > 200` ; le relevé précédent à n=53 ne testait pas la décorrélation.
- Mesures COM6 (variante, 25/12) après reset : à **n=206/hist=206** `rang=1.06/8 z0=9% corrmax=+1.00(z2,z1) ecart_E_Et=0.0112` ; à **n=1110** `rang=2.28/8 z0=2% corrmax=+0.86(z6,z2) ecart_E_Et=0.0303` ; `p_skill` 0.295 → 0.537. La décorrélation agit (rang +, corrélation max −) mais, comme les 60 simulations de Claude le montrent (+2,4 % de rang, −0,26 pt de score P), elle ne garantit pas un meilleur score prédictif : à évaluer par ablation témoin séparée.

## 6. UI synchronisée depuis `spykorbe` HEAD (`8d9e5db`, `5b9b307`)
- `muse_stats_tile.c` : vue SAVOIR à 13 lignes (ajout **Lettres**, **Savoir**) ; pied de page avec la fréquence de la voix ; `shell.h` opt_faces2 (faces rondes) ; `noise_control.cpp` plafond link.register 10 240 o.
- `main/lettres.c` (modèle LMO1 par lettres, lu dans `modeles+0xB00000`), `voix.c` (styles `origine…robot`, `voix.style`, timbre NVS, arène PicoTTS 1,1 Mo partagée), `esp_picotts.c`/`picotts.h` (arène), `bleu.c` (gestion arène), `bleu_outils.c` (descriptions raccourcies, `savoir_n`, `lettres_console`), `console-bleu.html` (boutons « Le Bleu parle (lettres) » et « Voix du Bleu »), `outils/carnet/lettres_moe.py`/`lettres_export.py`.
- 1.75C reconstruit : `ad28418dc2241fab…` (non flashé sur COM7). Variante COM6 : `20284b56587bc629…` flashée (sa copie plus ancienne n'a pas `bleu.latent` ni les lettres, mais a la correction `constant`/métriques dans `orb.jepa`).
- Nouveaux fichiers reçus `Spykorbe_Six_Code_Essais.zip` et `Spykorbe_Topologie_CV.pdf` : extraits sur `E:\temp\opencode\`, pas encore intégrés.

## 10. S3-18 : SD et MoE LMO1 (25/12)
- `lettres.c` : le MoE LMO1 est lu dans `modeles+0xB00000` sur 1.75C, ou à défaut dans `/sdcard/orbe/lettres.lmo` sur S3-18 (`lmo_read` commun, en-tête/tenseurs via fichier SD) ; arène PicoTTS optionnelle (symboles faibles) pour que la variante compile sans l'arène.
- Décodage optimisé : température 0,75, pénalité de répétition 1,4 sur les 32 dernières lettres, noyau (seuil e^-5) — au lieu de température 0,8 plein vocabulaire.
- Modèle le plus gros disponible : LMO1 d192/L4/E8/F384 = 718 657 paramètres denses + 4 718 592 paramètres experts (32 experts, 3 172 000 o), copié dans `firmware-bin/lettres.lmo` → à copier sur la SD sous `/sdcard/orbe/lettres.lmo` (le PC ne peut pas écrire la SD de la carte).
- Variante reconstruite et flashée sur COM6 (`b4deb7ba…`) : `>lettres` répond `modele=non` sans le fichier SD (chemin SD compilé) ; dès que `lettres.lmo` est sur la carte, il se charge.
- 1.75C reconstruit : `d8ed4cba…` (non flashé sur COM7).

## 11. RAM DMA de la 1.8 : cause et correction (doc esp_lvgl_adapter)
Instrumentation `heapdbg` : DMA libre 72 K après ble_start → 55,8 K (`esp_lv_adapter_init`) → 52,1 K (panneau) → 35,6 K (bandes) → 27,1 K (`esp_lv_adapter_start`) → ~4 K après les widgets → audio refusé (12 512 o).
Correction tirée de la doc officielle `esp_lvgl_adapter` (`esp_lv_adapter_config_t.stack_in_psram` : « Allocate LVGL task stack in PSRAM when available ») + tampons de bandes divisés par 2 :
- `adapter_cfg.stack_in_psram = true` (variante S3-18 et 1.75C) : pile LVGL 8 K en PSRAM ;
- `LCD_CHUNK_BYTES = BSP_LCD_H_RES * 4 * 2` (au lieu de ×8×2) : 2×2 944 o au lieu de 2×5 888 o.
Résultat sur COM6 (`2324697b…`) : DMA 41 167 o libres après `adapter_start`, `UI built: free internal 48811`, **`muse_audio: audio ready` + self-test micro/playback `capture 16135 Hz, playback 16162 Hz`**, `>dis=Bonjour…` → **`@voix je parle`, phrase 1 ok 2 284 ms de son, 0 coupure**, `sd=1`, `>lettres` depuis SD **modele=oui** (génération 4,5 lettres/s). 1.75C reconstruit : `1e8359dd…` (non flashé sur COM7).

## 12. MoE LMO1 : cache experts à 2 entrées/layer + cycle d'entraînement (25/12)
- `lettres.c` : second emplacement d'expert par couche (`buf2[MAXL][2]`, `charge2`, `cache2`) quand le budget PSRAM le permet (contexte 234 au lieu de 256) ; `expert()` cherche dans les 2 emplacements par couche et promeut le plus récent (LRU-2). Les experts restent lus depuis la SD sur S3-18 (ou modeles+0xB00000 sur 1.75C). La RAM interne libre (~40 Ko) est plus petite qu'un expert (~76 Ko int4) : le cache reste en PSRAM, le minimum utile.
- Mesure COM6 : 59 lettres en **12,18 s / 4,8 l/s** (vs 13,07 s / 4,5 l/s), `contexte=234`.
- Entraînement : `outils/carnet/lettres_moe.py` (d192/L4/E8/F384, 4,7 M paramètres experts) → `lettres_export.py` (LMO1) → `outils/carnet/lettres_upload.py --port COM6 --fichier …` qui écrit sur la SD via `sd.begin/data/end` (base64, aquittement du total, jamais de doublon). Fournir un corpus et une GPU pour relancer : `python lettres_moe.py --D 192 --L 4 --E 8 --F 384 --minutes 30 --sortie lettres_moe` puis export/upload.

## 13. Test int2/int3 des experts LMO1 (25/12)
Test numpy sur lettres_val.u8 (20x256 lettres, rejoue LMO1) : int4 reference **0,805 bits/lettre** ; int3 **0,904 (+0,10)** ; int2 4 niveaux **3,400** ; int2 3 niveaux **2,699** -> int2 inutilisable (perte enorme), int3 acceptable mais total ~2,56 Mo > apps 2 Mo. Rejete. Cache generalise a N emplacements/layer (LRU) dans lettres.c avec garde contexte >= 192 ; XIP desactive test -> crash boot (abandonne, XIP remis). Etat COM6 : modele=oui SD, build 835bf365 (2 slots, ctx ~219).

## 14. S3-18 repartitionnée : MoE LMO1 en flash (25/12)
- Nouvelle table `partitions_muse.csv` (16 Mo) : `files` déplacée à **0x830000** (4 Mo, inchangée en contenu : journal 1er Mo, pack experts à `files+2Mo` = **0xA30000**) ; `apps` (2 Mo) et `mg_queue` (1,8 Mo) retirés (inutilisés) ; nouvelle partition **`modeles` 0x50 à 0xC30000, taille 0x3D0000 (3,8125 Mo)** jusqu'à 0x1000000.
- `lettres.c` : `modeles` lu à l'offset 0 si l'en-tête LMO1 y est (S3-18), sinon à 0xB00000 (1.75C), sinon SD. `lmo_read` utilise `M.flash_off`.
- Flash COM6 : `partition-table.bin` (0x10000), app (0x20000), `experts.bin` (0xA30000), `lettres.lmo` (0xC30000). Boot OK : `>pack` 4 fichiers `crc=ok` (depuis `files` déplacée), `>lettres` → **`3172000 o en flash`**, `modele=oui`, `sd=1`, `psram_free_kb=2223`.
- **Vitesse** : `lettres.muet=Bonjour, je suis le Bleu et` → 79 lettres en 8,87 s = **8,9 lettres/s** (vs 4,8–5,6 depuis la SD), contexte **235**, 192 experts lus en flash.
- Capacité restante dans `modeles` : 3 997 696 − 3 172 000 = **825 696 o** : un futur MoE plus gros jusqu'à ~3,8 Mo (ex. 10 experts/couche int4 D192 L4 ≈ 2,96 Mo d'experts + 0,74 Mo tronc) y tient sans SD, avec le même format.
- Commande de flash complète (COM6) : `esptool --chip esp32s3 -p COM6 write-flash 0x10000 firmware-bin/partition-table-s3-18.bin 0x20000 firmware-bin/muse-gadget-s3-18.bin 0xA30000 outils/experts/experts.bin 0xC30000 firmware-bin/lettres.lmo`.

## 15. LMO1 QAT+KD (zip Spykorbe_LMO1_SENS) flashé COM6 (25/12)
- Modele prioritaire du zip : meme_qat_kd.lmo (E8 F384, 3 172 000 o, format LMO1 identique) ; F512 qat_kd.lmo (3 974 816 o) non retenu par l'audit (pas de gain vs F384, marge 22 880 o).
- Copie repo firmware-bin/lettres_qat_kd.lmo ; flash 0xC30000 sur COM6. Verifie : >lettres modele=oui V=119 D=192 L=4 E=8 F=384 en flash ; generation 75 lettres en 6 923 ms = 10,8 lettres/s (contexte 232, 209 experts lus) ; >sens.banc 18/18 0/8 OOD ; SD/audio/pack non touches.
- L'audit note : cout moyen en baisse (+4,16 a +6,26 % reserve), generation libre encore peu coherente ; pas de remplacement de firmware recommande sur ces seuls essais.
- Zip Spykorbe_Ternaire_Natif non exploite dans cette passe.
