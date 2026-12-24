/* llm_conte.h 24/12 — une histoire courte du petit modèle, faite pour être dite : tirage sage (4 candidats, température
 * 0,4, répétitions freinées), arrêt au changement de paragraphe, trois phrases entières au plus. C pur : le même code
 * tourne sur PC pour relire les sorties. Le modèle (327 k paramètres) invente encore des mots. */
#pragma once
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "orbe_bpe.h"
#include "orbe_text.h"
#include "transformer_step.h"
static const char *const CONTE_DEBUT[] = {"Il était une fois un petit robot", "Il était une fois une petite étoile", "Le petit chat", "Un jour, un petit garçon", "Un matin, une petite fille", "Il était une fois un gros ours"};
#define CONTE_N ((int)(sizeof CONTE_DEBUT / sizeof *CONTE_DEBUT))
static int conte_tire(const float *l, unsigned V, const int *ids, int n, float u)
{
    enum { K = 4 };
    int c[K], k = 0; float v[K];
    for (unsigned i = 0; i < V; i++) {
        float x = l[i];
        for (int j = n > 24 ? n - 24 : 0; j < n; j++) if (ids[j] == (int)i) { x -= .6f; break; }
        if (k == K && x <= v[K - 1]) continue;
        int p = k < K ? k++ : K - 1;
        while (p && v[p - 1] < x) { v[p] = v[p - 1]; c[p] = c[p - 1]; p--; }
        v[p] = x; c[p] = (int)i;
    }
    float s = 0, m = v[0];
    for (int i = 0; i < k; i++) s += v[i] = expf((v[i] - m) / .4f);
    u *= s;
    for (int i = 0; i < k; i++) if ((u -= v[i]) < 0) return c[i];
    return c[0];
}
/* Coupe à la dernière phrase entière ; rend le nombre de phrases gardées. *para : un paragraphe a commencé. */
static int conte_coupe(char *o, size_t saut, bool *para)   /* saut : le début donné, où l'on ne coupe pas */
{
    char *fin = NULL; int ph = 0; *para = false;
    if (saut > strlen(o)) saut = strlen(o);
    for (char *p = o + saut; *p; p++) {
        if (*p == '\n' && ph) { *para = true; break; }
        if (*p == '\n' || *p == '\r' || *p == '"') *p = ' ';
        if ((*p == '.' || *p == '!' || *p == '?') && p - o < 300) { fin = p + 1; if (++ph == 3) break; }
    }
    if (fin) *fin = 0;
    return ph;
}
/* alea() dans [0,1[ ; stop() vrai : on abandonne. Faux si rien de dicible. */
static bool conte(const char *debut, float (*alea)(void), bool (*stop)(void), char *o, size_t cap, int *jetons)
{
    static int ids[80]; static char brut[512];
    transformer_reset();
    int n = (int)orbe_encode(debut, strlen(debut), ids, 40), n0 = n;
    if (n <= 0) return false;
    for (int i = 0; i < n; i++) if (transformer_step(ids[i])) return false;
    while (n < (int)transformer_capacity() - 1) {
        if (stop()) return false;
        int t = conte_tire(transformer_logits(), transformer_vocab_size(), ids, n, alea());
        ids[n++] = t;
        if (transformer_step(t)) break;
        bool para;
        orbe_detokenize(ids, n, brut, sizeof brut);
        if (conte_coupe(brut, strlen(debut), &para) == 3 || para) break;
    }
    bool para;
    orbe_detokenize(ids, n, brut, sizeof brut);
    int ph = conte_coupe(brut, strlen(debut), &para);
    *jetons = n - n0;
    if (!ph || strlen(brut) >= cap) return false;
    strcpy(o, brut);
    return true;
}
