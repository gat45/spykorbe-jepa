// World model v2 + governor + console tools for the Orbe on the Waveshare S3 1.8.
// Included by muse_pixel.c after cortex.h, hw_probe.h and forecast.h (s3_18.py).
//
// World model: 8 hardware channels, each scaled to 0..1:
//   0 step cost (us/100 ms)   1 internal free (KB/320)   2 largest internal block (KB/320)
//   3 PSRAM free (KB/8192)    4 Wi-Fi RSSI ((dBm+100)/70) 5 IP packets in (/50 per step)
//   6 IP packets out (/50)    7 scheduling lag (ms/200)
// Input x (32): bias, the SNN's 11 face rates, Muse's 4 pose values, the 8 channels now and
// their 8 last changes. Per channel, three predictors are scored before they learn (as
// forecast.h): hold, NLMS on x, AR(4) on the channel's own changes; the mix uses only the
// ones that beat hold by 10%. "skill" = 1 - err/err_hold (>0: better than hold).
// "surprise" = mean over channels of (error / running error): ~1 as usual, >>1 something new.
// The governor reads next free RAM, next block and next lag from it.
//
// Console (USB, '>' lines, as Muse's own): orb.status, orb.gov=auto|lean|normal, orb.cells=25|50|100|auto,
// orb.thresh=<block KB>,<RAM KB>,<lag ms>. Answers start with '@orb '.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include "esp_attr.h"
#include "bleu_jepa.h"
#include "conscience.h"   /* DeepSeek 23/12, intégré avec corrections de mesure */
#include <stddef.h>

enum { WM_C = 11, WM_X = 16 + 2 * 11, WM_LAGS = 4 };   /* 0 us 1 int 2 blk 3 psram 4 rssi 5 rx 6 tx 7 lag 8 temp 9 batt 10 motion */
typedef struct {
    float x[WM_X], w[WM_C][WM_X], now[WM_C], prev[WM_C], next[WM_C];
    float a[WM_C][WM_LAGS + 1], lag[WM_C][WM_LAGS], err[WM_C][3], guess[WM_C][3];
    float skill[WM_C], surprise, err_mix[WM_C], cand[WM_C], err_cand[WM_C];
    unsigned seen, ready;
} OrbWorld;
static EXT_RAM_BSS_ATTR OrbWorld wm;   /* PSRAM: ~1.3 KB off internal RAM */
static float orb_lr_wm = .1f, orb_surp_ema = .1f;
/* 23/12 nuit : référence « moyenne » du modèle matériel, à côté de wm (dont la taille ne change pas). */
static float wm_mu[WM_C], wm_merr[WM_C]; static bool wm_mu_ok;   /* weights.py: réglables en direct (>w.*) */

static void wm_step(OrbWorld *m, const float pose[4], const float rates[11], const float now_in[WM_C]) {
    float now[WM_C];
    for (int j = 0; j < WM_C; j++) now[j] = isfinite(now_in[j]) ? orb_clip(now_in[j]) : m->prev[j];
    float norm = .02f;
    for (int i = 0; i < WM_X; i++) norm += m->x[i] * m->x[i];
    if (m->ready) {
        float s = 0; int ns = 0;
        for (int j = 0; j < WM_C; j++) {
            if (!isfinite(now_in[j])) continue;   /* snn_wm.py: non mesuré, rien à apprendre */
            float d = now[j] - m->prev[j], em = now[j] - m->next[j];
            { float e = now[j] - wm_mu[j]; wm_merr[j] += .02f * (e * e - wm_merr[j]); wm_mu[j] += .01f * e; }
            s += fminf(em * em / (m->err_mix[j] + 1e-6f), 9.f);   /* snn_wm.py: terme plafonné */
            ns++;
            m->err_mix[j] += .02f * (em * em - m->err_mix[j]);
            float ec = now[j] - m->cand[j];   /* the mix's own error, used or not */
            m->err_cand[j] += .02f * (ec * ec - m->err_cand[j]);
            for (int c = 0; c < 3; c++) {
                float g = now[j] - m->guess[j][c];
                m->err[j][c] += .02f * (g * g - m->err[j][c]);
            }
            float e1 = now[j] - m->guess[j][1];
            for (int i = 0; i < WM_X; i++) m->w[j][i] += orb_lr_wm * e1 * m->x[i] / norm;
            float an = 1e-6f, e2 = d - m->a[j][WM_LAGS];
            for (int k = 0; k < WM_LAGS; k++) { an += m->lag[j][k] * m->lag[j][k]; e2 -= m->a[j][k] * m->lag[j][k]; }
            for (int k = 0; k < WM_LAGS; k++) {
                float v = m->a[j][k] + .3f * e2 * m->lag[j][k] / an;
                m->a[j][k] = !isfinite(v) ? 0 : v > 1.5f ? 1.5f : v < -1.5f ? -1.5f : v;
            }
            m->a[j][WM_LAGS] += .02f * e2;
            for (int k = WM_LAGS - 1; k > 0; k--) m->lag[j][k] = m->lag[j][k - 1];
            m->lag[j][0] = d;
            m->skill[j] = m->err[j][0] > 1e-9f ? 1 - m->err_mix[j] / m->err[j][0] : 0;
        }
        if (m->seen >= 16 && ns) m->surprise += orb_surp_ema * (s / ns - m->surprise);   /* not while the averages start at 0 */
        if (m->seen < 1000000) m->seen++;
    } else { memset(m->lag, 0, sizeof m->lag); m->surprise = 1; }
    if (!wm_mu_ok) { memcpy(wm_mu, now, sizeof now); wm_mu_ok = true; }
    m->x[0] = .1f;
    memcpy(m->x + 1, rates, 11 * sizeof(float));
    memcpy(m->x + 12, pose, 4 * sizeof(float));
    for (int j = 0; j < WM_C; j++) { m->x[16 + j] = now[j]; m->x[16 + WM_C + j] = m->ready ? m->lag[j][0] : 0; }
    for (int j = 0; j < WM_C; j++) {
        float change = 0, ar = m->a[j][WM_LAGS];
        for (int i = 0; i < WM_X; i++) change += m->w[j][i] * m->x[i];
        for (int k = 0; k < WM_LAGS; k++) ar += m->a[j][k] * m->lag[j][k];
        m->guess[j][0] = now[j];
        m->guess[j][1] = orb_clip(now[j] + change);
        m->guess[j][2] = orb_clip(now[j] + ar);
        float sw = 0, sx = 0;
        if (m->ready && m->seen >= 16)
            for (int c = 1; c < 3; c++) if (m->err[j][c] < .9f * m->err[j][0]) {
                float e = m->err[j][c] + 1e-12f, wg = 1 / (e * e);
                sw += wg; sx += wg * m->guess[j][c];
            }
        /* Never worse than holding the last value: measured 18/12, the step-cost channel's mix was 46%
           worse than hold (its cost includes preemption by Muse's tasks, which nothing here predicts). */
        m->cand[j] = sw > 0 ? orb_clip(sx / sw) : now[j];
        m->next[j] = m->err_cand[j] <= m->err[j][0] ? m->cand[j] : now[j];
        /* 23/12 nuit : jamais pire que la moyenne non plus. Mesuré : sur ces canaux la moyenne bat souvent la
           persistance ; si ni le mélange ni la persistance ne la battent, on prédit la moyenne. */
        if (m->seen >= 64 && wm_merr[j] < m->err_cand[j] && wm_merr[j] < m->err[j][0]) m->next[j] = orb_clip(wm_mu[j]);
        m->prev[j] = now[j];
        m->now[j] = now[j];
    }
    m->ready = 1;
}

/* ---- On-board agent (agent/agent_infer.h + agent_weights.h from train_agent.py) ----
 * Every 10 s it summarises the last 10 s of probe samples exactly as teacher.py does, adds the
 * governor level and decides one tool call (or none), applied through orb_console. Off until
 * validated: >orb.agent=on|off. Without trained weights the build leaves it out. */
