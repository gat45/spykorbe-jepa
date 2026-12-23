/* voix.h 23/12 — voix locale du Bleu, sans Muse ni Wi-Fi (PicoTTS fr-FR). */
#pragma once
#include <stdbool.h>
bool bleu_dire(const char *texte);   /* copie le texte ; false si déjà en train de parler, appel en cours ou son coupé */
void bleu_taire(void);
bool bleu_dire_reg(unsigned reg, const char *texte);   /* reg 1 le Bleu, 2 Spykorbe : timbre propre à chacun */
bool bleu_muse_joignable(void);     /* Muse activée et joignable */
/* Interrupteur Muse (>muse=on|off, bouton de la page Mesures, NVS « bleu/muse ») : coupée, aucun appel ni note ne
 * part vers Muse (rien n'est enregistré pour plus tard) ; le Bleu répond avec sa voix locale. */
bool bleu_muse_active(void);
void bleu_muse_regle(bool on);       /* au démarrage, depuis la NVS */
void bleu_muse_change(bool on);      /* enregistré */
bool bleu_voix_active(void);         /* >voix=on|off, enregistré */
void bleu_voix_regle(bool on);       /* au démarrage, depuis la NVS */
void bleu_voix_depart(void);         /* une fois, tâche à pile interne */
bool bleu_voix_console(const char *line);
