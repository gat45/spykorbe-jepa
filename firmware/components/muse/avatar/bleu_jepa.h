/* bleu_jepa.h 23/12 — base commune SNN / modèle du monde (« JEPA du Bleu »).
 * x = 11 taux des faces du SNN + 11 canaux matériels + 4 traces de conversation Muse
 *     (entendu, réponse, fin de tour, erreur ; via bleu_chat_tap), normalisés en ligne.
 * Encodeur partagé E (8 x 26, GHA de Sanger), cible E_ema (tau 0,99, sans gradient),
 * prédicteur latent P : z(t) -> z_cible(t+1) (NLMS), têtes H : [z(t), 1, x_j(t), x_j(t-1)] -> x_j(t+1) (NLMS).
 *
 * Mesure (corrigée le 23/12 au soir) : chaque erreur est prise AVANT l'apprentissage du pas. Deux références
 * naïves par canal : garder la dernière valeur (persistance) et prédire la moyenne (0 une fois normalisé).
 *   gain = 1 - somme(err_tete) / somme(min(err_persistance, err_moyenne))
 * L'ancien « skill contre la persistance » vaut déjà ~+0,5 sur du bruit pur sans rien apprendre : il reste
 * affiché, mais seul « gain » (> 0) dit que la base prédit mieux que les deux références.
 *
 * Mémoire : l'état appris (poids, moyennes) est recopié en flash toutes les 30 min par la tâche du journal
 * (deux secteurs en alternance, numéro + CRC) et relu au démarrage. >orb.jepa, =on, =off, =save, =reset */
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdbool.h>
#include "esp_attr.h"
#include <string.h>
#include <stdatomic.h>
#include "bleu_stats.h"
#define BJ_X 26   /* 11 faces + 11 matériel + 4 conversation Muse */
#define BJ_Z 8
#define BJ_U (BJ_Z + 3)   /* latent, biais, x_j(t), x_j(t-1) */
typedef struct {   /* ce qui survit aux redémarrages : poids ET statistiques */
    float mu[BJ_X], var[BJ_X];
    float E[BJ_Z][BJ_X], Et[BJ_Z][BJ_X], P[BJ_Z][BJ_Z+1], H[BJ_X][BJ_U];
    /* 25/12 : les erreurs lissées (têtes, persistance, moyenne), la variance/moyenne/covariance du latent,
       les erreurs latentes et la surprise sont sauvées avec les poids : au redémarrage les gains et les
       références naïves reprennent au lieu de repartir de zéro. */
    float zvar[BJ_Z], zm[BJ_Z], zc[BJ_Z][BJ_Z];
    float eh[BJ_X], ep[BJ_X], em[BJ_X];
    float e_lat, e_lat_p, surprise;
    unsigned n;   /* pas de toute la vie */
} BleuJepaAcquis;
_Static_assert(sizeof(BleuJepaAcquis) <= BLEU_JEPA_MAX, "etat JEPA trop grand pour un secteur");
typedef struct {
    BleuJepaAcquis a;
    float xp[BJ_X], xpp[BJ_X], zp[BJ_Z];
    float eh[BJ_X], ep[BJ_X], em[BJ_X];   /* erreurs quadratiques lissées par canal : tête, persistance, moyenne */
    float zvar[BJ_Z], zm[BJ_Z], zc[BJ_Z][BJ_Z], e_lat, e_lat_p, surprise;   /* zm/zc : moyenne et covariance centrées (issues 16) ; e_lat_p : persistance latente */
    unsigned hist;   /* pas consécutifs depuis le démarrage ou la reprise */
    unsigned n_boot;
} BleuJepa;
static EXT_RAM_BSS_ATTR BleuJepa bj;
/* Échange avec la tâche du journal : 0 libre, 1 copie demandée, 2 copie prête, 3 état relu à appliquer. */
static EXT_RAM_BSS_ATTR BleuJepaAcquis bj_buf;
static atomic_int bj_xchg;
static volatile unsigned bj_saves, bj_restored;
/* Conversation Muse : appelé par muse_chat_turn_event (muse_chat_session.cpp) à chaque événement lu. */
static atomic_uint bj_ev[4];          /* 0 entendu, 1 réponse, 2 fin, 3 erreur */
static unsigned bj_ev_seen[4];
static float bj_tr[4];
void bleu_chat_tap(int type) {
    int k = type == 1 ? 0 : type == 2 ? 1 : type == 3 ? 2 : type == 4 ? 3 : -1;   /* HEARD, REPLY, DONE, ERROR */
    if (k >= 0) atomic_fetch_add(&bj_ev[k], 1);
    extern void conscience_external(void);
    conscience_external();   /* conscience.h : la conversation est un événement extérieur */
}
static atomic_int bj_on = 1;
static inline void bj_enc(float W[BJ_Z][BJ_X], const float *x, float *z) {
    for (int i = 0; i < BJ_Z; i++) { float s = 0; for (int j = 0; j < BJ_X; j++) s += W[i][j] * x[j]; z[i] = s; }
}
static bool bj_sane(const BleuJepaAcquis *a) {
    const float *f = (const float *)a;
    for (size_t i = 0; i < offsetof(BleuJepaAcquis, n) / sizeof(float); i++) if (!isfinite(f[i]) || fabsf(f[i]) > 1e4f) return false;
    for (int j = 0; j < BJ_X; j++) if (a->var[j] < 0) return false;
    return a->n > 0;
}
/* Seule la tâche du journal inspecte son tampon d'échange dédié ici. */
bool bleu_jepa_buffer_sane(void);
bool bleu_jepa_buffer_sane(void) { return bj_sane(&bj_buf); }
static void bj_step(const float rates[11], const float hw[11]) {
    BleuJepaAcquis *a = &bj.a;
    int xc = atomic_load(&bj_xchg);
    if (xc == 3) {   /* état du dernier démarrage : repris s'il est sain, sinon on repart de zéro */
        if (bj_sane(&bj_buf)) {
            memcpy(a, &bj_buf, sizeof *a);
            memcpy(bj.zvar, bj_buf.zvar, sizeof bj.zvar); memcpy(bj.zm, bj_buf.zm, sizeof bj.zm); memcpy(bj.zc, bj_buf.zc, sizeof bj.zc);
            memcpy(bj.eh, bj_buf.eh, sizeof bj.eh); memcpy(bj.ep, bj_buf.ep, sizeof bj.ep); memcpy(bj.em, bj_buf.em, sizeof bj.em);
            bj.e_lat = bj_buf.e_lat; bj.e_lat_p = bj_buf.e_lat_p; bj.surprise = bj_buf.surprise;
            bj_restored = a->n; bj.hist = 0;   /* 2 pas sans apprentissage : xp/xpp/zp se remplissent avec les stats reprises */
        }
        atomic_store(&bj_xchg, 0);
    } else if (xc == 1) {
        memcpy(&bj_buf, a, sizeof bj_buf);
        memcpy(bj_buf.zvar, bj.zvar, sizeof bj_buf.zvar); memcpy(bj_buf.zm, bj.zm, sizeof bj_buf.zm); memcpy(bj_buf.zc, bj.zc, sizeof bj_buf.zc);
        memcpy(bj_buf.eh, bj.eh, sizeof bj_buf.eh); memcpy(bj_buf.ep, bj.ep, sizeof bj_buf.ep); memcpy(bj_buf.em, bj.em, sizeof bj_buf.em);
        bj_buf.e_lat = bj.e_lat; bj_buf.e_lat_p = bj.e_lat_p; bj_buf.surprise = bj.surprise;
        atomic_store(&bj_xchg, 2);
    }
    if (!atomic_load(&bj_on)) { bj.hist = 0; return; }   /* les poids restent ; pas de saut fictif à la reprise */
    float x[BJ_X];
    for (int k = 0; k < 4; k++) {   /* trace décroissante (~1 s) de chaque type d'événement */
        unsigned n = atomic_load(&bj_ev[k]); bj_tr[k] = .9f * bj_tr[k] + (n != bj_ev_seen[k]); bj_ev_seen[k] = n;
    }
    for (int j = 0; j < BJ_X; j++) {
        float v = j < 11 ? rates[j] : j < 22 ? hw[j - 11] : bj_tr[j - 22];
        if (!isfinite(v)) v = a->n ? a->mu[j] : 0;
        if (!a->n) { a->mu[j] = v; a->var[j] = 1e-2f; }
        /* normaliser avec la moyenne d'AVANT ce pas : la référence « moyenne » ne voit pas la valeur à prédire */
        float d = v - a->mu[j];
        float varj = a->var[j] > 1e-6f ? a->var[j] : 1e-6f;   /* plancher : un canal constant ne divise jamais par ~0 */
        x[j] = d / sqrtf(varj + 1e-4f);
        x[j] = x[j] > 4 ? 4 : x[j] < -4 ? -4 : x[j];   /* z-score borne : |x| <= 4, jamais 1e6 */
        a->mu[j] += .01f * d; a->var[j] += .01f * (d * d - a->var[j]);
        if (a->var[j] < 1e-6f) a->var[j] = 1e-6f;
    }
    if (!a->n) {   /* départ : E = base orthonormée déterministe (rang 8), cible = copie */
        for (int i = 0; i < BJ_Z; i++) {   /* vecteurs pseudo-aléatoires fixes (hash entier, sans libm) */
            for (int j = 0; j < BJ_X; j++) {
                uint32_t h = (uint32_t)(i + 1) * 2654435761u ^ (uint32_t)(j + 1) * 2246822519u;
                h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                a->E[i][j] = ((h & 0xffffu) / 32768.f - 1.f);
            }
        }
        for (int i = 0; i < BJ_Z; i++) {   /* Gram-Schmidt : lignes orthonormées, covariance initiale identité */
            for (int k = 0; k < i; k++) {
                float d = 0; for (int j = 0; j < BJ_X; j++) d += a->E[i][j] * a->E[k][j];
                for (int j = 0; j < BJ_X; j++) a->E[i][j] -= d * a->E[k][j];
            }
            float n = 0; for (int j = 0; j < BJ_X; j++) n += a->E[i][j] * a->E[i][j];
            n = n > 1e-12f ? 1.f / sqrtf(n) : 0.f;
            for (int j = 0; j < BJ_X; j++) a->E[i][j] *= n;
        }
        memcpy(a->Et, a->E, sizeof a->E);
    }
    float z[BJ_Z], zt[BJ_Z];
    bj_enc(a->E, x, z); bj_enc(a->Et, x, zt);
    if (bj.hist >= 2) {
        float u[BJ_U], nz = 1; memcpy(u, bj.zp, sizeof bj.zp); u[BJ_Z] = 1;
        for (int k = 0; k < BJ_Z; k++) nz += u[k] * u[k];
        float el = 0, elp = 0, r = bj.hist < 52 ? 1.f / (bj.hist - 1) : .02f;   /* moyenne simple au début, lissée ensuite */
        for (int i = 0; i < BJ_Z; i++) { float p = 0; for (int k = 0; k <= BJ_Z; k++) p += a->P[i][k] * u[k];
            float e = zt[i] - p, ep = zt[i] - bj.zp[i]; el += e * e; elp += ep * ep;
            for (int k = 0; k <= BJ_Z; k++) a->P[i][k] += .05f * e * u[k] / nz; }
        for (int j = 0; j < BJ_X; j++) {
            u[BJ_Z + 1] = bj.xp[j]; u[BJ_Z + 2] = bj.xpp[j];
            float nu = nz + u[BJ_Z + 1] * u[BJ_Z + 1] + u[BJ_Z + 2] * u[BJ_Z + 2], p = 0;
            for (int k = 0; k < BJ_U; k++) p += a->H[j][k] * u[k];
            float e = x[j] - p, eo = x[j] - bj.xp[j];
            bj.eh[j] += r * (e * e - bj.eh[j]); bj.ep[j] += r * (eo * eo - bj.ep[j]); bj.em[j] += r * (x[j] * x[j] - bj.em[j]);
            for (int k = 0; k < BJ_U; k++) a->H[j][k] += .05f * e * u[k] / nu;
        }
        bj.e_lat += r * (el / BJ_Z - bj.e_lat);
        bj.e_lat_p += r * (elp / BJ_Z - bj.e_lat_p);   /* référence : garder le latent précédent */
        bj.surprise = sqrtf(el / BJ_Z);
    }
    /* encodeur : GHA de Sanger (composantes principales en ligne, normes bornées) puis cible EMA */
    for (int i = 0; i < BJ_Z; i++) {
        for (int j = 0; j < BJ_X; j++) { float r = x[j]; for (int k = 0; k <= i; k++) r -= z[k] * a->E[k][j];
            a->E[i][j] += 1e-3f * z[i] * r; }
        float dz = z[i] - bj.zm[i];
        bj.zvar[i] += .01f * (dz * dz - bj.zvar[i]);   /* variance centrée, pas second moment */
        bj.zm[i] += .01f * dz;
    }
    for (int i = 0; i < BJ_Z; i++) for (int k = 0; k <= i; k++) {
        float c = (z[i] - bj.zm[i]) * (z[k] - bj.zm[k]); bj.zc[i][k] += .005f * (c - bj.zc[i][k]); bj.zc[k][i] = bj.zc[i][k];
    }
    /* Décorrélation douce du latent (covariance VICReg, petit pas), seulement quand la covariance est estimée.
       Les axes corrélés s'écartent sans casser l'ordre de Sanger ni les normes des lignes de E. */
    if (bj.hist > 200) {
        static EXT_RAM_BSS_ATTR float dE[BJ_Z][BJ_X];
        memset(dE, 0, sizeof dE);
        for (int i = 0; i < BJ_Z; i++) for (int k = 0; k < BJ_Z; k++) if (k != i) {
            float r = bj.zc[i][k] / sqrtf(fmaxf(bj.zc[i][i] * bj.zc[k][k], 1e-9f));
            for (int j = 0; j < BJ_X; j++) dE[i][j] -= 2e-4f * r * a->E[k][j];
        }
        for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++) a->E[i][j] += dE[i][j];
    }
    for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++) a->Et[i][j] += .01f * (a->E[i][j] - a->Et[i][j]);
    memcpy(bj.xpp, bj.xp, sizeof bj.xp); memcpy(bj.zp, z, sizeof z); memcpy(bj.xp, x, sizeof x);
    a->n++; bj.hist++; bj.n_boot++;
}
/* somme des erreurs ; *best = la meilleure référence naïve, canal par canal */
static float bj_gain(float *head, float *hold, float *mean, float *best, int *wins) {
    float h = 0, p = 0, m = 0, b = 0; int w = 0;
    for (int j = 0; j < BJ_X; j++) {
        float q = bj.ep[j] < bj.em[j] ? bj.ep[j] : bj.em[j];
        h += bj.eh[j]; p += bj.ep[j]; m += bj.em[j]; b += q; w += bj.eh[j] < .95f * q;
    }
    if (head) { *head = h / BJ_X; *hold = p / BJ_X; *mean = m / BJ_X; *best = b / BJ_X; *wins = w; }
    return b > 1e-6f ? 1 - h / b : 0;
}
static bool bj_console(const char *line) {
    if (!strcmp(line, "orb.jepa=on")) { atomic_store(&bj_on, 1); printf("@jepa on\n"); return true; }
    if (!strcmp(line, "orb.jepa=off")) { atomic_store(&bj_on, 0); printf("@jepa off\n"); return true; }
    if (!strcmp(line, "orb.jepa=save")) { int z = 0; bool ok = atomic_compare_exchange_strong(&bj_xchg, &z, 1); printf("@jepa save %s\n", ok ? "demandee" : "occupe"); return true; }
    if (!strcmp(line, "orb.jepa=reset")) { memset(&bj, 0, sizeof bj); atomic_store(&bj_xchg, 0); printf("@jepa reset\n"); return true; }
    if (strcmp(line, "orb.jepa")) return false;
    float h, p, m, b; int w; float g = bj_gain(&h, &p, &m, &b, &w);
    /* 24/12 (audit) : « gain » ne mesure que les têtes H (P n'y entre pas) ; on l'affiche aussi sous
       gain_tetes, et on sépare la prédiction latente P face à la persistance du latent (p_skill). */
    float ps = bj.e_lat_p > 1e-9f ? 1.f - bj.e_lat / bj.e_lat_p : 0.f;
    printf("@jepa on=%d n=%u n_demarrage=%u repris=%u sauvegardes=%u gain=%+.3f gain_tetes=%+.3f canaux_gagnes=%d/%d err_tetes=%.4f err_persist=%.4f err_moyenne=%.4f err_meilleure=%.4f skill_vs_persistance=%+.3f err_latente=%.4f err_latente_persist=%.4f p_skill=%+.3f surprise=%.3f conv=%u,%u,%u,%u zvar=",
           atomic_load(&bj_on), bj.a.n, bj.n_boot, bj_restored, bj_saves, g, g, w, BJ_X, h, p, m, b, p > 1e-9f ? 1 - h / p : 0, bj.e_lat, bj.e_lat_p, ps, bj.surprise,
           atomic_load(&bj_ev[0]), atomic_load(&bj_ev[1]), atomic_load(&bj_ev[2]), atomic_load(&bj_ev[3]));
    for (int i = 0; i < BJ_Z; i++) printf("%s%.3f", i ? "," : "", bj.zvar[i]);
    {   /* issue 16 : visibles seulement apres hist > 200 (decorrelation active) */
        float tr = 0, tr2 = 0, cm = 0, dd = 0, ne = 0; int ci = 0, ck = 0;
        for (int i = 0; i < BJ_Z; i++) { tr += bj.zc[i][i]; for (int j = 0; j < BJ_Z; j++) tr2 += bj.zc[i][j] * bj.zc[i][j]; }
        for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < i; j++) {
            float r = bj.zc[i][j] / sqrtf(fmaxf(bj.zc[i][i] * bj.zc[j][j], 1e-12f));
            if (fabsf(r) > fabsf(cm)) { cm = r; ci = i; ck = j; }
        }
        for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++) { float e = bj.a.E[i][j] - bj.a.Et[i][j]; dd += e * e; ne += bj.a.E[i][j] * bj.a.E[i][j]; }
        printf(" rang=%.2f/8 z0=%.0f%% corrmax=%+.2f(z%d,z%d) ecart_E_Et=%.4f hist=%u", tr2 > 1e-12f ? tr * tr / tr2 : 0.f,
               tr > 1e-12f ? 100 * bj.zc[0][0] / tr : 0.f, cm, ci, ck, ne > 0 ? sqrtf(dd / ne) : 0.f, bj.hist);
    }
    printf("\n");
    return true;
}
/* Lu par evergost_link.inc : l'état de la base commune va dans la réponse que Muse lit avant de parler. */
void bleu_jepa_read(float *skill, float *surprise, int *ready) {
    *skill = bj_gain(NULL, NULL, NULL, NULL, NULL);
    *surprise = bj.surprise; *ready = atomic_load(&bj_on) && bj.hist > 300;
}
/* bleu.latent (main/bleu_outils.c) : Muse voit l'espace latent et les poids tels qu'ils sont, en nombres mesurés. */
static const char *const BJ_NOM[BJ_X] = {"face1","face2","face3","face4","face5","face6","face7","face8","face9","face10","face11",
    "calcul","memoire_interne","plus_grand_bloc","psram","wifi","recu","envoye","retard","temperature","batterie","mouvement",
    "muse_entendu","muse_reponse","muse_fin","muse_erreur"};
