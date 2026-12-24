/* aiguilleur.h 24/12 — relie le SNN et le JEPA à ce que dit la voix locale : ils choisissent la référence.
 *   famille (comiques ou musique x 80, 90, 2000) : les 11 faces du SNN, activité lissée sur ~1 min, votent (face f -> famille
 *     f % 6) ; réseau au repos : toutes égales ;
 *   humeur  (calme, curieux, joyeux, remué) : surprise du JEPA, surprise des faces, activité du SNN, surprise du matériel,
 *     par des poids fixés à la main (AIG_W) ;
 *   goût    : (réactions + 1) / (dites + 2) de chaque famille et humeur multiplie sa chance : la seule partie apprise.
 * Ce n'est pas une fusion de poids : chaque modèle garde les siens. C pur, essayé sur PC avec le même code. */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
enum { AIG_F = 6, AIG_H = 4 };
enum { AIG_CALME, AIG_CURIEUX, AIG_JOYEUX, AIG_REMUE };
typedef struct { float jepa, faces, snn, monde, face[11], appel; } aig_etat_t;   /* appel : 1 juste après avoir été nommé, décroît en 1 min */   /* ce que la carte ressent */
typedef struct { uint8_t dit, reac; } aig_gout_t;
static const char *const AIG_FAMILLE[AIG_F] = {"comiques 80", "comiques 90", "comiques 2000", "musique 80", "musique 90", "musique 2000"};
static const char *const AIG_HUMEUR[AIG_H] = {"calme", "curieux", "joyeux", "remué"};
static const float AIG_W[AIG_H][6] = {   /* biais, jepa, faces, snn, monde, appel ; entrées dans [0,1] */
    { 1.2f, -2.0f, -1.5f, -1.0f, -1.0f, -1.0f },
    {  .4f,  1.0f,   .5f,   .5f,   .5f,  1.0f },
    {  .0f,   .3f,   .5f,  2.0f,   .0f,  1.0f },
    { -1.0f, 2.5f,  1.5f,   .5f,  1.0f,   .0f } };
static float aig_01(float v, float plein) { v /= plein; return !(v > 0) ? 0 : v > 1 ? 1 : v; }   /* NaN -> 0 */
static float aig_gout(const aig_gout_t *g) { return 2 * (g->reac + 1.f) / (g->dit + 2.f); }
/* Rend vrai si le SNN a voté. */
static bool aig_probas(const aig_etat_t *e, const aig_gout_t gf[AIG_F], const aig_gout_t gh[AIG_H], float pf[AIG_F], float ph[AIG_H])
{
    const float x[6] = {1, aig_01(e->jepa, .6f), aig_01(e->faces, .3f), aig_01(e->snn, .05f), aig_01(e->monde, 1), aig_01(e->appel, 1)};
    float t = 0, m = 0, v[AIG_F] = {0};
    for (int h = 0; h < AIG_H; h++) { float a = 0; for (int i = 0; i < 6; i++) a += AIG_W[h][i] * x[i]; t += ph[h] = expf(a) * aig_gout(&gh[h]); }
    for (int h = 0; h < AIG_H; h++) ph[h] /= t;
    for (int f = 0; f < 11; f++) if (e->face[f] > 0) v[f % AIG_F] += f == 5 ? 2 * e->face[f] : e->face[f];   /* la famille 5 n'a qu'une face */
    for (int f = 0; f < AIG_F; f++) if (v[f] > m) m = v[f];
    bool actif = m > 1e-4f; t = 0;
    for (int f = 0; f < AIG_F; f++) t += pf[f] = (actif ? .15f + v[f] / m : 1) * aig_gout(&gf[f]);
    for (int f = 0; f < AIG_F; f++) pf[f] /= t;
    return actif;
}