#if __has_include("agent_weights.h")
#include "agent_infer.h"
#define ORBA_N 128
typedef struct { uint16_t intk, blk, mink, psram; int16_t rssi; uint8_t wifi, mode; uint16_t rx, tx, lat; uint32_t us; int64_t t; } OrbaSample;
static EXT_RAM_BSS_ATTR OrbaSample orba_ring[ORBA_N];
static unsigned orba_head, orba_count, orba_on, orba_decisions;
static volatile unsigned gov_level;   /* defined with the governor below */
bool orb_console(const char *line);
static int orba_last = -1;
static int64_t orba_next_us;
static void orba_push(const OrbaSample *s) {
    orba_ring[orba_head] = *s; orba_head = (orba_head + 1) % ORBA_N;
    if (orba_count < ORBA_N) orba_count++;
}
static void orba_step(int64_t now) {
    if (!orba_on || now < orba_next_us || orba_count < 10) return;
    orba_next_us = now + 10000000LL;
    float blk_min = 1e9f, blk_sum = 0, int_min = 1e9f, int_sum = 0, ps = 0, rs = 0, rx = 0, tx = 0, lat = 0, lat_max = 0, us = 0, us_max = 0;
    unsigned n = 0; const OrbaSample *first = NULL, *last = NULL;
    for (unsigned k = 0; k < orba_count; k++) {
        const OrbaSample *s = &orba_ring[(orba_head + ORBA_N - 1 - k) % ORBA_N];
        if (now - s->t > 10000000LL) break;
        if (!last) last = s;
        first = s; n++;
        blk_min = fminf(blk_min, s->blk); blk_sum += s->blk; int_min = fminf(int_min, s->intk); int_sum += s->intk;
        ps += s->psram; rs += s->rssi; rx += s->rx; tx += s->tx; lat += s->lat; lat_max = fmaxf(lat_max, s->lat);
        us += s->us; us_max = fmaxf(us_max, s->us);
    }
    if (n < 10) return;
    float raw[16] = {blk_min, blk_sum / n, (float)last->blk - first->blk, int_min, int_sum / n, last->mink, ps / n,
                     last->wifi, rs / n, last->mode, rx, tx, lat / n, lat_max, us / n, us_max};
    float x[ORBA_NF];
    for (int i = 0; i < 16; i++) x[i] = raw[i] / ORBA_SCALE[i];
    for (int i = 0; i < 4; i++) x[16 + i] = gov_level == (unsigned)i;
    int a = orba_decide(x);
    orba_decisions++;
    if (a != orba_last) ESP_LOGI("spykorbe", "agent: %s (level %u, block %u KB, lag max %u ms)", ORBA_ACTIONS[a], gov_level, (unsigned)blk_min, (unsigned)lat_max);
    orba_last = a;
    if (a) orb_console(ORBA_ACTIONS[a]);
}
#endif

/* Governor state, shared with the console (orb_budget_ok lives in cortex.h). */
static volatile int gov_force;           /* 0 auto, 1 lean, 2 normal, 3 = 50 cells, 4 = 25 cells */
static volatile unsigned gov_level;      /* 0..3, see orb_govern */
static volatile unsigned orb_gov_cells = 100;   /* ceiling from the governor; scene.h combines with face surprise */
static volatile unsigned gov_blk_kb = 12, gov_ram_kb = 24, gov_lag_ms = 150, gov_temp_c = 75, gov_batt_mv = 3450;
static volatile unsigned gov_switches;
static volatile int sd_saves;   /* Orbe states written to the card */
#include <stdatomic.h>
static atomic_int orb_enabled = 1;
#include <stdatomic.h>
static atomic_int orb_wm_on = 1;   /* bleu.py: >orb.wm=on|off */
bool bleu_save(const char *key, int v);
static volatile int orb_behind = 1;   /* >orb.behind=off: pause under the Muse avatar instead of animating behind it */
int orb_behind_avatar(void);
int orb_behind_avatar(void) { return orb_enabled && orb_behind && gov_level < 2; }   /* tight: the particles leave Muse's avatar alone */   /* >orb.enable=off: no Orbe step, no drawing (kept on the SD) */
#define ORB_SD_OFF "/sdcard/orbe/off"

/* Population of 50..4000 neurons (pop.h), chosen with >orb.n=N or the Display page's Neurones
   slider, kept on the card (orbe/neurons). 100 runs the trained cortex as before (orb_step). */
#define ORB_POP_ALLOC(size) heap_caps_calloc(1, (size), MALLOC_CAP_SPIRAM)
#define ORB_POP_FREE(p) heap_caps_free(p)
#include "pop.h"
#define ORB_SD_NEURONS "/sdcard/orbe/neurons"
static OrbPop orb_pop;
/* Appele par le worker a une frontiere de pas seulement : avec la population (>200),
   la lecture qui apprend est orb_pop.net, pas o->net[o->large] (devenue ancienne). */
static const OrbNet *orb_net_for_save(const Orb *o) {
    return orb_pop.n ? &orb_pop.net : &o->net[o->large];
}
static volatile unsigned orb_n_want = 100, orb_n_now = 100, orb_n_save;
static volatile float orb_grow_req;   /* > 0: the screen plays the growth pulse, log2(after/before) */
static volatile unsigned orb_n_base = 100;   /* 19/12: the user's choice (slider, >orb.n, card); boosts return to it */
static volatile unsigned orb_grow_add;       /* neurons added by the last growth: the cloud's somas */
unsigned orb_neurons(void);
void orb_set_neurons(unsigned n);
unsigned orb_neurons(void) { return orb_n_want; }
void orb_set_neurons(unsigned n) {   /* any task; the worker rebuilds before its next step */
    orb_n_want = orb_n_base = n < ORB_POP_MIN ? ORB_POP_MIN : n > ORB_POP_MAX ? ORB_POP_MAX : n;
    orb_n_save = 1;
}
/* 24/12 : taille du SNN choisie par ce qu'elle rapporte, mesurée sur la carte.
   Paliers de 25 % (50, 62, 78, ... jusqu'au plafond). À chaque palier occupé, la carte mesure, après 20 s
   d'adaptation : le temps d'un pas (us) et la qualité de la prédiction de la lecture (erreur du modèle divisée par
   celle de la meilleure prédiction naïve, < 1 = utile). Pour un palier jamais essayé elle prédit le coût par une
   droite us = a + b·n ajustée sur les paliers mesurés, et la qualité de façon optimiste (on ne sait qu'en essayant).
   Toutes les 10 s, au calme : monter si le coût prédit tient dans le budget et que le palier du dessus est inconnu
   ou meilleur ; descendre si celui du dessous fait aussi bien (moins cher), ou si le pas coûte trop, ou si le
   modèle du monde prévoit un manque (tight). Plafond = ce que le matériel tient : ORB_POP_MAX, et la PSRAM au-dessus
   d'une réserve de 1,2 Mo pour le son de Muse. Le choix de l'utilisateur (orb_n_base) reste le plancher. */
enum { PAL_N = 32, PAL_B = 4, PAL_US_MAX = 8000, PAL_ATTENTE_S = 20 };
/* Précision des poids de la population : 0 = INT16 (à 100 neurones : le cortex et sa précision par neurone),
   1 = INT8, 2 = INT4, 3 = INT2. Départ en INT8 ; INT16 seulement si INT4 s'est montré moins bon qu'INT8. */
