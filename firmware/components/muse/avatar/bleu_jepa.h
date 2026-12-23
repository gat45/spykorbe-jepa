/* bleu_jepa.h 23/12 — étape 1 du plan : base commune SNN / modèle du monde (« JEPA du Bleu »).
 * x = 11 taux des faces du SNN + 11 canaux matériels (normalisés en ligne).
 * Encodeur partagé E (8 x 22, GHA de Sanger), cible E_ema (tau 0,99, sans gradient),
 * prédicteur latent P : z(t) -> z_cible(t+1) (NLMS), têtes H : z(t) -> x(t+1) (NLMS).
 * Mesure seulement (ne pilote rien) : skill des têtes contre la persistance, surprise latente,
 * variance par dimension (effondrement). ~2,6 Kio PSRAM, ~1 500 MAC par pas. >orb.jepa, >orb.jepa=on|off */
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdbool.h>
#include "esp_attr.h"
#include <string.h>
#include <stdatomic.h>
#define BJ_X 22
#define BJ_Z 8
typedef struct {
    float mu[BJ_X], var[BJ_X], xp[BJ_X], zp[BJ_Z];
    float E[BJ_Z][BJ_X], Et[BJ_Z][BJ_X], P[BJ_Z][BJ_Z+1], H[BJ_X][BJ_Z+1];
    float zvar[BJ_Z], e_head, e_hold, e_lat, surprise;
    unsigned n;
} BleuJepa;
static EXT_RAM_BSS_ATTR BleuJepa bj;
static atomic_int bj_on = 1;
static inline void bj_enc(float W[BJ_Z][BJ_X], const float *x, float *z) {
    for (int i = 0; i < BJ_Z; i++) { float s = 0; for (int j = 0; j < BJ_X; j++) s += W[i][j] * x[j]; z[i] = s; }
}
static void bj_reset(void) { memset(&bj, 0, sizeof bj); }
static inline float bj_w0(int i, int j) { return ((i * 7 + j * 3) % 5 - 2) * .1f; }
static inline float bj_clipw(float v) { return !isfinite(v) ? 0 : v > 16 ? 16 : v < -16 ? -16 : v; }
static int bj_finite(void) {
    if (!isfinite(bj.e_head) || !isfinite(bj.e_hold) || !isfinite(bj.e_lat) || !isfinite(bj.surprise)) return 0;
    for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++)
        if (!isfinite(bj.E[i][j]) || !isfinite(bj.Et[i][j])) return 0;
    for (int i = 0; i < BJ_Z; i++) for (int k = 0; k <= BJ_Z; k++) if (!isfinite(bj.P[i][k])) return 0;
    for (int j = 0; j < BJ_X; j++) for (int k = 0; k <= BJ_Z; k++) if (!isfinite(bj.H[j][k])) return 0;
    return 1;
}
static void bj_step(const float rates[11], const float hw[11]) {
    if (!atomic_load(&bj_on)) return;   /* pause : etat gele (pas de reinit de E a la reprise) */
    float x[BJ_X];
    for (int j = 0; j < BJ_X; j++) {
        float v = j < 11 ? rates[j] : hw[j - 11];
        if (!isfinite(v)) v = bj.n ? bj.mu[j] : 0;
        if (!bj.n) { bj.mu[j] = v; bj.var[j] = 1e-2f; }
        bj.mu[j] += .01f * (v - bj.mu[j]);
        float d = v - bj.mu[j]; bj.var[j] += .01f * (d * d - bj.var[j]);
        x[j] = d / sqrtf(bj.var[j] + 1e-4f);
        x[j] = x[j] > 4 ? 4 : x[j] < -4 ? -4 : x[j];
    }
    if (!bj.n) {   /* départ : E = projection fixe déterministe, cible = copie */
        for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++) bj.E[i][j] = bj_w0(i, j);
        memcpy(bj.Et, bj.E, sizeof bj.E);
    }
    float z[BJ_Z], zt[BJ_Z];
    bj_enc(bj.E, x, z); bj_enc(bj.Et, x, zt);
    if (bj.n) {
        /* 1) prédicteur latent : zp -> zt(t) ; 2) têtes : zp -> x(t) ; erreurs comparées à la persistance */
        float u[BJ_Z + 1], nu = 1; memcpy(u, bj.zp, sizeof bj.zp); u[BJ_Z] = 1;
        for (int k = 0; k < BJ_Z; k++) nu += u[k] * u[k];
        float el = 0;
        for (int i = 0; i < BJ_Z; i++) { float p = 0; for (int k = 0; k <= BJ_Z; k++) p += bj.P[i][k] * u[k];
            float e = zt[i] - p; el += e * e; for (int k = 0; k <= BJ_Z; k++) bj.P[i][k] = bj_clipw(bj.P[i][k] + .05f * e * u[k] / nu); }
        float eh = 0, ep = 0;
        for (int j = 0; j < BJ_X; j++) { float p = 0; for (int k = 0; k <= BJ_Z; k++) p += bj.H[j][k] * u[k];
            float e = x[j] - p, eo = x[j] - bj.xp[j]; eh += e * e; ep += eo * eo;
            for (int k = 0; k <= BJ_Z; k++) bj.H[j][k] = bj_clipw(bj.H[j][k] + .05f * e * u[k] / nu); }
        bj.e_lat += .02f * (el / BJ_Z - bj.e_lat);
        bj.e_head += .02f * (eh / BJ_X - bj.e_head); bj.e_hold += .02f * (ep / BJ_X - bj.e_hold);
        bj.surprise = sqrtf(el / BJ_Z);
    }
    /* encodeur : GHA de Sanger (composantes principales en ligne, normes bornées) puis cible EMA */
    for (int i = 0; i < BJ_Z; i++) {
        for (int j = 0; j < BJ_X; j++) { float r = x[j]; for (int k = 0; k <= i; k++) r -= z[k] * bj.E[k][j];
            bj.E[i][j] += 1e-3f * z[i] * r; }
        /* anti-divergence : norme de chaque axe bornee (GHA), axe reinitialise sinon */
        float n2 = 0; for (int j = 0; j < BJ_X; j++) n2 += bj.E[i][j] * bj.E[i][j];
        if (!isfinite(n2) || n2 > 64.f) { for (int j = 0; j < BJ_X; j++) bj.E[i][j] = bj_w0(i, j); }
        bj.zvar[i] += .01f * (z[i] * z[i] - bj.zvar[i]);
    }
    for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++) bj.Et[i][j] += .01f * (bj.E[i][j] - bj.Et[i][j]);
    if (!bj_finite() || !isfinite(bj.zvar[0])) { bj_reset(); return; }
    memcpy(bj.zp, z, sizeof z); memcpy(bj.xp, x, sizeof x); bj.n++;
}
static bool bj_console(const char *line) {
    if (!strcmp(line, "orb.jepa=on")) { atomic_store(&bj_on, 1); printf("@jepa on\n"); return true; }
    if (!strcmp(line, "orb.jepa=off")) { atomic_store(&bj_on, 0); printf("@jepa off\n"); return true; }
    if (!strcmp(line, "orb.jepa.reset")) { bj_reset(); printf("@jepa reset\n"); return true; }
    if (strcmp(line, "orb.jepa")) return false;
    float skill = (bj.e_hold > 1e-9f && isfinite(bj.e_head) && isfinite(bj.e_hold)) ? 1 - bj.e_head / bj.e_hold : 0;
    printf("@jepa on=%d n=%u skill_vs_persistance=%+.3f err_tetes=%.4f err_persist=%.4f err_latente=%.4f surprise=%.3f zvar=",
           atomic_load(&bj_on), bj.n, skill, bj.e_head, bj.e_hold, bj.e_lat, bj.surprise);
    for (int i = 0; i < BJ_Z; i++) printf("%s%.3f", i ? "," : "", bj.zvar[i]);
    printf("\n");
    return true;
}
