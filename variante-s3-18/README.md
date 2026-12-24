# Variante Waveshare S3‑Touch‑AMOLED‑1.8 (COM6, avec microSD)

Carte cible : **Waveshare ESP32‑S3‑Touch‑AMOLED‑1.8** — écran **368×448**, **16 Mo de flash**, **microSD**
(8 Mo PSRAM octal). Elle utilise le profil de build `s3-18` (pas le profil `s3` de la 1.75C).

## Ce que contient ce dossier
- `bleu_pack.c` : packs `BLEUPACK` lus en flash **et sur la SD** :
  - flash : 2 derniers Mo de `files` (`0xC30000` : LLM, Engram, PicoTTS) + partition `modeles` si présente ;
  - SD : `/sdcard/orbe/modeles.bin` (voix enregistrée `voix-index`/`voix-gilles`, `ecoute`) et
    `/sdcard/orbe/experts.bin` (repli).
- `ecoute.c` : gabarits DTW (/STT local) stockés sur SD (`/sdcard/orbe/gabarits.bin`) quand la partition
  `modeles` n'existe pas (cas de la 1.8 en 16 Mo).
- `sdkconfig.muse-waveshare-s3-18` : ajout de `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=1024` (allocations ≥1 Kio
  en PSRAM) pour libérer la RAM interne.
- Le reste vient de la source commune `firmware/` (`spykorbe-jepa`, `s_api=false` conservé, `savoir.h` inclus).

## Firmware flashé sur COM6 (24/12/2026)
- Binaire : `firmware-bin/muse-gadget-s3-18.bin`
- SHA‑256 : `3a3584bc5f903791a96f74d876d4cc20e2a98941bcf1458b3711701cbe3f116e` (3 018 752 o)
- Identité déclarée : `CONFIG_MUSE_DEVICE_MODEL_ID="muse-gadget-waveshare-s3-175c"` (se présente comme une 1.75C ; pilote d'écran 1.8 conservé)
- Audio/TTS : `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=256` + pile PicoTTS en PSRAM ; vérifié sur COM6 :
  `audio ready: 16000 Hz, 2 ch`, `>dis=Bonjour…` → `@voix je parle`, `picotts Task started`,
  `@spk stats frames=41600 writes=130 errors=0 gaps=0 drops=0 peak_dbfs=-1.0 rms_dbfs=-21.7`.
- Limite restante : pendant la synthèse PicoTTS, la RAM interne tombe à ~9 Ko et `sdmmc_cmd` échoue
  (`allocate_dma_buf not enough mem`) : la SD est indisponible tant que la voix parle (libérer ~16 Ko DMA).

## Utiliser la SD pour les modèles / la voix
1. Copier le pack voix enregistrée sur la carte SD :
   `/sdcard/orbe/modeles.bin` (construit par `outils/voix/fabrique_voix.py` ou `banque_voix.py`).
2. Les gabarits d'écoute appris (`>ecoute.apprends`) sont écrits dans `/sdcard/orbe/gabarits.bin` sur cette variante.
3. LLM/Engram/PicoTTS restent dans le pack flash `files` (`0xC30000`) ; `experts.bin` peut aussi être copié
   sur SD (`/sdcard/orbe/experts.bin`) comme repli pour `voix-index`/`voix-gilles`/`ecoute` et les lectures
   non-mmap ; `bleu_pack_map` (PicoTTS) reste sur la flash.

## Commandes
```powershell
# app sur COM6
.\projet\firmware\esp32s3-175\flash-bleu.ps1 -Port COM6 -Bin .\firmware-bin\muse-gadget-s3-18.bin
# pack experts dans files (0xC30000)
py -3.12 -m esptool --chip esp32s3 -p COM6 -b 460800 write-flash 0xC30000 .\outils\experts\experts.bin
```
