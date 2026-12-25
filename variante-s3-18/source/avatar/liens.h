#pragma once
/* liens.h 24/12 — la carte cherche ses propres liens, directs et indirects, entre tout ce qu'elle mesure.
 * 24 signaux, une fois par seconde : les 11 faces du SNN, les 11 canaux du matériel (ceux du modèle du monde), la
 * surprise du modèle du monde, et « parole » (le propriétaire a parlé dans la seconde). Chaque signal est centré et
 * réduit en ligne (moyenne et variance glissantes, ~10 min). Lien direct i -> j : corrélation glissante entre i à la
 * seconde d'avant et j maintenant (ce qui annonce quoi), C[i][j], ~10 min de mémoire.
 * Lien indirect i -> k -> j : |C[i][k]| x |C[k][j]| quand ce chemin dépasse nettement le lien direct : i agit sur j
 * en passant par k. Ce sont des corrélations mesurées, pas des causes ; >liens et l'outil bleu.liens les donnent
 * avec leur nombre d'échantillons. Gardé dans l'état vivant (vivant.h). */
enum { LI_N = 24 };
static const char *const LI_NOM[LI_N] = {"face1", "face2", "face3", "face4", "face5", "face6", "face7", "face8", "face9", "face10", "face11",
    "calcul", "memoire_interne", "plus_grand_bloc", "psram", "wifi", "recu", "envoye", "retard", "temperature", "batterie", "mouvement",
    "surprise_monde", "parole"};
typedef struct { float m[LI_N], v[LI_N], z[LI_N], C[LI_N][LI_N]; uint32_t n; } liens_t;
static EXT_RAM_BSS_ATTR liens_t li;
__attribute__((weak)) unsigned bleu_paroles(void) { return 0; }   /* main/ecoute.c : phrases entendues depuis le démarrage */
static void liens_pas(const float rates[11], const float c[11], float surprise) {
    static int64_t dernier; static unsigned par0;
    int64_t t = esp_timer_get_time();
    if (t - dernier < 1000000) return;
    dernier = t;
    float x[LI_N]; unsigned par = bleu_paroles();
    for (int i = 0; i < 11; i++) { x[i] = isfinite(rates[i]) ? rates[i] : NAN; x[11 + i] = isfinite(c[i]) ? c[i] : NAN; }
    x[22] = isfinite(surprise) ? surprise : NAN; x[23] = par != par0 ? 1.f : 0.f; par0 = par;
    const float a = li.n < 600 ? 1.f / (li.n + 1) : 1.f / 600, b = li.n < 600 ? 1.f / (li.n + 1) : 1.f / 600;
    float z[LI_N];
    for (int i = 0; i < LI_N; i++) {
        if (!isfinite(x[i])) { z[i] = NAN; continue; }
        float d = x[i] - li.m[i]; li.m[i] += a * d; li.v[i] += a * (d * (x[i] - li.m[i]) - li.v[i]);
        z[i] = li.v[i] > 1e-8f ? (x[i] - li.m[i]) / sqrtf(li.v[i]) : 0.f;
        if (z[i] > 4) z[i] = 4; else if (z[i] < -4) z[i] = -4;
    }
    if (li.n) for (int i = 0; i < LI_N; i++) if (isfinite(li.z[i])) for (int j = 0; j < LI_N; j++) if (isfinite(z[j]))
        li.C[i][j] += b * (li.z[i] * z[j] - li.C[i][j]);
    memcpy(li.z, z, sizeof z); li.n++;
}
/* Texte : les liens directs les plus forts (hors i -> i), puis les indirects qui ajoutent quelque chose. */
int orb_liens(char *o, size_t cap, int max) {
    int k = snprintf(o, cap, "echantillons=%u direct:", (unsigned)li.n);
    static uint8_t pris[LI_N][LI_N];   /* pas sur la pile : la console n'a que 5 Kio */
    memset(pris, 0, sizeof pris);
    for (int r = 0; r < max && k < (int)cap - 64; r++) {
        int bi = -1, bj = -1; float bv = .25f;
        for (int i = 0; i < LI_N; i++) for (int j = 0; j < LI_N; j++) if (i != j && !pris[i][j] && fabsf(li.C[i][j]) > bv) { bv = fabsf(li.C[i][j]); bi = i; bj = j; }
        if (bi < 0) break;
        pris[bi][bj] = 1; k += snprintf(o + k, cap - k, " %s->%s %+.2f;", LI_NOM[bi], LI_NOM[bj], li.C[bi][bj]);
    }
    k += snprintf(o + k, cap - k, " indirect:");
    memset(pris, 0, sizeof pris);
    for (int r = 0; r < max && k < (int)cap - 80; r++) {
        int bi = -1, bj = -1, bk = -1; float bv = .12f;
        for (int i = 0; i < LI_N; i++) for (int j = 0; j < LI_N; j++) {
            if (i == j || pris[i][j]) continue;
            for (int m = 0; m < LI_N; m++) {
                if (m == i || m == j) continue;
                float p = fabsf(li.C[i][m]) * fabsf(li.C[m][j]);
                if (p > bv && p > 1.5f * fabsf(li.C[i][j])) { bv = p; bi = i; bj = j; bk = m; }
            }
        }
        if (bi < 0) break;
        pris[bi][bj] = 1; k += snprintf(o + k, cap - k, " %s->%s->%s %.2f (direct %+.2f);", LI_NOM[bi], LI_NOM[bk], LI_NOM[bj], bv, li.C[bi][bj]);
    }
    return k;
}
/* page Mesures (vue SAVOIR) : liens directs nets (|C| > 0,25) et échantillons */
unsigned orb_liens_n(unsigned *ech) {
    unsigned n = 0;
    for (int i = 0; i < LI_N; i++) for (int j = 0; j < LI_N; j++) n += i != j && fabsf(li.C[i][j]) > .25f;
    if (ech) *ech = li.n;
    return n;
}
