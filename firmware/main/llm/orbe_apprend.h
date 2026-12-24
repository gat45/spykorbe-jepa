/* orbe_apprend.h 24/12 — le petit modèle apprend sur la carte, une phrase à la fois (C pur, essayé sur PC avec le même code).
 * Le Transformer reste figé (Q8). Ce qui change est placé APRÈS lui, donc sans rétropropagation dans ses couches :
 *   b [1024]            : quels jetons sont fréquents ;
 *   U [96 x R], W [R x 1024] : correction de sortie de rang R, qui généralise d'un contexte à l'autre ;
 *   E (lignes de la table Engram) : ce qui suit trois jetons précis, qui retient les tournures.
 * Descente de gradient exacte (vérifiée par différences finies), pas Adagrad. */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "llm_poids.h"
#include "orbe_engram.h"
#ifndef AP_R
#define AP_R 8
#endif
#define AP_LIGNES 512   /* lignes Engram apprises : table creuse, 2 x 192 Kio en flottants */
typedef struct {
    uint32_t magie, lecons, jetons, lignes;
    float b[TR_VOCAB], U[TR_D * AP_R], W[AP_R * TR_VOCAB];
    int16_t ou[ORBE_ENGRAM_TABLE_SIZE];   /* ligne Engram -> place dans E, -1 : pas apprise */
    float E[AP_LIGNES][ORBE_ENGRAM_D];
} ap_poids_t;
typedef struct { float b[TR_VOCAB], U[TR_D * AP_R], W[AP_R * TR_VOCAB], E[AP_LIGNES][ORBE_ENGRAM_D]; } ap_pas_t;   /* cumuls Adagrad */
static void ap_neuf(ap_poids_t *a)
{
    memset(a, 0, sizeof *a); a->magie = 0x41504231;
    uint32_t x = 2463534242u;
    for (int i = 0; i < TR_D * AP_R; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; a->U[i] = ((x >> 8) / 16777216.f - .5f) * .17f; }
    for (int i = 0; i < ORBE_ENGRAM_TABLE_SIZE; i++) a->ou[i] = -1;
}
/* Sortie corrigée, à la génération : f (après la dernière normalisation) -> logits. */
static void ap_sortie(const ap_poids_t *a, const float *f, float *logits)
{
    float z[AP_R] = {0};
    for (int i = 0; i < TR_D; i++) for (int k = 0; k < AP_R; k++) z[k] += f[i] * a->U[i * AP_R + k];
    for (int v = 0; v < TR_VOCAB; v++) logits[v] += a->b[v];
    for (int k = 0; k < AP_R; k++) { const float *w = &a->W[k * TR_VOCAB], q = z[k]; for (int v = 0; v < TR_VOCAB; v++) logits[v] += q * w[v]; }
}
typedef struct { float lb, lr, le; } ap_reglage_t;   /* pas d'apprentissage de b, de U et W, de E ; 0 = figé */
static float ap_ada(float *p, float *s, float g, float lr) { if (g > 1) g = 1; else if (g < -1) g = -1; *s += g * g; return *p -= lr * g / (sqrtf(*s) + 1e-6f); }
/* Une position : h = état caché avant l'Engram, tri = ligne Engram ou -1, y = jeton à prévoir. Rend -log p(y) ; apprend si s != NULL.
 * d : tampon de TR_VOCAB flottants. */
