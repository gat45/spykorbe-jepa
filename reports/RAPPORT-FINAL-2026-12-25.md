# Rapport final — Spykorbe / variante S3‑18 (25/12/2026)

Dépôt : `gat45/spykorbe-jepa` (branche `main`). Cible testée : carte 1.8 (COM6), **COM7 jamais touché**. Arborescence exhaustive : `ARBORESCENCE.md` (2 753 fichiers, 75,7 Mio).

## 1. Arborescence (vue synthétique)
```
spykorbe-jepa/
├─ firmware/                    # source 1.75C (compile, non flashée sur COM7)
│  ├─ main/                     # sens.c, sens_poids.h, lettres.c, ecoute.c, voix.c, bleu_outils.c,
│  │                            # journal.c, notes.c (console sd.*), savoir.h (74 fiches), …
│  ├─ components/muse/avatar/   # bleu_jepa.h, liens.h, gov.h, orb_memory.h, shell.h,
│  │                            # bleu_stats.h, conscience.h, vivant.h, pop.h, muse_pixel.c, …
│  ├─ components/muse/          # muse_stats_tile.c (vue SAVOIR 13 lignes), bleu_stats.h
│  ├─ components/boards/…       # board_waveshare_s3_175c.c / board_waveshare_s3_18.c
│  └─ parts/partitions          # partitions_muse.csv (variante) / 32 Mo (1.75C)
├─ variante-s3-18/              # correctifs propres à la 1.8 : bleu_pack.c, ecoute.c, voix.c, esp_picotts.c, sdkconfig, README
├─ firmware-bin/                # binaires compilés + modèles : muse-gadget.bin (1.75C), muse-gadget-s3-18.bin,
│                               # lettres.lmo, lettres_qat_kd.lmo, partition-table-s3-18.bin, SHA256SUMS
├─ outils/
│  ├─ api/                      # api_bleu.py (30 outils + /v1/chat/completions), README, test_api_bleu.py
│  ├─ experts/                  # apprend_parler.py, savoir_philo.json (74), genere_savoir.py, sens_pq.py, sens_pq2.py, sens_export.py
│  ├─ carnet/                   # lettres_moe.py, lettres_export.py, lettres_upload.py, test_int2.py
│  ├─ labo_gestes/              # banc 64×64, choix.c, poids_communs/ (tied readout, noyau commun)
│  ├─ voix/, gen_arborescence.py
├─ reports/                     # AUDIT …, RAPPORT-ARCHITECTURE-POIDS-UNIFIES, POIDS-COMMUNS…, SENS-PQ…, ISSUE16…, QUANTIFICATION-TERNAIRE…
└─ README.md, ARBORESCENCE.md
```

## 2. Fonctions et fonctionnement

### 2.1 Firmware carte (variante S3‑18)
| Module | Fonction | Fonctionnement |
|---|---|---|
| Partitionnement | `partitions-muse.csv` | 16 Mo : ota_0 0x20000, ota_1 0x420000, **files 0x830000 (4 Mo)**, **modeles 0xC30000 (0x3D0000 = 3,81 Mo)** ; apps/mg_queue retirés |
| MoE LMO1 | `lettres.c` | lit `lettres.lmo` dans flash `modeles` à offset 0 (1.75C : offset 0xB00000 ; repli SD `/sdcard/orbe/lettres.lmo`) ; tronc int8 737 584 o + 32 experts int4 2 434 048 o ; cache **2 experts/couche** LRU en PSRAM (contexte 232–235) ; décodage T 0,75 + noyau e⁻⁵ + pénalité répétition 1,4/32 |
| SENS | `sens.c` + `sens_poids.h` | hash FNV‑1a des n‑grammes de codepoints UTF‑8 2–4 → 1024 buckets signés ; U 8×1024 → V 32×8 → tête 12 ; **8 916 paramètres (~8,7 Ko int8)** ; seuil 0,80 ; branche dans `ecoute.c::demande_texte` avant Jaccard (table `vers_ec` corrigée) |
| Audio/voix | `voix.c`, `esp_picotts.c`, `board_waveshare_s3_18.c` | `stack_in_psram=true` + bandes 4 lignes (2×2 944 o) → 41 Ko DMA ; PicoTTS arène 1,1 Mo PSRAM + pile tâche en PSRAM ; voix unique « conteur » |
| Écoute | `ecoute.c` | reconnaissance DTW par enrôlement, gabarits sur SD (`/sdcard/orbe/gabarits.bin`) ; **5 outils ajoutés** : `bleu.latent`, `bleu.liens`, `bleu.examen`, `bleu.discute`, `bleu.nouvelle_demande` (table NVS `bleu/dem_x`, 32 entrées) |
| JEPA / SNN | `bleu_jepa.h`, `gov.h`, `liens.h` | E/E_t/P/H persistés + stats (`zvar/zm/zc/eh/ep/em/e_lat/elat_p/surprise`) format **JPB2** ; init E orthonormée ; décorrélation douce ; métriques `rang_effectif, part_z0, corr_max, ecart_E_Et` ; `liens_pas()` 24 signaux/s |
| Journal / persistance | `journal.c` | 2 secteurs alternés, séquence acceptée après CRC + parité + santé (`bleu_jepa_buffer_sane`) ; refus avant effacement |
| Console SD | `notes.c` | `>sd.begin=chemin`, `>sd.data=<base64>`, `>sd.end` → écriture SD depuis USB (upload `lettres.lmo`) |