static const unsigned PAL_BITS[PAL_B] = {16, 8, 4, 2};
static volatile unsigned orb_b_want = 0, orb_b_now = 0;   /* au démarrage : le cortex de 100 en INT16 ; INT8 est essayé d'abord */
typedef struct { float us, q; uint16_t n; uint8_t vus, b; } palier_t;
static palier_t pal[PAL_N][PAL_B];
static volatile int pal_sale;   /* tableau à garder en NVS (toutes les mesures, de toute la vie) */
#include "nvs.h"
static unsigned orb_plafond_bits(unsigned bits);
static volatile int pal_tache_en_cours;
static void pal_tache(void *a) {   /* pile interne : lit ou écrit la flash, puis s'arrête */
    nvs_handle_t h;
    if (nvs_open("bleu", a ? NVS_READWRITE : NVS_READONLY, &h) == ESP_OK) {
        if (a) {
            uint32_t cfg = orb_n_now | orb_b_now << 16;   /* la taille et la précision choisies, reprises au démarrage */
            nvs_set_blob(h, "paliers2", pal, sizeof pal); nvs_set_u32(h, "orb_cfg", cfg); nvs_commit(h); pal_sale = 0;
        } else {
            static palier_t lu[PAL_N][PAL_B]; size_t n = sizeof lu; uint32_t cfg;
            if (nvs_get_blob(h, "paliers2", lu, &n) == ESP_OK && n == sizeof lu) memcpy(pal, lu, sizeof pal);
            if (nvs_get_u32(h, "orb_cfg", &cfg) == ESP_OK) {
                unsigned cn = cfg & 0xffff, cb = cfg >> 16;
                if (cb < PAL_B && cn >= orb_n_base && cn <= orb_plafond_bits(PAL_BITS[cb]) && orb_n_want == orb_n_now) { orb_n_want = cn; orb_b_want = cb; }
                ESP_LOGI("spykorbe", "paliers : reprise de %u INT%u (memoire persistante)", cn, cb < PAL_B ? PAL_BITS[cb] : 0);
            }
        }
        nvs_close(h);
    }
    pal_tache_en_cours = 0; vTaskDelete(NULL);
}
static void pal_nvs(int ecrire) {
    if (pal_tache_en_cours) return;
    pal_tache_en_cours = 1;
    if (xTaskCreatePinnedToCore(pal_tache, "paliers", 3072, ecrire ? (void *)1 : NULL, 2, NULL, 0) != pdPASS) pal_tache_en_cours = 0;
}
static unsigned pal_k(unsigned n) { unsigned k = 0; float v = ORB_POP_MIN; while (k + 1 < PAL_N && v * 1.25f <= n + .5f) { v *= 1.25f; k++; } return k; }
static unsigned pal_n(unsigned k) { float v = ORB_POP_MIN; while (k--) v *= 1.25f; unsigned n = (unsigned)(v + .5f); return n > ORB_POP_MAX ? ORB_POP_MAX : n; }
static unsigned orb_plafond_bits(unsigned bits) {   /* mémoire : plus grand bloc de PSRAM moins la réserve */
    /* Réserve mesurée le 24/12 : sound.play se taille sur la place libre (place_pcm), 256 Kio de bloc lui laissent
       ~3 s ; on garde aussi 600 Kio de PSRAM libre en tout. Mesuré : le plus grand bloc varie de 392 à 688 Kio. */
    size_t blk = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM), tot = heap_caps_get_free_size(MALLOC_CAP_SPIRAM), res = 256u * 1024;
    size_t u1 = blk > res ? blk - res : 0, u2 = tot > 600u * 1024 ? tot - 600u * 1024 : 0;
    blk = (u1 < u2 ? u1 : u2) + res;   /* pour la ligne suivante : blk - res = ce qu'on peut prendre */
    unsigned par = sizeof(OrbCell) + 4 + 4 + 8 + 3 + 1 + 5 * 2 + (bits == 16 ? 10 : (5 * bits + 7) / 8);   /* ~5 synapses par neurone */
    size_t dispo = blk > res ? blk - res : 0;   /* la nouvelle est construite avant que l'ancienne soit libérée */
    unsigned m = (unsigned)(dispo / par);
    return m < ORB_POP_MAX ? (m < ORB_POP_MIN ? ORB_POP_MIN : m) : ORB_POP_MAX;
}
static unsigned orb_plafond_hw(void) { return orb_plafond_bits(2); }   /* le plus que le matériel tient, en INT2 */
static float pal_cout(unsigned n) {   /* moindres carrés us = a + b n sur les paliers mesurés */
    float sn = 0, su = 0, snn = 0, snu = 0, c = 0;
    for (unsigned k = 0; k < PAL_N; k++) for (unsigned b = 1; b < PAL_B; b++) if (pal[k][b].vus) { float x = pal[k][b].n, y = pal[k][b].us; sn += x; su += y; snn += x * x; snu += x * y; c++; }
    if (c < 1) return 0;
    if (c < 2 || snn * c - sn * sn < 1) return su / c * n / (sn / c);   /* un seul point : proportionnel */
    float b = (c * snu - sn * su) / (c * snn - sn * sn), a = (su - b * sn) / c;
    return a + b * n;
}
static unsigned pal_mont, pal_desc, pal_prix;
static volatile int viv_demande; static volatile uint32_t viv_info[4];   /* vivant.h : sauvegarde demandée ; seq, sauvées, vie, repris */
static int64_t pal_force_us;   /* essai forcé à la console : 60 s sans décision automatique */   /* décisions prises, comptées */
static int orb_boost(void) { return 0; }   /* scene.h : la rafale ne recrute plus, les paliers mesurés décident */
static Orb *gov_brain;   /* le cortex de 100/200 (muse_pixel.c), mesuré quand la population n'est pas construite */
/* Orbe worker. The new population starts from the running one's cells and readout. */
static OrbPop orb_pop_next;   /* built here, then swapped in: nothing large on the worker's 4 KB stack */
static __attribute__((noinline)) void orb_resize(Orb *o) {
    unsigned want = orb_n_want, bw = orb_b_want;
    int64_t t0 = esp_timer_get_time();
    if (want == 100 && bw == 0) {
        if (orb_pop.n) o->net[o->large] = orb_pop.net;
        orb_pop_free(&orb_pop);
        o->phase = 0;   /* 19/12: the brain's challenger cycle starts over (no stale clone or losses) */
    } else {
        const OrbCell *cells = orb_pop.n ? orb_pop.cell : o->cells + 100 * o->large;
        unsigned have = orb_pop.n ? orb_pop.n : 100 + 100 * o->large;
        if (orb_pop_build(&orb_pop_next, want, PAL_BITS[bw], cells, have, orb_pop.n ? &orb_pop.net : &o->net[o->large])) {
            ESP_LOGW("spykorbe", "neurons: %u do not fit in PSRAM, staying at %u", want, orb_n_now);
            orb_n_want = orb_n_now; orb_b_want = orb_b_now; orb_n_save = 0;
            return;
        }
        if (orb_pop.block) ORB_POP_FREE(orb_pop.block);
        memcpy(&orb_pop, &orb_pop_next, sizeof orb_pop);
        memset(&orb_pop_next, 0, sizeof orb_pop_next);
    }
    if (want > orb_n_now) { orb_grow_add = want - orb_n_now; orb_grow_req = fminf(1.f, log2f((float)want / orb_n_now)); }
    orb_n_now = want; orb_b_now = bw;
    ESP_LOGI("spykorbe", "neurons: %u INT%u (%u synapses, %u KB PSRAM) in %u us", want, PAL_BITS[bw], orb_pop.n ? orb_pop.syn : 1000,
             orb_pop.bytes / 1024, (unsigned)(esp_timer_get_time() - t0));
    if (orb_n_save && sd_ok) {
        FILE *f = fopen(ORB_SD_NEURONS, "w");
        if (f) { fprintf(f, "%u\n", want); fclose(f); }
    }
    orb_n_save = 0;
}

static float gov_rates[11], gov_lent[11];
void orb_faces_lentes(float o[11]);
void orb_faces_lentes(float o[11]) { memcpy(o, gov_lent, sizeof gov_lent); }   /* main/bleu.c */
static unsigned gov_n = 100;
/* idle: no Orbe step this second (screen asleep, Muse avatar, >orb.enable=off), called at 1 Hz by the
   worker: the world model and the governor keep running on the hardware alone, the step cost and lag
   channels hold their last value, and each idle tick counts for ten 10 Hz ticks. */
