/* sens.c — compréhension d'intentions hors ligne (pQRNN/PRADO-like) : n-grammes de caractères 2-4 hachés
 * (FNV-1a + multiplicateur, 1024 buckets signés), projection U(8x1024) -> V(32x8) -> tête 12 classes,
 * abstention par seuil softmax. Poids int8 : main/sens_poids.h (8 832 paramètres, ~8,8 Ko).
 * Console : sens (état), sens=phrase (intention ou inconnu), sens.banc (banc intégré). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <stdint.h>
#include <stdbool.h>
#include "sens_poids.h"

static uint32_t sv_hash(const uint8_t *s, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= s[i]; h *= 16777619u; }
    return h;
}
static int sv_feats(const char *in, float *x)
{
    static char t[512]; size_t n = 0, m = 0;
    /* normalisation proche du Python : minuscules ASCII, apostrophe -> apostrophe + espace, espaces compactés, bordés */
    bool sp = true; bool first = true;
    for (const unsigned char *p = (const unsigned char *)in; *p && n < 240; p++) {
        unsigned char c = *p;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        if (c == '\'' || c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!sp) { t[n++] = ' '; sp = true; }
            if (c == '\'' && n < 250) { t[n++] = '\''; }
            continue;
        }
        if (c < 0x20) continue;
        t[n++] = (char)c; sp = false; first = false;
        (void)first;
    }
    if (n && t[n - 1] != ' ') t[n++] = ' ';
    m = n;
    memset(x, 0, SENS_B * sizeof(float));
    /* positions de début de codepoints UTF-8 pour des n-grammes de 2,3,4 caractères (comme Python) */
    size_t cp[260]; int nc = 0;
    for (size_t i = 0; i < m && nc < 256; ) {
        cp[nc++] = i; unsigned char c = (unsigned char)t[i];
        i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        if (i > m) i = m;
    }
    int npos = nc;
    for (int k = 2; k <= 4; k++) for (int i = 0; i + k <= npos; i++) {
        size_t a = cp[i], b = (i + k < npos) ? cp[i + k] : m;   /* fin du dernier codepoint = m ; cp[npos] non initialise = plantage */
        uint32_t h = sv_hash((const uint8_t *)t + a, b - a);
        uint32_t buck = (uint32_t)(((uint64_t)h * 2654435761ull & 0xffffffffull) >> 22);
        x[buck] += (h & 1) ? 1.f : -1.f;
    }
    float nn = 0; for (int j = 0; j < SENS_B; j++) nn += x[j] * x[j];
    nn = sqrtf(nn); if (nn < 1e-12f) nn = 1.f;
    for (int j = 0; j < SENS_B; j++) x[j] /= nn;
    return 0;
}
int sens_classe(const char *texte, float *proba)
{
    static float x[SENS_B], h[SENS_R], z[SENS_D], lo[SENS_N];
    sv_feats(texte, x);
    for (int r = 0; r < SENS_R; r++) {
        float s = 0; for (int j = 0; j < SENS_B; j++) s += (float)SENS_U[r][j] * x[j];
        h[r] = s * SENS_US[r];
    }
    for (int d = 0; d < SENS_D; d++) {
        float s = SENS_VB[d]; for (int r = 0; r < SENS_R; r++) s += (float)SENS_V[d][r] * h[r] * SENS_VS[d];
        z[d] = s > 0 ? s : 0;
    }
    int best = 0; float mx = -1e30f;
    for (int i = 0; i < SENS_N; i++) {
        float s = SENS_HB[i]; for (int d = 0; d < SENS_D; d++) s += (float)SENS_H[i][d] * z[d] * SENS_HS[i];
        lo[i] = s; if (s > mx) { mx = s; best = i; }
    }
    float sm = 0; for (int i = 0; i < SENS_N; i++) { lo[i] = expf(lo[i] - mx); sm += lo[i]; }
    float p = 1.f / sm; for (int i = 0; i < SENS_N; i++) if (i != best) p = fmaxf(p, lo[i] / sm);
    if (proba) *proba = lo[best] / sm;
    return (lo[best] / sm) >= SENS_SEUIL ? best : -1;
}
bool sens_console(const char *line)
{
    if (!strcmp(line, "sens")) {
        printf("@sens N=%d B=%d R=%d D=%d params=%d seuil=%.2f (2-4 grammes hachés 1024 -> 8 -> 32 -> 12)\n",
               SENS_N, SENS_B, SENS_R, SENS_D, SENS_B * SENS_R + SENS_R * SENS_D + SENS_D * SENS_N + SENS_R + SENS_D * 2 + SENS_N, (double)SENS_SEUIL);
        return true;
    }
    if (!strncmp(line, "sens=", 5)) {
        float p = 0; int c = sens_classe(line + 5, &p);
        if (c < 0) printf("@sens inconnu p=%.2f (sous seuil %.2f)\n", (double)p, (double)SENS_SEUIL);
        else printf("@sens intention=%s p=%.2f\n", SENS_NOMS[c], (double)p);
        return true;
    }
    if (!strcmp(line, "sens.banc")) {
        static const char *const ph[][2] = {
            {"salut le bleu", "salut"}, {"bonjour mon ami", "salut"}, {"quelle est ta batterie", "batterie"},
            {"combien de batterie", "batterie"}, {"raconte une blague", "blague"}, {"dis une blague", "blague"},
            {"tais toi", "tais_toi"}, {"silence", "tais_toi"}, {"merci beaucoup", "merci"}, {"au revoir", "au_revoir"},
            {"mode soutenu", "mode_soutenu"}, {"parle comme spykorbe", "mode_soutenu"}, {"quelle humeur", "humeur"},
            {"combien de neurones", "neurones"}, {"ça va", "ca_va"}, {"comment ça va", "ca_va"},
            {"mode bleu", "mode_bleu"}, {"quelle température", "temperature"}};
        static const char *const ood[] = {"mon chat ne s'appelle pas Gaston", "quel âge a mon chat",
            "la batterie de ma voiture est vide", "ouvre la porte de la cuisine", "joue de la musique",
            "raconte l'histoire de France", "le temps est pluvieux", "tais toi ou je m'en vais"};
        int ok = 0, n = (int)(sizeof ph / sizeof ph[0]);
        for (int i = 0; i < n; i++) { float p; int c = sens_classe(ph[i][0], &p);
            bool good = c >= 0 && !strcmp(SENS_NOMS[c], ph[i][1]); ok += good;
            printf("@sens banc %-28s -> %s p=%.2f %s\n", ph[i][0], c < 0 ? "inconnu" : SENS_NOMS[c], (double)p, good ? "OK" : "ERREUR"); }
        int fa = 0, no = (int)(sizeof ood / sizeof ood[0]);
        for (int i = 0; i < no; i++) { float p; int c = sens_classe(ood[i], &p);
            if (c >= 0) { fa++; printf("@sens banc OOD %-28s -> %s p=%.2f FAUX\n", ood[i], SENS_NOMS[c], (double)p); } }
        printf("@sens banc justes=%d/%d faux_accept_ood=%d/%d\n", ok, n, fa, no);
        return true;
    }
    return false;
}