### 2.2 Outils PC
- `outils/experts/sens_export.py` : entraîne SENS (déterminisme FNV), exporte int8.
- `outils/experts/sens_pq.py`, `sens_pq2.py` : prototypes/benchmarks 96 phrases + 37 OOD, comparaison rangs/dims/abstention.
- `outils/carnet/lettres_moe.py` → `lettres_export.py` → `lettres_upload.py` : entraînement MoE, export LMO1, envoi SD via console.
- `outils/labo_gestes/poids_communs/` : `train_tied.py`, `noyau_commun.py`, `analyse_poids_communs.py`.
- `outils/api/api_bleu.py` : API locale clé Bearer, fail-closed `api=1`, 30 outils, passerelle `/v1/chat/completions` (LLM `http://192.168.1.116:1337/v1`, clé `BLEU_LLM_KEY`).

## 3. Performances mesurées (COM6 sauf mention)
| Mesure | Valeur |
|---|---|
| Boot / SD / audio | `sd=1`, `audio ready 16000 Hz, 2 ch`, self-test micro+playback OK (`capture 16135 Hz, playback 16162 Hz`) |
| PicoTTS `>dis=Bonjour…` | phrase ok **2 284 ms**, premier son 1 681 ms, **0 coupure** |
| MoE LMO1 flash QAT+KD | **10,8 lettres/s** (75 lettres en 6 923 ms), contexte 232 |
| MoE voix (LMO1 + PicoTTS) | 7,4–7,5 lettres/s, phrase dite sans coupure (ex. 1 156–1 809 ms) |
| SENS | banc **18/18** justes, **0/8** faux accept OOD, seuil 0,80 ; 96 phrases test : 85,4 % exact (hors seuil), AUC softmax 0,86 ; `il fait beau demain` rejeté p=0,75 |
| RAM | SRAM 512 Ko (≈201 Kio tas utile) ; PSRAM 8 Mo → tas 4,64 Mo (XIP 3,36 Mo) ; PSRAM libre ~2,2 Mo après MoE ; DMA 41 Ko avant audio |
| Flash | 16 Mo : app 3,03 Mo en ota_0 ; `files` 4 Mo (journal 1 Mo + pack experts 1,98 Mo à 0xA30000) ; `modeles` 3,81 Mo (LMO1 3,17 Mo, marge 825 Ko) |
| Bancs PC | int4 0,805 bit/lettre ; int3 0,904 ; int2 3,40/2,70 ; ternaire −10,2 pts ; tied readout 35,49 % vs 37,96 % ; « passé » n'améliore pas la sélection |