/* 19/12: task stopwatch. Every second, the CPU time of each task over that second (FreeRTOS run time
   stats, esp_timer microseconds, 100% = one core). Logs the top 6 every 10 s, and at once for a second
   in which the governor saw a lag spike, to find what delays the neuron worker. */
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include <string.h>
#define TS_MAX 48
static TaskStatus_t *ts_now;
static struct { TaskHandle_t h; configRUN_TIME_COUNTER_TYPE rt; char name[16]; } *ts_prev;
static int ts_np;
static volatile unsigned gov_idle_pm = 0, gov_grow_n;   /* 23/12 : CPU libre ; croissances faites */
static volatile int gov_load_pm[2] = {-1, -1}, gov_load_orbe_pm[2] = {-1, -1}, gov_awake;   /* charge par coeur ; l'Orbe calcule */
static short gov_hist[BLEU_HIST]; static volatile unsigned gov_hist_n;   /* gain du JEPA, un point / 10 s */
static volatile unsigned tstat_lag;   /* worst lag seen this second, ms (0 = no spike) */
static void tstat_window(int64_t dt_us, unsigned lag) {
    configRUN_TIME_COUNTER_TYPE tot;
    int n = (int)uxTaskGetSystemState(ts_now, TS_MAX, &tot);
    unsigned pct[TS_MAX]; int idx[TS_MAX];
    for (int i = 0; i < n; i++) {
        configRUN_TIME_COUNTER_TYPE before = ts_now[i].ulRunTimeCounter;   /* new task: whole life */
        for (int j = 0; j < ts_np; j++) if (ts_prev[j].h == ts_now[i].xHandle) { before = ts_prev[j].rt; break; }
        if (before > ts_now[i].ulRunTimeCounter) before = 0;   /* a handle reused by a new task (measured 422% for noise_ctrl) */
        pct[i] = dt_us > 0 ? (unsigned)((ts_now[i].ulRunTimeCounter - before) * 1000 / (uint64_t)dt_us) : 0;   /* per mille */
        idx[i] = i;
    }
    {   /* 23/12 : CPU libre moyen des deux coeurs (pour mille), lu par la croissance du SNN */
        unsigned idl = 0, k = 0;
        for (int i = 0; i < n; i++) if (!strncmp(ts_now[i].pcTaskName, "IDLE", 4)) { idl += pct[i]; k++; }
        if (k) gov_idle_pm = idl / k;
        for (int i = 0; i < n; i++) {   /* par coeur, pour la page Mesures */
            const char *nm = ts_now[i].pcTaskName;
            if (strncmp(nm, "IDLE", 4) || (nm[4] != '0' && nm[4] != '1') || dt_us <= 0) continue;
            int c = nm[4] - '0', load = pct[i] >= 1000 ? 0 : 1000 - (int)pct[i];
            gov_load_pm[c] = load;
            if (gov_awake) gov_load_orbe_pm[c] = gov_load_orbe_pm[c] < 0 ? load : gov_load_orbe_pm[c] + (load - gov_load_orbe_pm[c]) / 8;
        }
        static unsigned sec;
        if (++sec % 10 == 0 && bj.hist > 100) {
            float g = bj_gain(NULL, NULL, NULL, NULL, NULL); g = g < -1 ? -1 : g > 1 ? 1 : g;
            gov_hist[gov_hist_n++ % BLEU_HIST] = (short)(g * 1000);
        }
    }
    /* 19/12: fragmentation tracer. Internal heap each second; when its largest free block moves by
       1 KB or more, or tasks come and go, one line names them (a task's stack and TCB are internal). */
    {
        static unsigned last_big, last_free;
        multi_heap_info_t hi;
        heap_caps_get_info(&hi, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        char ev[160]; int e = 0;
        for (int i = 0; i < n && e < (int)sizeof ev - 20; i++) {
            int old = 0;
            for (int j = 0; j < ts_np; j++) if (ts_prev[j].h == ts_now[i].xHandle) { old = 1; break; }
            if (!old && ts_np) e += snprintf(ev + e, sizeof ev - e, " +%.12s", ts_now[i].pcTaskName);
        }
        for (int j = 0; j < ts_np && e < (int)sizeof ev - 20; j++) {
            int alive = 0;
            for (int i = 0; i < n; i++) if (ts_prev[j].h == ts_now[i].xHandle) { alive = 1; break; }
            if (!alive) e += snprintf(ev + e, sizeof ev - e, " -%.12s", ts_prev[j].name);
        }
        unsigned big = (unsigned)hi.largest_free_block, fr = (unsigned)hi.total_free_bytes;
        int moved = last_big && (big + 1024 <= last_big || last_big + 1024 <= big);
        if (moved || e)
            ESP_LOGI("spykorbe", "heap int: free=%u (%+d) largest=%u (%+d) free_blocks=%u used_blocks=%u min=%u;%s",
                     fr, (int)fr - (int)last_free, big, (int)big - (int)last_big, (unsigned)hi.free_blocks,
                     (unsigned)hi.allocated_blocks, (unsigned)hi.minimum_free_bytes, e ? ev : " no task change");
        last_big = big; last_free = fr;
    }
    for (int i = 0; i < n; i++) {
        ts_prev[i].h = ts_now[i].xHandle; ts_prev[i].rt = ts_now[i].ulRunTimeCounter;
        strncpy(ts_prev[i].name, ts_now[i].pcTaskName, sizeof ts_prev[i].name - 1); ts_prev[i].name[sizeof ts_prev[i].name - 1] = 0;
    }
    ts_np = n;
    if (lag == (unsigned)-1) return;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (pct[idx[j]] > pct[idx[i]]) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
    char s[200]; int m = 0;
    for (int k = 0; k < n && k < 7 && m < (int)sizeof s - 40; k++) {
        const TaskStatus_t *t = &ts_now[idx[k]];
        m += snprintf(s + m, sizeof s - m, " %.12s/p%u=%u.%u%%", t->pcTaskName, (unsigned)t->uxCurrentPriority, pct[idx[k]] / 10, pct[idx[k]] % 10);
    }
    if (lag) ESP_LOGI("spykorbe", "tasks 1s SPIKE lag=%ums:%s", lag, s);
    else ESP_LOGI("spykorbe", "tasks 1s:%s", s);
}
static void tstat_task(void *arg) {
    (void)arg;
    int64_t last = esp_timer_get_time();
    tstat_window(0, (unsigned)-1);
    TickType_t start = xTaskGetTickCount();
    for (unsigned k = 1;; k++) {
        vTaskDelayUntil(&start, pdMS_TO_TICKS(1000));
        int64_t now = esp_timer_get_time();
        unsigned lag = tstat_lag; tstat_lag = 0;
        tstat_window(now - last, lag ? lag : k % 10 == 0 ? 0 : (unsigned)-1);
        last = now;
    }
}
static void tstat_start(void) {
    static int tried;
    if (tried) return;
    tried = 1;
    ts_now = heap_caps_malloc(TS_MAX * sizeof *ts_now, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ts_prev = heap_caps_malloc(TS_MAX * sizeof *ts_prev, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ts_now || !ts_prev || xTaskCreatePinnedToCoreWithCaps(tstat_task, "tstat", 3072, NULL, 6, NULL, tskNO_AFFINITY, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
        ESP_LOGW("spykorbe", "task stopwatch not started");
}
#include "liens.h"
/* 24/12 : >poids et l'outil bleu.poids : voir et modifier les poids appris, bloc par bloc. Les blocs : jepa.E (encodeur
 * 8 x 26), jepa.Et (cible EMA), jepa.P (prédicteur latent 8 x 9), jepa.H (têtes 26 x 11), orbe.w (lecture de l'Orbe 4 x D,
 * celle du réseau en service). Écrire un poids change ce que la carte prévoit dès le pas suivant ; l'apprentissage
 * continue ensuite à partir de là, et la sauvegarde normale (JEPA en flash, état vivant) le garde. */
static float *poids_bloc(const char *nom, int *li, int *co) {
    if (!strcmp(nom, "jepa.E")) { *li = BJ_Z; *co = BJ_X; return &bj.a.E[0][0]; }
    if (!strcmp(nom, "jepa.Et")) { *li = BJ_Z; *co = BJ_X; return &bj.a.Et[0][0]; }
    if (!strcmp(nom, "jepa.P")) { *li = BJ_Z; *co = BJ_Z + 1; return &bj.a.P[0][0]; }
    if (!strcmp(nom, "jepa.H")) { *li = BJ_X; *co = BJ_U; return &bj.a.H[0][0]; }
    if (!strcmp(nom, "orbe.w")) {
        OrbNet *n = orb_pop.n ? &orb_pop.net : gov_brain ? &gov_brain->net[gov_brain->large] : NULL;
        if (!n) return NULL;
        *li = 4; *co = ORB_D; return &n->w[0][0];
    }
    return NULL;
}
static const char *const POIDS_NOMS[] = {"jepa.E", "jepa.Et", "jepa.P", "jepa.H", "orbe.w"};
/* cmd : "" = résumé de tous les blocs ; "bloc" = ses valeurs ; "bloc,i,j,v" = écrit ; "bloc,raz" = remet à zéro. */
int orb_poids(const char *cmd, char *o, size_t cap) {
    int k = 0;
    if (!cmd || !*cmd) {
        k = snprintf(o, cap, "neurones=%u precision=INT%d", orb_n_now, orb_b_now ? orb_b_now : 16);
        for (unsigned b = 0; b < sizeof POIDS_NOMS / sizeof *POIDS_NOMS && k < (int)cap - 120; b++) {
            int li, co; float *w = poids_bloc(POIDS_NOMS[b], &li, &co); if (!w) continue;
            float mn = 1e30f, mx = -1e30f, s2 = 0; int nz = 0;
            for (int i = 0; i < li * co; i++) { float v = w[i]; if (v < mn) mn = v; if (v > mx) mx = v; s2 += v * v; nz += v != 0; }
            k += snprintf(o + k, cap - k, " %s=%dx%d norme=%.3f min=%+.3f max=%+.3f non_nuls=%d;", POIDS_NOMS[b], li, co, sqrtf(s2), mn, mx, nz);
        }
        return k;
    }
    char nom[16]; const char *v = strchr(cmd, ','); size_t l = v ? (size_t)(v - cmd) : strlen(cmd);
    if (l >= sizeof nom) return snprintf(o, cap, "bloc inconnu");
    memcpy(nom, cmd, l); nom[l] = 0;
    int li, co; float *w = poids_bloc(nom, &li, &co);
    if (!w) return snprintf(o, cap, "bloc inconnu : jepa.E, jepa.Et, jepa.P, jepa.H ou orbe.w");
    if (!v) {
        k = snprintf(o, cap, "%s %dx%d :", nom, li, co);
        for (int i = 0; i < li && k < (int)cap - 16; i++) { k += snprintf(o + k, cap - k, " [%d]", i); for (int j = 0; j < co && k < (int)cap - 10; j++) k += snprintf(o + k, cap - k, " %+.3f", w[i * co + j]); }
        return k;
    }
    if (!strcmp(v + 1, "raz")) { memset(w, 0, sizeof(float) * li * co); return snprintf(o, cap, "%s remis à zéro (%d poids)", nom, li * co); }
    int i, j; float x;
    if (sscanf(v + 1, "%d,%d,%f", &i, &j, &x) != 3 || i < 0 || i >= li || j < 0 || j >= co || !isfinite(x) || fabsf(x) > 100)
        return snprintf(o, cap, "forme : %s,ligne,colonne,valeur (ligne < %d, colonne < %d, |valeur| <= 100)", nom, li, co);
    float avant = w[i * co + j]; w[i * co + j] = x;
    return snprintf(o, cap, "%s[%d][%d] : %+.4f -> %+.4f", nom, i, j, avant, x);
}
static void orb_govern(const float pose[4], const float rates[11], unsigned n, unsigned us, unsigned lag_ms, uint32_t rx, uint32_t tx, int idle) {
    tstat_start();
    gov_awake = !idle;
    if (!idle && lag_ms > gov_lag_ms && lag_ms > tstat_lag) tstat_lag = lag_ms;   /* 19/12: stopwatch */
    if (!idle) { memcpy(gov_rates, rates, sizeof gov_rates); gov_n = n; }
    /* 24/12 : le mode léger ne ramène plus au plancher d'un coup (mesuré : des pics de retard à 150 ms arrivent même à
       100 neurones, ils annulaient toute croissance) ; la contrainte fait descendre d'un palier (plus bas). */
    /* Validity: a failed read must not feed a stale value into the model or the thermal guard. */
    int64_t gov_now_us = esp_timer_get_time();
    int t_ok = hwj.tsens && hwj.temp_ok && gov_now_us - hwj.temp_us <= 10000000LL;
    int b_ok = hwj.batt_ok && hwj.batt_mv > 0;
    int r_ok = hwj.rssi_ok && hwj.wifi;
    float c[WM_C] = {idle ? NAN : us / 100000.f, hwj.int_kb / 320.f, hwj.blk_kb / 320.f,
                     hwj.psram_kb / 8192.f,   /* 19/12: the probe's sample of this step, not a new heap query */
                     r_ok ? (hwj.rssi + 100) / 70.f : 0, rx / 50.f, tx / 50.f, idle ? NAN : lag_ms / 200.f,
                     t_ok ? hwj.temp_c / 100.f : 0, b_ok ? (hwj.batt_mv - 3000) / 1300.f : 0,
                     hwj.motion_on ? hwj.motion / 2000.f : 0};
    bool predict=atomic_load(&orb_wm_on)!=0;
    if(predict) wm_step(&wm,pose,rates,c);
    else wm.ready=0; /* ne pas apprendre un saut fictif à la reprise */
    bj_step(rates,c);   /* bleu_jepa.h : base commune, mesure seule */
    if (!idle) liens_pas(rates, c, wm.surprise);   /* liens.h : 1 fois par seconde */
    for (int f = 0; f < 11; f++) gov_lent[f] += .003f * ((isfinite(rates[f]) ? rates[f] : 0) - gov_lent[f]);   /* ~1 min, pour l'aiguilleur */
    if (!idle) conscience_step(pose, rates, c);   /* conscience.h : signatures d'émergence, mesure seule */
    float next_ram_kb=predict ? wm.next[1]*320 : hwj.int_kb;
    float next_blk_kb=predict ? wm.next[2]*320 : hwj.blk_kb;
    float next_lag=predict ? wm.next[7]*200 : lag_ms;
    unsigned blk=hwj.blk_kb<next_blk_kb ? hwj.blk_kb : (unsigned)next_blk_kb;
    float next_temp=(predict && t_ok) ? wm.next[8]*100 : hwj.temp_c;
    int hot = t_ok && (hwj.temp_c >= (int)gov_temp_c || (predict && next_temp >= gov_temp_c));
    int low = b_ok && !(hwj.chg & 1) && hwj.batt_mv < (int)gov_batt_mv;   /* on battery, nearly empty */
    int tight = blk < gov_blk_kb || next_ram_kb < gov_ram_kb || (!idle && (lag_ms > gov_lag_ms || next_lag > gov_lag_ms)) || hot || low;
    unsigned step = idle ? 10 : 1;
    /* Levels: 0 normal (100, the 200 challenger may win), 1 lean (100 at 5 Hz), 2 = 50 cells,
       3 = 25 cells. Tight: one level down every 2 s. Margin for 5 s: one level up. */
    static unsigned calm, hold, ticks;
    /* A voice call (listening, thinking, speaking): Muse's tasks preempt the Orbe and the lag crosses
       150 ms every few seconds (measured 19/12: 5 lean/normal switches in a 54 s call). Stay lean
       until the call is over instead of switching back and forth. */
    int mode = (int)(pose[3] * MUSE_MODE_COUNT + .5f) - 1;
    int busy = !idle && (mode == MUSE_MODE_LISTENING || mode == MUSE_MODE_THINKING || mode == MUSE_MODE_SPEAKING);
    /* 24/12 : paliers (voir plus haut), en taille ET en précision. Mesure à chaque pas normal ; décision toutes les 10 s. */
    const OrbNet *NET = orb_pop.n ? &orb_pop.net : gov_brain ? &gov_brain->net[gov_brain->large] : NULL;
    unsigned NCUR = orb_pop.n ? orb_pop.n : orb_n_now, B0 = orb_b_now;
    if (NET && !idle) {
        static unsigned pk = 99, pb = 99, steps; static float sus, em, en, prev_pred[4], prev_u[4]; static int64_t depuis, dec, reexp, garde;
        static int prev_ok;
        int64_t t = esp_timer_get_time();
        static int64_t sauve; static int charge;
        if (!charge) { charge = 1; sauve = t; pal_nvs(0); }   /* les tests d'avant : souvenirs de toute la vie */
        else if (pal_sale && t - sauve > 300000000LL) { sauve = t; pal_nvs(1); }   /* toutes les 5 min s'il y a du neuf */
        { static uint32_t cfg_vu; uint32_t c = orb_n_now | orb_b_now << 16; if (cfg_vu && c != cfg_vu && t - depuis > 120000000LL) { pal_sale = 1; } if (!cfg_vu || t - depuis > 120000000LL) cfg_vu = c; }
        unsigned k = pal_k(NCUR);
        /* Qualité, mesurée ici sur la même fenêtre : erreur de la prédiction de la lecture (faite au pas d'avant)
           divisée par celle de « rien ne change » (l'entrée d'avant). < 1 : le réseau prédit mieux que la persistance. */
        float de_m = 0, de_n = 0;
        for (int j = 0; j < 4; j++) { float a = pose[j] - prev_pred[j], b = pose[j] - prev_u[j]; de_m += a * a; de_n += b * b; }
        int mesurable = prev_ok && isfinite(de_m) && isfinite(de_n);
        for (int j = 0; j < 4; j++) { prev_pred[j] = NET->pred[j]; prev_u[j] = pose[j]; }
        prev_ok = 1;
        if (k != pk || B0 != pb || NCUR != orb_n_now || orb_b_want != B0) { pk = k; pb = B0; depuis = t; steps = 0; sus = 0; em = en = 0; }
        else if (t - depuis > PAL_ATTENTE_S * 1000000LL && mesurable) {
            steps++; sus += us; em += de_m; en += de_n;
            if (steps >= 50) {   /* ~5 s de pas : un point de mesure */
                if (en > 1e-6f) {   /* entrée immobile : rien à juger */
                    float qv = em / en, uv = sus / steps; palier_t *P = &pal[k][B0];
                    P->n = (uint16_t)NCUR; P->b = (uint8_t)B0;
                    P->us = P->vus ? P->us + .3f * (uv - P->us) : uv; P->q = P->vus ? P->q + .3f * (qv - P->q) : qv;
                    if (P->vus < 255) P->vus++;
                    pal_sale = 1;
                }
                steps = 0; sus = 0; em = en = 0;
            }
        }
        int ok = !busy && !tight && gov_level == 0 && !gov_force && orb_n_want == orb_n_now && orb_b_want == B0;
        if (t - dec >= 10000000 && ok && pal[k][B0].vus >= 2) {
            dec = t;
            if (t - reexp > 600000000LL) {   /* le réseau apprend : les voisins jugés moins bons sont réessayés toutes les 10 min */
                reexp = t; if (k + 1 < PAL_N) pal[k + 1][B0].vus = 0; if (B0 + 1 < PAL_B) pal[k][B0 + 1].vus = 0;
            }
            /* Candidats : plus de neurones, moins de bits, moins de neurones, plus de bits. Le meilleur q l'emporte ;
               à 2 % près, le moins cher (mémoire puis temps). Un voisin jamais mesuré est essayé (on ne sait qu'en
               mesurant). INT16 n'est essayé que si INT4 a été moins bon qu'INT8 à cette taille. */
            const palier_t *C = &pal[k][B0];
            unsigned up = pal_n(k + 1), dn = k ? pal_n(k - 1) : NCUR;
            if (k == pal_k(100) && NCUR == 100) dn = NCUR;
            struct { unsigned n, b; } cand[4] = {{up, B0}, {NCUR, B0 + 1}, {dn, B0}, {NCUR, B0 ? B0 - 1 : B0}};
            int choix = -1; float best = C->q;
            if (C->us > PAL_US_MAX && dn >= orb_n_base && dn < NCUR) { choix = 2; pal_prix++; }
            else for (int c = 0; c < 4; c++) {
                unsigned n = cand[c].n, b = cand[c].b;
                if (b >= PAL_B || (n == NCUR && b == B0) || n < orb_n_base || n > orb_plafond_bits(PAL_BITS[b])) continue;
                if (b == 0 && B0 == 1 && !(pal[k][2].vus >= 2 && pal[k][2].q > pal[k][1].q * 1.02f)) continue;   /* INT16 si indispensable */
                const palier_t *P = &pal[pal_k(n)][b];
                if (!P->vus) { if (pal_cout(n) <= PAL_US_MAX && (c == 0 || c == 1)) { choix = c; break; } continue; }   /* explorer vers le moins cher ou le plus grand */
                if (P->us > PAL_US_MAX) continue;
                int moins_cher = n < NCUR || b > B0;
                if (P->q < best * .98f || (moins_cher && P->q <= C->q * 1.02f && choix < 0)) { choix = c; best = P->q; }
            }
            if (choix >= 0 && t - garde > 30000000 && t - pal_force_us > 60000000) {
                garde = t;
                orb_n_want = cand[choix].n; orb_b_want = cand[choix].b;
                if (cand[choix].n > NCUR) { pal_mont++; gov_grow_n++; } else if (cand[choix].n < NCUR) pal_desc++;
                ESP_LOGI("spykorbe", "paliers : %u INT%u -> %u INT%u (ici %.0f us q=%.3f ; plafond materiel %u)",
                         NCUR, PAL_BITS[B0], orb_n_want, PAL_BITS[orb_b_want], C->us, C->q, orb_plafond_hw());
            }
        }
        if (tight && NCUR > orb_n_base && orb_n_want == orb_n_now && t - dec >= 2000000) { dec = t; unsigned d = k ? pal_n(k - 1) : NCUR; orb_n_want = d < orb_n_base ? orb_n_base : d; }
    }
    unsigned want = gov_level;
    if (gov_force) want = gov_force == 2 ? 0 : gov_force == 1 ? 1 : gov_force;   /* 1 lean, 2 normal, 3/4 = 50/25 cells */
    else if (tight) { calm = 0; if (gov_level < 3 && (gov_level == 0 || (hold += step) >= 20)) { want = gov_level + 1; hold = 0; } }
    else { hold = 0; if (gov_level && !(busy && gov_level == 1) && (calm += step) >= 50) { want = gov_level - 1; calm = 0; } }
    /* 19/12 k: a voice call takes ~80% of a core (muse_chat, measured cap-dtap): the smooth Orbe then fell to
       0.7 fps (render 1.2 s a frame). In a call go lean at once (10 fps, plain zoom), as before the prio5 fix. */
    if (!gov_force && busy && want == 0) want = 1;
    if (gov_force == 3) want = 2;
    if (gov_force == 4) want = 3;
    /* Safety floor: user force normal/cells cannot bypass a measured thermal or battery protection. */
    if ((hot || low) && want < 1) want = 1;
    if (want != gov_level) {
        gov_level = want; gov_switches++;
        orb_budget_ok = want == 0;
        orb_gov_cells = want >= 3 ? 25 : want == 2 ? 50 : 100;
        if(orb_active > orb_gov_cells) orb_active = orb_gov_cells;   /* raised back by sf_update on the next frame */
        ESP_LOGI("spykorbe", "governor level %u (%s, %u cells): block=%uK next_block=%uK next_ram=%uK lag=%ums temp=%dC%s%s%s surprise=%.2f",
                 want, want ? "lean" : "normal", want ? orb_active : gov_n, hwj.blk_kb, (unsigned)next_blk_kb,
                 (unsigned)next_ram_kb, lag_ms, hwj.temp_c, hot ? " hot" : "", low ? " battery-low" : "", idle ? " idle" : "", wm.surprise);
    }
#if __has_include("agent_weights.h")
    {   /* on-board agent: same sample as the hwj line, decision every 10 s */
        int64_t now = esp_timer_get_time();
        OrbaSample s = {(uint16_t)hwj.int_kb, (uint16_t)hwj.blk_kb, (uint16_t)hwj.min_kb, (uint16_t)hwj.psram_kb,
                        (int16_t)hwj.rssi, (uint8_t)hwj.wifi, (uint8_t)hwj.mode, (uint16_t)rx, (uint16_t)tx,
                        (uint16_t)lag_ms, us, now};
        orba_push(&s); orba_step(now);
    }
#endif
    if (++ticks % 128 == 0) {
        /* 23/12 nuit : un canal qui ne bouge pas s'affiche « . » (il n'y a rien à prévoir : Wi-Fi coupé, mémoire fixe) ;
           le score est pris contre la meilleure des deux références, persistance et moyenne. */
        char s[128]; int n = 0, mv = 0, won = 0; float E = 0, B = 0;
        for (int j = 0; j < WM_C && n < (int)sizeof(s) - 8; j++) {
            float b = wm.err[j][0] < wm_merr[j] ? wm.err[j][0] : wm_merr[j];
            if (wm.err[j][0] < 1e-9f) { n += snprintf(s + n, sizeof(s) - n, "    . "); continue; }
            mv++; E += wm.err_mix[j]; B += b; won += wm.err_mix[j] < b;
            n += snprintf(s + n, sizeof(s) - n, " %+.2f", b > 1e-9f ? 1 - wm.err_mix[j] / b : 0);
        }
        ESP_LOGI("spykorbe", "world skill vs best(persistence, mean)%s | %d moving, won %d, pooled %+.3f surprise=%.2f", s, mv, won, B > 0 ? 1 - E / B : 0, wm.surprise);
    }
}

/* Page Mesures (muse_stats_tile.c) : lu une fois par seconde par la tâche LVGL. */
void bleu_stats_get(bleu_stats_t *s) {
    memset(s, 0, sizeof *s);
    for (int c = 0; c < 2; c++) {
        s->cpu[c] = gov_load_pm[c] < 0 ? -1 : (gov_load_pm[c] + 5) / 10;
        s->cpu_orbe[c] = gov_load_orbe_pm[c] < 0 ? -1 : (gov_load_orbe_pm[c] + 5) / 10;
    }
    s->int_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024;
    s->int_total_kb = heap_caps_get_total_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024;
    s->psram_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
    s->psram_total_kb = 8192;   /* la puce : le code et les tampons statiques y sont aussi */
    s->temp_c = hwj.tsens && hwj.temp_ok ? hwj.temp_c : -1;
    s->batt_mv = hwj.batt_ok ? hwj.batt_mv : 0;
    s->rssi = hwj.wifi && hwj.rssi_ok ? hwj.rssi : 0;
    s->neurones = orb_n_now; s->base = orb_n_base; s->croissances = gov_grow_n;
    s->plafond = orb_plafond_hw();
    s->gain_pm = (int)(bj_gain(NULL, NULL, NULL, NULL, NULL) * 1000);
    s->surprise = bj.surprise; s->pas = bj.a.n; s->jepa = atomic_load(&bj_on);
    unsigned n = gov_hist_n, k = n < BLEU_HIST ? n : BLEU_HIST;
    for (unsigned i = 0; i < k; i++) s->hist[i] = gov_hist[(n - k + i) % BLEU_HIST];
    s->n_hist = (int)k;
}

/* '>orb...' lines from Muse's USB console. Returns true when the line was ours. */
bool orb_console(const char *line);
bool orb_console(const char *line) {
    if (strncmp(line, "orb.", 4)) return false;
    conscience_external();   /* une commande de console n'est pas une initiative */
    if (bj_console(line)) return true;   /* bleu_jepa.h */
    if (conscience_console(line)) return true;   /* conscience.h */
    if (!strcmp(line, "orb.paliers")) {
        printf("@paliers psram_libre=%uK plus_grand_bloc=%uK ", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024));
        printf("n=%u INT%u base=%u plafond_hw=%u (INT8 %u, INT16 %u) montees=%u descentes=%u trop_cher=%u :", orb_n_now, PAL_BITS[orb_b_now], orb_n_base,
               orb_plafond_hw(), orb_plafond_bits(8), orb_plafond_bits(16), pal_mont, pal_desc, pal_prix);
        for (unsigned k = 0; k < PAL_N; k++) for (unsigned b = 0; b < PAL_B; b++) if (pal[k][b].vus)
            printf(" %u/INT%u:%.0fus,q=%.3f,x%u", pal[k][b].n, PAL_BITS[b], pal[k][b].us, pal[k][b].q, pal[k][b].vus);
        printf("\n"); return true;
    }
    if (!strncmp(line, "orb.", 4) && (!strcmp(line + 4, "poids") || !strncmp(line + 4, "poids=", 6) || !strcmp(line + 4, "liens"))) line += 4;   /* >orb.poids, >orb.liens aussi */
    if (!strcmp(line, "poids") || !strncmp(line, "poids=", 6)) { static char t[3000]; orb_poids(line[5] ? line + 6 : "", t, sizeof t); printf("@poids %s\n", t); return true; }
    if (!strcmp(line, "liens")) { static char t[1400]; orb_liens(t, sizeof t, 8); printf("@liens %s\n", t); return true; }
    if (!strcmp(line, "orb.vivant")) { viv_demande = 1; printf("@vivant seq=%u sauvees=%u vie_s=%u repris=%u (sauvegarde demandee)\n", (unsigned)viv_info[0], (unsigned)viv_info[1], (unsigned)viv_info[2], (unsigned)viv_info[3]); return true; }
    if (!strncmp(line, "orb.paliers=", 12)) {   /* essai forcé : >orb.paliers=N,BITS */
        unsigned n = 0, b = 8; sscanf(line + 12, "%u,%u", &n, &b);
        unsigned bi = b == 16 ? 0 : b == 4 ? 2 : b == 2 ? 3 : 1;
        if (n >= ORB_POP_MIN && n <= orb_plafond_bits(b)) { orb_n_want = n; orb_b_want = bi; pal_force_us = esp_timer_get_time(); printf("@paliers essai %u INT%u\n", n, PAL_BITS[bi]); }
        else printf("@paliers refuse %u (plafond INT%u %u)\n", n, b, orb_plafond_bits(b));
        return true;
    }
    if (!strcmp(line, "orb.grow")) { printf("@grow idle_pm=%u n=%u base=%u want=%u croissances=%u level=%u\n", gov_idle_pm, orb_n_now, orb_n_base, orb_n_want, gov_grow_n, gov_level); return true; }
    const char *v = strchr(line, '=');
    if (!strcmp(line, "orb.status")) {
        printf("@orb {\"enabled\":%d,\"governor\":\"%s\",\"level\":%u,\"cells\":%u,\"force\":%d,\"neurons\":%u,\"switches\":%u,"
               "\"sd\":%d,\"sd_saves\":%d,\"thresh\":[%u,%u,%u],\"surprise\":%.3f,\"block_kb\":%u,\"int_kb\":%u,"
               "\"temp_c\":%d,\"temp_ok\":%d,\"temp_age_ms\":%d,\"batt_mv\":%d,\"batt_ok\":%d,\"chg\":%d,\"rssi_ok\":%d,\"motion\":%d,"
               "\"sd_drops\":%u,\"sd_busy\":%u,"
               "\"next\":{\"us\":%u,\"int_kb\":%u,\"block_kb\":%u,\"psram_kb\":%u,\"rssi\":%d,\"rx\":%.1f,\"tx\":%.1f,\"lag_ms\":%u,"
               "\"temp_c\":%.1f,\"batt_mv\":%u,\"motion\":%u},\"skill\":[",
               orb_enabled, orb_budget_ok ? "normal" : "lean", gov_level, gov_level ? orb_active : gov_n, gov_force, gov_n, gov_switches, sd_ok, sd_saves,
               gov_blk_kb, gov_ram_kb, gov_lag_ms, wm.surprise, hwj.blk_kb, hwj.int_kb,
               hwj.temp_c, hwj.temp_ok, hwj.temp_ok ? (int)((esp_timer_get_time() - hwj.temp_us) / 1000) : -1,
               hwj.batt_mv, hwj.batt_ok, hwj.chg, hwj.rssi_ok, hwj.motion_on ? hwj.motion : -1,
               (unsigned)sd_drops, (unsigned)sd_busy,
               (unsigned)(wm.next[0] * 100000), (unsigned)(wm.next[1] * 320), (unsigned)(wm.next[2] * 320),
               (unsigned)(wm.next[3] * 8192), (int)(wm.next[4] * 70 - 100), wm.next[5] * 50, wm.next[6] * 50,
               (unsigned)(wm.next[7] * 200),
               wm.next[8] * 100, hwj.batt_mv ? (unsigned)(wm.next[9] * 1300 + 3000) : 0, (unsigned)(wm.next[10] * 2000));
        for (int j = 0; j < WM_C; j++) printf("%s%.2f", j ? "," : "", wm.skill[j]);
        printf("],\"rates\":[");
        for (int f = 0; f < 11; f++) printf("%s%.3f", f ? "," : "", gov_rates[f]);
        printf("]}\n");
    } else if (!strncmp(line, "orb.gov=", 8)) {
        gov_force = !strcmp(v + 1, "lean") ? 1 : !strcmp(v + 1, "normal") ? 2 : 0;
        printf("@orb gov %s\n", gov_force == 1 ? "lean" : gov_force == 2 ? "normal" : "auto");
    } else if (!strncmp(line, "orb.enable=", 11)) {
        if(strcmp(v+1,"off") && strcmp(v+1,"on")) {printf("@orb error on/off\n"); return true;}
        orb_enabled = strcmp(v + 1, "off") != 0;
        if (sd_ok) {   /* remembered across reboots without touching NVS */
            if (orb_enabled) unlink(ORB_SD_OFF);
            else { FILE *f = fopen(ORB_SD_OFF, "w"); if (f) fclose(f); }
        }
        bool saved=sd_ok || bleu_save("orb",orb_enabled);
        printf("@orb enable %s%s\n",orb_enabled?"on":"off",sd_ok?"":saved?" (kept in NVS)":" (RAM only)");
    } else if (!strncmp(line, "orb.wm=", 7)) {
        if(strcmp(v+1,"off") && strcmp(v+1,"on")) {printf("@orb error on/off\n"); return true;}
        orb_wm_on = strcmp(v + 1,"off") != 0;
        bool saved=bleu_save("wm",orb_wm_on);
        printf("@orb wm %s%s\n",orb_wm_on?"on":"off",saved?"":" (RAM only)");
    } else if (!strncmp(line, "orb.n=", 6)) {
        int n = atoi(v + 1);
        if (n < ORB_POP_MIN || n > ORB_POP_MAX) printf("@orb error n %d..%d\n", ORB_POP_MIN, ORB_POP_MAX);
        else { orb_set_neurons((unsigned)n); printf("@orb n %d (built at the next step)\n", n); }
    } else if (!strcmp(line, "orb.n")) {
        printf("@orb n %u synapses %u psram_kb %u\n", orb_n_now, orb_pop.n ? orb_pop.syn : 1000, orb_pop.bytes / 1024);
    } else if (!strncmp(line, "orb.behind=", 11)) {
        orb_behind = strcmp(v + 1, "off") != 0;
        printf("@orb behind %s\n", orb_behind ? "on" : "off");
    } else if (!strncmp(line, "orb.temp=", 9) || !strncmp(line, "orb.batt=", 9)) {
        int x = atoi(v + 1), t = line[4] == 't';
        if (t ? x < 40 || x > 85 : x < 3000 || x > 4200) printf("@orb error %s out of range\n", t ? "temp 40..85" : "batt 3000..4200");
        else { if (t) gov_temp_c = x; else gov_batt_mv = x; printf("@orb %s %d\n", t ? "temp" : "batt", x); }
    } else if (!strncmp(line, "orb.cells=", 10)) {
        int c = atoi(v + 1);
        gov_force = c == 25 ? 4 : c == 50 ? 3 : c == 100 ? 1 : 0;
        printf("@orb cells %s\n", gov_force ? v + 1 : "auto");
    } else if (!strncmp(line, "orb.thresh=", 11)) {
        unsigned b, r, l;
        if (sscanf(v + 1, "%u,%u,%u", &b, &r, &l) == 3 && b <= 200 && r <= 300 && l >= 20 && l <= 2000) {
            gov_blk_kb = b; gov_ram_kb = r; gov_lag_ms = l;
            printf("@orb thresh %u,%u,%u\n", b, r, l);
        } else printf("@orb error thresh wants <block KB 0-200>,<RAM KB 0-300>,<lag ms 20-2000>\n");
#if __has_include("agent_weights.h")
    } else if (!strncmp(line, "orb.agent=", 10)) {
        orba_on = !strcmp(v + 1, "on");
        printf("@orb agent %s (%u decisions)\n", orba_on ? "on" : "off", orba_decisions);
#endif
    } else printf("@orb error unknown (orb.status, orb.enable=on|off, orb.n=50..4000, orb.behind=on|off, orb.gov=auto|lean|normal, orb.cells=25|50|100|auto, orb.thresh=b,r,l, orb.temp=C, orb.batt=mV)\n");
    fflush(stdout);
    return true;
}

/* ---- Learned state on the SD card (written by the SD task, applied by the Orbe worker) ---- */
#define ORB_SD_STATE BSP_SD_MOUNT_POINT "/orbe/state.bin"
#define ORB_SD_PREV  BSP_SD_MOUNT_POINT "/orbe/state.bak"
#define ORB_SD_TMP   BSP_SD_MOUNT_POINT "/orbe/state.tmp"
typedef struct { uint32_t magic, size; OrbMemory brain; OrbWorld world; uint32_t sum; } OrbSdState;
static EXT_RAM_BSS_ATTR OrbSdState sd_out, sd_in;
#if CONFIG_MUSE_PASSKEY
static atomic_int sd_out_ready, sd_in_ready;
static atomic_bool pk_sd_ready;
#else
static volatile int sd_out_ready, sd_in_ready;
#endif
static int64_t sd_next_us;
static uint32_t sd_sum(const OrbSdState *s) {
    const uint8_t *p = (const uint8_t *)s; uint32_t h = 2166136261u;
    for (size_t i = 0; i < offsetof(OrbSdState, sum); i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static int sd_brain_only;   /* the card's world model had another layout: keep the brain, restart the world */
static int sd_read_state(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(&sd_in, 1, sizeof sd_in, f); fclose(f);
    if (n == sizeof sd_in && sd_in.magic == 0x4f524253u && sd_in.size == sizeof sd_in && sd_in.sum == sd_sum(&sd_in)) return 1;
    /* older, smaller layout: same header and brain, checksum over its own length, stored at its end */
    size_t old = sd_in.size;
    if (n != old || sd_in.magic != 0x4f524253u || old >= sizeof sd_in || old < offsetof(OrbSdState, world) + 4) return 0;
    const uint8_t *q = (const uint8_t *)&sd_in; uint32_t h = 2166136261u, sum;
    for (size_t i = 0; i < old - 4; i++) h = (h ^ q[i]) * 16777619u;
    memcpy(&sum, q + old - 4, 4);
    if (sum != h) return 0;
    sd_brain_only = 1;
    return 1;
}
static void sd_state_restore(void) {   /* SD task, once after the mount */
    struct stat st;
    if (stat(ORB_SD_OFF, &st) == 0) { orb_enabled = 0; ESP_LOGI(SD_TAG, "Orbe off (orbe/off on the card)"); }
    FILE *nf = fopen(ORB_SD_NEURONS, "r");
    if (nf) {
        unsigned n;
        if (fscanf(nf, "%u", &n) == 1 && n >= ORB_POP_MIN && n <= ORB_POP_MAX) {
            orb_n_want = orb_n_base = n; ESP_LOGI(SD_TAG, "neurons: %u (orbe/neurons on the card)", n);
        }
        fclose(nf);
    }
    if (sd_read_state(ORB_SD_STATE) || sd_read_state(ORB_SD_PREV)) { sd_in_ready = 1; ESP_LOGI(SD_TAG, "Orbe state found on the card"); }
    else ESP_LOGI(SD_TAG, "no Orbe state on the card yet (NVS copy kept)");
#if CONFIG_MUSE_PASSKEY
    atomic_store(&pk_sd_ready,true);
#endif
}
static void sd_state_save(void) {      /* SD task, after each log flush */
    if (!sd_out_ready) return;
    FILE *f = fopen(ORB_SD_TMP, "wb");
    int ok = f && fwrite(&sd_out, 1, sizeof sd_out, f) == sizeof sd_out;
    if (f) { fflush(f); fsync(fileno(f)); fclose(f); }
    if (ok) { unlink(ORB_SD_PREV); rename(ORB_SD_STATE, ORB_SD_PREV); ok = rename(ORB_SD_TMP, ORB_SD_STATE) == 0; }
    if (ok) sd_saves++; else ESP_LOGW(SD_TAG, "Orbe state not saved");
    sd_out_ready = 0;
}
/* Orbe worker, every step: apply a restored state once, hand a snapshot to the SD task every 2 min. */
static void orb_sd_sync(Orb *o) {
    if (sd_in_ready == 1) {
        int good = orb_restore(o, &sd_in.brain);
        for (int j = 0; good && !sd_brain_only && j < WM_C; j++) good = isfinite(sd_in.world.next[j]);
        if (good && !sd_brain_only) memcpy(&wm, &sd_in.world, sizeof wm);
        ESP_LOGI("spykorbe", "state from the card %s (n=%u)%s", good ? "restored" : "rejected", 100 + 100 * o->large,
                 sd_brain_only ? ": brain only, older world model layout" : "");
        if (good && orb_pop.n) orb_pop.net = o->net[o->large];   /* the learned readout goes to the population */
        sd_in_ready = 2;
    }
    int64_t now = esp_timer_get_time();
    if (!sd_ok || sd_out_ready || now < sd_next_us) return;
    sd_next_us = now + 120000000LL;
    if (!orb_pack(&sd_out.brain, o)) return;
    memcpy(&sd_out.world, &wm, sizeof wm);
    sd_out.magic = 0x4f524253u; sd_out.size = sizeof sd_out; sd_out.sum = sd_sum(&sd_out);
    sd_out_ready = 1;
}

