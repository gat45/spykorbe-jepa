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
- SHA‑256 : `aee5f54287f011aeec2d6e7a7bfd6de362154dad29d38e30ce4b3811302c5a49` (3 018 752 o)
- Build : `tools/muse/board.sh build s3-18` (sans wakeword, profil `waveshare-s3-18`)
- Flash app à `0x20000` par `flash-bleu.ps1 -Port COM6`, puis pack `outils/experts/experts.bin`
  à `0xC30000` (2ᵉ moitié de `files`, table 16 Mo de la carte vérifiée avant flash).
- Vérifié au boot : `>pack` → `files/transformer, engram, voix-ta, voix-sg crc=ok` ; `>savoir=biais de confirmation`
  → carte correcte ; `@tune ... api=0` ; `@orb ... "sd":1` ; `rhythm 100 pas/10 s late 0`.
- **Limite constatée** : `muse_audio: audio unavailable: 12512 B DMA needed, ~1.7–2 Kio libres` → voix locale
  coupée sur cette carte pour l'instant (RAM interne trop chargée par l'UI 368×448 / BLE). Piste : libérer
  ~12 Kio DMA (buffers LVGL/panneau en PSRAM, réduire les piles internes, ou config `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`
  plus basse) avant de compter sur le TTS local.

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