## 4. Tests validés
- `>outils` : **19 outils**, dont les 5 nouveaux (latent affiche `rang_effectif`, liens `direct/indirect`, examen score, discute réponses correctes **après correction du mapping `vers_ec`**, nouvelle_demande NVS persistante).
- `>sens.banc` : 18/18 + 0/8 OOD ; crash `sv_hash` (cp[npos] non initialisé) **corrigé**.
- `>lettres` : `modele=oui V=119 D=192 L=4 E=8 F=384 en flash` ; `>pack` 4 `crc=ok` (depuis `files` 0x830000) ; reboot JPB2 `repris=10771` ; API `test_api_bleu.py` PASS (30 outils).
- Non-régression après flash : SD, audio, MoE, sens, JEPA OK.

## 5. Reste à faire (nécessite GPU opérationnel)
- **CUDA** : RTX 3060 12 Go visible (Windows + WSL `nvidia-smi`), **mais `torch` installé = 2.8.0+cpu** ; aucun torch dans le python WSL/pdvenv ; l'installation `torch cu128` a expiré (600 s). Il faut installer torch CUDA (ou un env conda) pour lancer l'entraînement.
- **LMO1 bouclé / mixte** : patch `lettres_moe.py` (`--couches --boucles --bits`, QAT STE + KD + gate par boucle), `lettres_export.py` (champ `boucles` octet 52, types int3/int5), `lettres.c` (boucle MoE/FFN, attention 1×, KV inchangé). Cibles : E16 F384 int4 bouclé 2×2 (~2,8 Mo) ou E12 F384 int3 (~3,5 Mo).
- **SENS bool + Brier/ECE** : tête « est-ce une demande ? », perte calibrée, confiance Jev `(pmax−1/n)/(1−1/n)`.
- **5 outils** : DTW d'apprentissage des demandes personnalisées (texte déjà fonctionnel) ; `bleu.poids`/`bleu.examen` avancé non portés.

## 6. Binaires et sommes
| Fichier | SHA‑256 | Taille |
|---|---|---|
| `firmware-bin/muse-gadget.bin` (1.75C, non flashé COM7) | `6873960b039972de956825710e061eea7c51e1bed89d02c96539c0305b30f423` | 3 084 288 o |
| `firmware-bin/muse-gadget-s3-18.bin` (COM6, flashé) | `914654c0d785ef0141add05c535b134c92aa6735f03f9ebea0a83c4c1a59064a` | 3 018 752 o |
| `firmware-bin/lettres_qat_kd.lmo` (flashé COM6 0xC30000) | `b85d86adb7d4e4e2dfa939b28e5067fab48af0d8c7c3256fcd3a7f2b95a6f1ac` | 3 172 000 o |
| `firmware-bin/lettres.lmo` (témoin) | `3edda5fef0ecbb5b10ffa28d0138c424e1637c52911020d9f53f32a9e79ca448` | 3 172 000 o |
| `firmware-bin/partition-table-s3-18.bin` | `ea5a82bbdcfddaa8bd755cf9ad4437d6754e7e3dfe9b865c3cdcf7343cbeddc6` | 3 072 o |

### Flash complet COM6
```
esptool --chip esp32s3 -p COM6 write-flash \
  0x10000 firmware-bin/partition-table-s3-18.bin \
  0x20000 firmware-bin/muse-gadget-s3-18.bin \
  0xA30000 outils/experts/experts.bin \
  0xC30000 firmware-bin/lettres_qat_kd.lmo
```

## Mise a jour 25/12 apres activation CUDA (RTX 3060, torch 2.8.0+cu128)
- Entrainement GPU E12 F320 (D192 L4, 48 experts, 721 729 denses + 5 898 240 experts) 30 min : val_bits_lettre 0,745 ; jamais vues 2,307 (vs 2,649 du modele d'origine) ; export LMO1 3 799 200 o (marge 198 496 o dans modeles).
- Flashe COM6 0xC30000 (firmware-bin/lettres_e12f320.lmo) : modele=oui V=119 D=192 L=4 E=12 F=320 en flash ; generation 51 lettres en 4 099 ms = **12,4 lettres/s**, contexte **256**, 154 experts lus ; texte 'Bleu. Je suis ton amis.'
- Conserve en repli lettres_qat_kd.lmo (E8 F384, 10,8 l/s, ctx 232).
