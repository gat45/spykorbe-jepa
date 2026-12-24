/* bleu_stats.h 23/12 — mesures de la carte pour la page « Mesures » (muse_stats_tile.c).
 * Remplies par avatar/gov.h (dans muse_pixel.c), une fois par seconde. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define BLEU_JEPA_MAX 4000   /* tient dans un secteur de 4 Kio avec son en-tête */
#define BLEU_HIST 60         /* un point toutes les 10 s : 10 min */
typedef struct {
    int cpu[2];          /* charge de chaque coeur maintenant, % ; -1 inconnue */
    int cpu_orbe[2];     /* la même, lissée, quand l'Orbe est à l'écran */
    int int_kb, int_total_kb, psram_kb, psram_total_kb;   /* libre, total */
    int temp_c, batt_mv, rssi;   /* temp -1, batterie 0 : inconnues */
    unsigned neurones, base, croissances, plafond;   /* plafond : base x 4, borné */
    int gain_pm;         /* JEPA : gain contre la meilleure référence, pour mille (peut être négatif) */
    float surprise;
    unsigned pas;        /* pas d'apprentissage de toute la vie */
    bool jepa;
    int hist[BLEU_HIST], n_hist;   /* gain_pm, du plus ancien au plus récent */
} bleu_stats_t;
void bleu_stats_get(bleu_stats_t *s);
/* Flash (main/bleu_pack.c), en octets. */
typedef struct {
    uint32_t puce, occupe, systeme, app, app_place, nvs, nvs_total, fichiers, packs, packs_place, llm, voix, autres, file, vivant;
} bleu_flash_t;
void bleu_flash_bilan(bleu_flash_t *f);
/* Apprentissage par axe (main/ecoute.c, main/bleu.c). */
void bleu_ecoute_axes(unsigned *dem_ok, unsigned *dem_n, unsigned *prof_appris, unsigned *prof_vus, unsigned *phrases);
void bleu_gout_axes(unsigned *vus, unsigned *n);
bool bleu_prof_actif(void);
void bleu_prof_change(bool on);
/* État du modèle de langage et de la voix (main/llm/bleu_llm.c, main/voix.c). */
void bleu_llm_info(float *jetons_s, int *engram, int *charge);
int bleu_voix_info(void);   /* 0 absente, 1 prête, 2 parle */
#ifdef __cplusplus
}
#endif