int bleu_latent_texte(char *o, size_t cap) {
    int k = snprintf(o, cap, "pas=%u gain=%+.3f surprise=%.3f err_latente=%.4f z=", bj.a.n, bj_gain(NULL, NULL, NULL, NULL, NULL), bj.surprise, bj.e_lat);
    for (int i = 0; i < BJ_Z && k < (int)cap - 16; i++) k += snprintf(o + k, cap - k, "%s%+.2f", i ? "," : "", bj.zp[i]);
    k += snprintf(o + k, cap - k, " variance_z=");
    for (int i = 0; i < BJ_Z && k < (int)cap - 16; i++) k += snprintf(o + k, cap - k, "%s%.3f", i ? "," : "", bj.zvar[i]);
    /* chaque axe latent : les deux entrées qui pèsent le plus dans l'encodeur E */
    k += snprintf(o + k, cap - k, " axes:");
    for (int i = 0; i < BJ_Z && k < (int)cap - 80; i++) {
        int a = 0, b = 1; if (fabsf(bj.a.E[i][b]) > fabsf(bj.a.E[i][a])) { a = 1; b = 0; }
        for (int j = 2; j < BJ_X; j++) { float v = fabsf(bj.a.E[i][j]); if (v > fabsf(bj.a.E[i][a])) { b = a; a = j; } else if (v > fabsf(bj.a.E[i][b])) b = j; }
        k += snprintf(o + k, cap - k, " z%d=%+.2f*%s%+.2f*%s;", i, bj.a.E[i][a], BJ_NOM[a], bj.a.E[i][b], BJ_NOM[b]);
    }
    /* chaque canal : ce que la tête prévoit mieux (>0) ou moins bien (<0) que la meilleure référence naïve */
    k += snprintf(o + k, cap - k, " canaux:");
    for (int j = 0; j < BJ_X && k < (int)cap - 40; j++) {
        float r = fminf(bj.ep[j], bj.em[j]);
        if (bj.em[j] < 1e-6f) k += snprintf(o + k, cap - k, " %s=constant", BJ_NOM[j]);   /* variance nulle : E[x^2] ~ 0 */
        else if (r < 1e-3f) k += snprintf(o + k, cap - k, " %s=lent", BJ_NOM[j]);   /* signal variable mais persistance quasi parfaite : ratio non mesurable */
        else { float sk = 1 - bj.eh[j] / r; sk = sk > 99 ? 99 : sk < -99 ? -99 : sk;
               k += snprintf(o + k, cap - k, " %s=%+.2f", BJ_NOM[j], sk); }
    }
    float pn = 0; for (int i = 0; i < BJ_Z; i++) for (int j = 0; j <= BJ_Z; j++) pn += bj.a.P[i][j] * bj.a.P[i][j];
    k += snprintf(o + k, cap - k, " norme_predicteur=%.3f", sqrtf(pn));
    /* issue 16 : rang effectif (Σλ)²/Σλ² sur la covariance centrée, part du 1er axe, corrélation max, écart E/Et */
    float tr = 0, tr2 = 0, cmax = 0, d = 0, ne = 0; int ci = 0, ck = 0;
    for (int i = 0; i < BJ_Z; i++) { tr += bj.zc[i][i]; for (int j = 0; j < BJ_Z; j++) tr2 += bj.zc[i][j] * bj.zc[i][j]; }
    for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < i; j++) {
        float r = bj.zc[i][j] / sqrtf(fmaxf(bj.zc[i][i] * bj.zc[j][j], 1e-12f));
        if (fabsf(r) > fabsf(cmax)) { cmax = r; ci = i; ck = j; }
    }
    for (int i = 0; i < BJ_Z; i++) for (int j = 0; j < BJ_X; j++) { float e = bj.a.E[i][j] - bj.a.Et[i][j]; d += e * e; ne += bj.a.E[i][j] * bj.a.E[i][j]; }
    k += snprintf(o + k, cap - k, " rang_effectif=%.2f/8 part_z0=%.0f%% correlation_max=%+.2f(z%d,z%d) ecart_E_Et=%.4f",
                  tr2 > 1e-12f ? tr * tr / tr2 : 0.f, tr > 1e-12f ? 100 * bj.zc[0][0] / tr : 0.f, cmax, ci, ck, ne > 0 ? sqrtf(d / ne) : 0.f);
    return k;
}
/* Côté journal (tâche à pile interne, seule à écrire la flash) : voir main/journal.c. */
size_t bleu_jepa_size(void) { return sizeof(BleuJepaAcquis); }
void *bleu_jepa_buffer(void) { return &bj_buf; }
bool bleu_jepa_ask(void) { int z = 0; return bj.n_boot > 600 && atomic_compare_exchange_strong(&bj_xchg, &z, 1); }
bool bleu_jepa_copy_ready(void) { return atomic_load(&bj_xchg) == 2; }
void bleu_jepa_written(bool ok) { if (ok) bj_saves++; atomic_store(&bj_xchg, 0); }
void bleu_jepa_loaded(void) { atomic_store(&bj_xchg, 3); }
