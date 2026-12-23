# PicoTTS local (DiUS esp-picotts)

Composant copié depuis https://github.com/DiUS/esp-picotts (branche par défaut au 18/12/2026).
Licences : Apache-2.0 (DiUS, dans les en-têtes) et SVOX AG (moteur `pico/lib`).
Voir `LICENSE`.

Seules les ressources françaises `pico/lang/fr-FR_ta.bin` et
`pico/lang/fr-FR_nk0_sg.bin` sont gardées. La langue est fixée par
`CONFIG_PICOTTS_LANGUAGE_FR_FR=y` et les ressources sont intégrées à
l'application (`CONFIG_PICOTTS_RESOURCE_MODE_EMBED=y`) dans
`firmware/orbe-llm/sdkconfig.defaults`. Changer de langue exige de recopier les
autres fichiers de `pico/lang/`.

## Changements SpykOrbe (23/12/2026)

- Ressources fr-FR lues dans le pack de modèles en flash (`picotts_set_resources`), pas dans l'application.
- Moteur appelé sous le verrou des écritures flash (application en PSRAM : le cache n'est pas coupé).
- Mémoire de travail (1,1 Mo) prise explicitement en PSRAM ; notification d'erreur appelée avant la fin de la tâche.
