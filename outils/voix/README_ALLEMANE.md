# Voix française cible (Benoît Allemane, voix de Morgan Freeman) — pré-rendu hors carte

## État
- La voix française officielle de Morgan Freeman est **Benoît Allemane** (1942–2025).
- Aucun modèle de voix n'est embarqué dans ce dépôt public. Le pack `modeles` actuel (280 phrases,
  8,86 Mo, Piper Gilles CC0) ne contient pas cette voix.
- Un modèle RVC existe hors dépôt (`AI-FR-Stuff/Benoit-Allemane-FR-RVC-V2-500-Epochs`, zip 324 Mo, sans
  licence) : il ne tourne pas sur ESP32-S3 et n'est pas publiable sans autorisation des ayants droit.

## Voie qui tient dans 29/30 Mo (sans poids sur la carte)
1. Sur PC, générer les phrases fixes du firmware avec la voix cible (RVC/XTTS autorisé, ou enregistrements),
   au format WAV 16 kHz mono.
2. Construire le manifeste JSON `{ "phrase exacte du firmware": "chemin/clip.wav", ... }`.
3. Encoder et packer :
   ```sh
   python outils/voix/banque_voix.py firmware manifeste.json modeles.bin \
       --base ancien_pack.bin --rapport rapport.json
   ```
   - mêmes 280 phrases que `fabrique_voix.py` (repertoire.h, persona.h, bleu.c, intentions.py, ecoute.h) ;
   - phrases absentes du manifeste : reprises de `--base` si fourni, sinon erreur ;
   - sortie BLEUPACK v1 (`voix-index`, `voix-gilles`, + `ecoute`/entrées supplémentaires du pack de base).
   - autotest sans voix : `--test-beep`.
4. Flasher le pack dans la partition `modeles` (`>projet/firmware/esp32s3-175/flash-modeles.ps1`).
5. Les phrases avec mesure réelle restent dites par PicoTTS ; le libre (texte arbitraire) reste PicoTTS
   (voix grave par registre 95–108 Hz) tant qu'aucun TTS neuronal licencié n'est embarqué.

## Limites
- Phrases fixes seulement ; pour du texte libre dans le timbre cible il faut un petit TTS neuronal
  entraîné/licencié (~3–7 Mo Q8) ou une conversion de voix légère, non disponible à ce jour.
- Ne pas publier de clones de voix réelle sans droits ; garder le dépôt privé pour tout essai de ce type.
