/* voix.h 23/12 — voix locale du Bleu, sans Muse ni Wi-Fi (PicoTTS fr-FR). */
#pragma once
#include <stdbool.h>
bool bleu_dire(const char *texte);   /* copie le texte ; false si déjà en train de parler, appel en cours ou son coupé */
void bleu_taire(void);
bool bleu_voix_occupee(void);        /* une phrase est en cours (ou se termine) */
bool bleu_ecoute_force(void);        /* ecoute.c : enrôlement en cours */
void bleu_ecoute_depart(void);       /* ecoute.c : une fois, tâche à pile interne */
/* Synthèse PicoTTS sans jouer (tests) : *pcm à libérer par heap_caps_free. Bloque jusqu'à la fin (15 s au plus). */
bool bleu_synth_muet(const char *texte, int16_t **pcm, unsigned *n);
bool bleu_synth_muet_tb(const char *texte, unsigned e100, unsigned pitch, int16_t **pcm, unsigned *n);   /* timbre imposé */
bool bleu_dire_reg(unsigned reg, const char *texte);   /* reg 1 le Bleu, 2 Spykorbe : timbre propre à chacun */
bool bleu_muse_joignable(void);     /* Muse activée et joignable */
/* Interrupteur Muse (>muse=on|off, bouton de la page Mesures, NVS « bleu/muse ») : coupée, aucun appel ni note ne
 * part vers Muse (rien n'est enregistré pour plus tard) ; le Bleu répond avec sa voix locale. */
bool bleu_muse_active(void);
void bleu_muse_regle(bool on);       /* au démarrage, depuis la NVS */
void bleu_muse_change(bool on);      /* enregistré */
/* Muse et la voix locale ensemble (>duo=on|off, 2e position du bouton, NVS « bleu/duo ») : appui court, la carte
 * répond elle-même ; appui long, Muse. Le Bleu garde ses initiatives à voix haute, Muse connectée. */
bool bleu_duo(void);
void bleu_duo_regle(bool on);
void bleu_duo_change(bool on);
bool bleu_voix_active(void);         /* >voix=on|off, enregistré */
void bleu_voix_regle(bool on);       /* au démarrage, depuis la NVS */
void bleu_voix_depart(void);         /* une fois, tâche à pile interne */
bool bleu_voix_console(const char *line);