static float ap_position(ap_poids_t *a, ap_pas_t *s, const ap_reglage_t *r, const float *h, int tri, int y, float *d)
{
    enum { D = TR_D, V = TR_VOCAB };
    float g[D], x[D], f[D], n[D], z[AP_R] = {0}, m = 0, var = 0;
    int o = -1;
    memcpy(x, h, sizeof x);
    if (tri >= 0) {
        int8_t ligne[D];
        if (!eng_ligne((unsigned)tri, ligne)) return -1;
        o = a->ou[tri];
        if (o < 0 && s && r->le > 0 && a->lignes < AP_LIGNES) { o = a->ou[tri] = (int16_t)a->lignes++; memset(a->E[o], 0, sizeof a->E[o]); memset(s->E[o], 0, sizeof s->E[o]); }
        for (int j = 0; j < D; j++) g[j] = (float)eng_r->gb[j] * eng_r->s_gb;
        for (int i = 0; i < D; i++) for (int j = 0; j < D; j++) g[j] += h[i] * (float)eng_r->gw[i * D + j] * eng_r->s_gw;
        for (int j = 0; j < D; j++) {
            g[j] = 1 / (1 + expf(-g[j]));
            float e = g[j] * ((float)ligne[j] * eng_r->s_table + (o >= 0 ? a->E[o][j] : 0));
            for (int k = 0; k < D; k++) x[k] += e * (float)eng_r->proj[j * D + k] * eng_r->s_proj;
        }
    }
    for (int i = 0; i < D; i++) m += x[i] / D;
    for (int i = 0; i < D; i++) var += (x[i] - m) * (x[i] - m) / D;
    float inv = 1 / sqrtf(var + 1e-5f);
    for (int i = 0; i < D; i++) { n[i] = (x[i] - m) * inv; f[i] = n[i] * (float)TR_LNFG[i] * TR_LNFG_SCALE + (float)TR_LNFB[i] * TR_LNFB_SCALE; }
    for (int v = 0; v < V; v++) { const int8_t *q = &TR_WTE[v * D]; float t = 0; for (int i = 0; i < D; i++) t += f[i] * (float)q[i]; d[v] = t * TR_WTE_SCALE[v]; }
    ap_sortie(a, f, d);
    float mx = d[0], tot = 0;
    for (int v = 1; v < V; v++) if (d[v] > mx) mx = d[v];
    float perte = mx - d[y];
    for (int v = 0; v < V; v++) tot += d[v] = expf(d[v] - mx);
    perte += logf(tot);
    if (!s || !isfinite(perte)) return perte;
    for (int v = 0; v < V; v++) d[v] /= tot;
    d[y] -= 1;
    float gf[D] = {0}, wd[AP_R] = {0};
    if (o >= 0 && r->le > 0) for (int v = 0; v < V; v++) { const int8_t *q = &TR_WTE[v * D]; float t = d[v] * TR_WTE_SCALE[v]; if (fabsf(d[v]) > 1e-5f) for (int i = 0; i < D; i++) gf[i] += t * (float)q[i]; }
    for (int i = 0; i < D; i++) for (int k = 0; k < AP_R; k++) z[k] += f[i] * a->U[i * AP_R + k];
    for (int k = 0; k < AP_R; k++) for (int v = 0; v < V; v++) wd[k] += a->W[k * V + v] * d[v];
    if (o >= 0 && r->le > 0) {
        float moy = 0, corr = 0, gx[D];
        for (int i = 0; i < D; i++) { for (int k = 0; k < AP_R; k++) gf[i] += a->U[i * AP_R + k] * wd[k]; gf[i] *= (float)TR_LNFG[i] * TR_LNFG_SCALE; moy += gf[i] / D; corr += gf[i] * n[i] / D; }
        for (int i = 0; i < D; i++) gx[i] = (gf[i] - moy - n[i] * corr) * inv;
        for (int j = 0; j < D; j++) { float t = 0; for (int k = 0; k < D; k++) t += (float)eng_r->proj[j * D + k] * gx[k]; ap_ada(&a->E[o][j], &s->E[o][j], g[j] * t * eng_r->s_proj, r->le); }
    }
    if (r->lr > 0) {
        for (int i = 0; i < D; i++) for (int k = 0; k < AP_R; k++) ap_ada(&a->U[i * AP_R + k], &s->U[i * AP_R + k], f[i] * wd[k], r->lr * .1f);
        for (int k = 0; k < AP_R; k++) for (int v = 0; v < V; v++) if (fabsf(d[v]) > 1e-5f) ap_ada(&a->W[k * V + v], &s->W[k * V + v], z[k] * d[v], r->lr);
    }
    if (r->lb > 0) for (int v = 0; v < V; v++) if (fabsf(d[v]) > 1e-5f) ap_ada(&a->b[v], &s->b[v], d[v], r->lb);
    return perte;
}
static int ap_tri(const int *ids, int i) { return i < 2 ? -1 : (int)((((uint32_t)ids[i - 2] * 31u + (uint32_t)ids[i - 1]) * 31u + (uint32_t)ids[i]) % ORBE_ENGRAM_TABLE_SIZE); }
