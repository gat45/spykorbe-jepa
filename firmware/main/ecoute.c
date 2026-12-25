/* ecoute.c 23/12 — le Bleu t'entend sans Muse : une vingtaine de demandes en français, reconnues sur la carte.
 *
 * Appui sur la touche de parole, Muse coupée ou injoignable : muse_voice.c capture la phrase (pré-roulement compris,
 * 2,5 s au plus) et appelle bleu_comprendre(). Ici : log-mel 40 bandes (FFT 512, pas 256, comme
 * outils/voix/ecoute_commun.py), un petit réseau convolutif (outils/voix/entraine_ecoute.py, pack « modeles »,
 * entrée « ecoute »), puis la réponse de l'intention, dite par la voix enregistrée (Gilles) ou PicoTTS.
 * Rien ne sort de la carte. 24/12 : le réseau ne passe pas d'une voix à l'autre (mesuré, voir plus bas) ; l'écoute
 * réelle se fait par enrôlement : >ecoute.apprends (guidé, 2 fois chaque demande), >ecoute.apprends=NOM, >ecoute.oublie,
 * >ecoute.gabarits, >ecoute, >ecoute.essai (enrôlement simulé par PicoTTS, sur la carte). */
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "bleu_pack.h"
#include "bleu_stats.h"
#include "voix.h"
#include "ecoute.h"
#include "muse_state.h"

static const char *TAG = "ecoute";
#define SR 16000
#define NFFT 512
#define HOP 256
#define NMEL 40
#define T 156
#define FMIN 60.f
#define FMAX 7600.f

/* Pack « ecoute » : tête puis poids float32 (convolutions BN repliée : W[cout][cin][k], b[cout] ; puis FC). */
typedef struct {
    char magic[4]; uint32_t version, nmel, t, classes, ncouches;
    uint32_t cin[4], cout[4], k[4], s[4];
    float seuil;   /* confiance minimale, choisie sur la validation */
    uint32_t rsv[3];
} ec_tete_t;

static ec_tete_t s_t;
static float *s_w;               /* poids en PSRAM */
static const float *s_cw[4], *s_cb[4], *s_fw, *s_fb;
static EXT_RAM_BSS_ATTR float s_mel[NMEL][NFFT / 2 + 1];   /* banc de filtres (dense, 41 Ko, en PSRAM : pas en RAM interne) */
static float s_fen[NFFT];
static bool s_charge, s_essai_ok;
static struct { unsigned n, compris; int dernier; float conf; unsigned ms_car, ms_res, ech; } s_d = {.dernier = -1};

static float hz2mel(float f) { return 2595.f * log10f(1.f + f / 700.f); }
static float mel2hz(float m) { return 700.f * (powf(10.f, m / 2595.f) - 1.f); }

static bool charge(void)
{
    if (s_charge) return s_w != NULL;
    s_charge = true;
    uint32_t taille = bleu_pack_taille("ecoute");
    if (taille < sizeof s_t) return false;
    if (!bleu_pack_lire("ecoute", 0, &s_t, sizeof s_t) || memcmp(s_t.magic, "ECOU", 4) || s_t.version != 1 || s_t.nmel != NMEL
        || s_t.t != T || s_t.classes != EC_N + 1 || s_t.ncouches != 4) { ESP_LOGW(TAG, "modèle d'écoute absent ou d'une autre forme"); return false; }
    s_w = bleu_pack_load("ecoute", taille);   /* CRC vérifié */
    if (!s_w) return false;
    const float *p = (const float *)((const uint8_t *)s_w + sizeof s_t);
    for (int l = 0; l < 4; l++) { s_cw[l] = p; p += s_t.cout[l] * s_t.cin[l] * s_t.k[l]; s_cb[l] = p; p += s_t.cout[l]; }
    s_fw = p; p += s_t.classes * 2 * s_t.cout[3]; s_fb = p; p += s_t.classes;
    if ((const uint8_t *)p - (const uint8_t *)s_w != (ptrdiff_t)taille) { ESP_LOGE(TAG, "taille du modèle fausse"); heap_caps_free(s_w); s_w = NULL; return false; }
    /* banc mel, comme ecoute_commun.banc_mel() */
    float m0 = hz2mel(FMIN), m1 = hz2mel(FMAX), f[NMEL + 2];
    for (int i = 0; i < NMEL + 2; i++) f[i] = mel2hz(m0 + (m1 - m0) * i / (NMEL + 1)) * NFFT / SR;
    for (int i = 0; i < NMEL; i++) for (int k = 0; k <= NFFT / 2; k++) {
        float a = f[i], c = f[i + 1], b = f[i + 2], w = 0;
        if (a < k && k < c) w = (k - a) / (c - a); else if (c <= k && k < b) w = (b - k) / (b - c);
        s_mel[i][k] = w;
    }
    for (int n = 0; n < NFFT; n++) s_fen[n] = .5f - .5f * cosf(2.f * (float)M_PI * n / NFFT);
    ESP_LOGI(TAG, "modèle d'écoute : %u classes, %u octets, seuil %.2f", (unsigned)s_t.classes, (unsigned)taille, s_t.seuil);
    return true;
}
__attribute__((weak)) bool bleu_muse_coupee(void);

/* FFT complexe radix 2, en place (n = 512). */
static void fft(float *re, float *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) {
        int b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        float a = -2.f * (float)M_PI / len, wr = cosf(a), wi = sinf(a);
        for (int i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                float ur = re[i + k], ui = im[i + k];
                float vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci, vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
                re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
                float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
}

/* log-mel puis cadre de T trames centré sur la parole, moyenne de chaque bande retirée (ecoute_commun.cadre). */
static int caracteristiques(const int16_t *x, size_t n, float *out /* T*NMEL */)
{
    int nt = n < NFFT ? 1 : 1 + (int)((n - NFFT) / HOP);
    float *lm = heap_caps_malloc((size_t)nt * NMEL * sizeof(float), MALLOC_CAP_SPIRAM);
    static float re[NFFT], im[NFFT];
    if (!lm) return -1;
    float lmin = 1e9f, emax = -1e9f;
    for (int t = 0; t < nt; t++) {
        for (int i = 0; i < NFFT; i++) { size_t k = (size_t)t * HOP + i; re[i] = (k < n ? x[k] / 32768.f : 0.f) * s_fen[i]; im[i] = 0; }
        fft(re, im, NFFT);
        float e = 0;
        for (int m = 0; m < NMEL; m++) {
            float s = 0;
            for (int k = 0; k <= NFFT / 2; k++) if (s_mel[m][k] != 0.f) s += (re[k] * re[k] + im[k] * im[k]) * s_mel[m][k];
            float v = logf(s + 1e-6f);
            lm[t * NMEL + m] = v; e += v;
            if (v < lmin) lmin = v;
        }
        if (e / NMEL > emax) emax = e / NMEL;
    }
    int d = 0;
    for (int t = 0; t < nt; t++) {
        float e = 0; for (int m = 0; m < NMEL; m++) e += lm[t * NMEL + m];
        if (e / NMEL > emax - 8.f) { d = t - 8 < 0 ? 0 : t - 8; break; }
    }
    float moy[NMEL] = {0};
    for (int t = 0; t < T; t++) for (int m = 0; m < NMEL; m++) {
        float v = d + t < nt ? lm[(d + t) * NMEL + m] : lmin;
        out[t * NMEL + m] = v; moy[m] += v;
    }
    for (int m = 0; m < NMEL; m++) moy[m] /= T;
    for (int t = 0; t < T; t++) for (int m = 0; m < NMEL; m++) out[t * NMEL + m] -= moy[m];
    heap_caps_free(lm);
    return nt;
}

/* Réseau : 4 convolutions 1D (temps), ReLU, puis moyenne et maximum sur le temps, puis une couche pleine. */
static int classe(const float *x, float *conf)
{
    int L = T, cmax = 0;
    for (int l = 0; l < 4; l++) if ((int)s_t.cout[l] > cmax) cmax = (int)s_t.cout[l];
    if (cmax < NMEL) cmax = NMEL;
    float *a = heap_caps_malloc((size_t)T * cmax * sizeof(float), MALLOC_CAP_SPIRAM), *b = heap_caps_malloc((size_t)T * cmax * sizeof(float), MALLOC_CAP_SPIRAM);
    if (!a || !b) { heap_caps_free(a); heap_caps_free(b); return -1; }
    memcpy(a, x, (size_t)T * NMEL * sizeof(float));   /* disposition [temps][canal] */
    for (int l = 0; l < 4; l++) {
        int ci = s_t.cin[l], co = s_t.cout[l], k = s_t.k[l], st = s_t.s[l], p = k / 2, Lo = (L + st - 1) / st;
        const float *W = s_cw[l], *B = s_cb[l];
        for (int t = 0; t < Lo; t++) for (int o = 0; o < co; o++) {
            float s = B[o];
            const float *w = W + (size_t)o * ci * k;
            for (int j = 0; j < k; j++) {
                int u = t * st + j - p;
                if (u < 0 || u >= L) continue;
                const float *in = a + (size_t)u * ci;
                for (int c = 0; c < ci; c++) s += w[c * k + j] * in[c];
            }
            b[(size_t)t * co + o] = s > 0 ? s : 0;
        }
        float *tmp = a; a = b; b = tmp; L = Lo;
    }
    int c3 = s_t.cout[3];
    float pool[2 * 128];
    for (int c = 0; c < c3 && c < 128; c++) {
        float m = 0, M = -1e30f;
        for (int t = 0; t < L; t++) { float v = a[(size_t)t * c3 + c]; m += v; if (v > M) M = v; }
        pool[c] = m / L; pool[c3 + c] = M;
    }
    float z[64], zmax = -1e30f, sum = 0; int best = 0;
    int nc = s_t.classes < 64 ? (int)s_t.classes : 64;
    for (int o = 0; o < nc; o++) {
        float s = s_fb[o];
        for (int i = 0; i < 2 * c3; i++) s += s_fw[(size_t)o * 2 * c3 + i] * pool[i];
        z[o] = s; if (s > zmax) { zmax = s; best = o; }
    }
    for (int o = 0; o < nc; o++) sum += expf(z[o] - zmax);
    *conf = 1.f / sum;
    heap_caps_free(a); heap_caps_free(b);
    return best;
}

static int reconnait(const int16_t *pcm, size_t n, float *conf)
{
    float *x = heap_caps_malloc(T * NMEL * sizeof(float), MALLOC_CAP_SPIRAM);
    if (!x) return -1;
    int64_t t0 = esp_timer_get_time();
    int r = caracteristiques(pcm, n, x) < 0 ? -1 : 0;
    int64_t t1 = esp_timer_get_time();
    if (!r) r = classe(x, conf);
    s_d.ms_car = (t1 - t0) / 1000; s_d.ms_res = (esp_timer_get_time() - t1) / 1000;
    heap_caps_free(x);
    return r;
}

/* ---- Écoute par enrôlement (24/12) ------------------------------------------------------------------------------
 * Mesure du 24/12 (outils/voix, synthèses Piper) : le réseau appris sur ~20 voix ne reconnaît que 7 à 13 % des demandes
 * d'une voix qu'il n'a jamais entendue (100 % sur ses voix d'apprentissage) : il apprend les voix, pas les mots. Par
 * enrôlement (la même voix redit chaque demande, comparaison DTW), 22/22 et 16/16 sur la 3e répétition propre, 45 à
 * 62 % très abîmée (bruit 3-35 dB, écho, +-12 % de hauteur). Donc : tu dis chaque demande 2 ou 3 fois, la carte
 * compare. Caractéristiques comme outils/voix/dtw.py : parole rognée (-35 dB), log-mel 40 moins sa moyenne, bandes
 * par paires (20), une trame sur deux (32 ms), 80 trames au plus. Gabarits dans « modeles », à 15 Mo (le pack
 * s'arrête avant). */
#define DB 20
#define DTMAX 80
#define GMAX 5      /* par demande : les 2 premiers (dits à l'apprentissage) restent, les suivants (Muse) tournent */
#define GARDES 2
#define SEUIL_MIN 6.f
#define SEUIL_MAX 10.5f   /* une phrase quelconque commence vers 10,9 (mesures du 24/12) */
/* 24/12 : tes demandes à toi, en plus des EC_N fixes : NX phrases que tu choisis (« quand je dis ..., réponds ... »),
 * numéros EC_N + 1 + k (EC_N reste « autre »). Gardées en NVS bleu/dem_x ; leurs gabarits avec les autres. */
#define NX 32
#define CL (EC_N + 1 + NX)
#define GAB_N ((EC_N + NX) * GMAX)
#define GAB_OFF 0xF00000u
#define GAB_TAILLE 0x80000u   /* 0xF00000-0xF80000 ; l'état vivant suit (avatar/vivant.h) ; même format, les gabarits d'avant sont relus */
typedef struct { uint8_t c, n; int8_t q[DTMAX][DB]; } gab_t;   /* q = valeur / 0,25 */
typedef struct { char magic[4]; uint32_t version, ng, crc; uint32_t rsv[4]; } gab_tete_t;
static gab_t *s_g;               /* s_cap gabarits en PSRAM (au plus GAB_N) : grandit par 16, pour ne pas prendre 432 Kio d'avance */
static unsigned s_cap;
static unsigned s_ng;
static float s_seuil_dtw = 9.f;  /* 1,6 x l'écart médian entre deux répétitions (PC : 5,6 et 6,1 ; phrase quelconque >= 10,9) */
static bool s_g_charge;
static int s_app_c = -1, s_app_guide = -1, s_app_rep;   /* enrôlement armé : demande, parcours guidé, répétition */
static struct { float d1, d2; unsigned ms; int c; } s_dd = {.c = -1};
typedef struct { char dit[48], rep[128]; } dem_x_t;
static dem_x_t *s_x;             /* NX demandes à toi, en PSRAM ; dit[0] == 0 : place libre */
static bool s_x_charge;
static void x_charge(void)
{
    if (s_x_charge) return;
    s_x_charge = true;
    if (!(s_x = heap_caps_calloc(NX, sizeof(dem_x_t), MALLOC_CAP_SPIRAM))) return;
    nvs_handle_t h; size_t n = NX * sizeof(dem_x_t);
    if (nvs_open("bleu", NVS_READONLY, &h) == ESP_OK) { if (nvs_get_blob(h, "dem_x", s_x, &n) != ESP_OK) memset(s_x, 0, NX * sizeof(dem_x_t)); nvs_close(h); }
}
static bool x_sauve(void)
{
    nvs_handle_t h; bool ok = false;
    if (s_x && nvs_open("bleu", NVS_READWRITE, &h) == ESP_OK) { ok = nvs_set_blob(h, "dem_x", s_x, NX * sizeof(dem_x_t)) == ESP_OK && nvs_commit(h) == ESP_OK; nvs_close(h); }
    return ok;
}
static bool est_x(int c) { return c > EC_N && c < CL && s_x && s_x[c - EC_N - 1].dit[0]; }
bool bleu_demande_nouvelle(const char *dit, const char *rep, int *ko);
bool bleu_demande_oublie(int k);
static const char *nom_c(int c) { return c >= 0 && c <= EC_N ? ec_nom[c] : est_x(c) ? s_x[c - EC_N - 1].dit : "-"; }

static void mel_init(void)
{
    static bool fait;
    if (fait) return;
    fait = true;
    float m0 = hz2mel(FMIN), m1 = hz2mel(FMAX), f[NMEL + 2];
    for (int i = 0; i < NMEL + 2; i++) f[i] = mel2hz(m0 + (m1 - m0) * i / (NMEL + 1)) * NFFT / SR;
    for (int i = 0; i < NMEL; i++) for (int k = 0; k <= NFFT / 2; k++) {
        float a = f[i], c = f[i + 1], b = f[i + 2], w = 0;
        if (a < k && k < c) w = (k - a) / (c - a); else if (c <= k && k < b) w = (b - k) / (b - c);
        s_mel[i][k] = w;
    }
    for (int n = 0; n < NFFT; n++) s_fen[n] = .5f - .5f * cosf(2.f * (float)M_PI * n / NFFT);
}
/* Caractéristiques DTW : rend le nombre de trames (0 si rien). */
static int car_dtw(const int16_t *x0, size_t n0, float out[DTMAX][DB])
{
    mel_init();
    size_t nf = n0 / 320; if (!nf) return 0;
    float emax = -1e9f; int a0 = -1, a1 = -1;
    float *e = heap_caps_malloc(nf * sizeof(float), MALLOC_CAP_SPIRAM); if (!e) return 0;
    for (size_t i = 0; i < nf; i++) {
        double s = 0; for (int k = 0; k < 320; k++) { double v = x0[i * 320 + k]; s += v * v; }
        e[i] = 10.f * log10f((float)(s / 320) + 1.f); if (e[i] > emax) emax = e[i];
    }
    for (size_t i = 0; i < nf; i++) if (e[i] > emax - 35.f) { if (a0 < 0) a0 = (int)i; a1 = (int)i; }
    heap_caps_free(e);
    if (a0 < 0) return 0;
    size_t d = (size_t)a0 * 320 > 800 ? (size_t)a0 * 320 - 800 : 0, f = (size_t)(a1 + 1) * 320 + 800;
    if (f > n0) f = n0;
    const int16_t *x = x0 + d; size_t n = f - d;
    int nt = n < NFFT ? 1 : 1 + (int)((n - NFFT) / HOP);
    float *lm = heap_caps_malloc((size_t)nt * NMEL * sizeof(float), MALLOC_CAP_SPIRAM);
    static float re[NFFT], im[NFFT];
    if (!lm) return 0;
    float moy[NMEL] = {0};
    for (int t = 0; t < nt; t++) {
        for (int i = 0; i < NFFT; i++) { size_t k = (size_t)t * HOP + i; re[i] = (k < n ? x[k] / 32768.f : 0.f) * s_fen[i]; im[i] = 0; }
        fft(re, im, NFFT);
        for (int m = 0; m < NMEL; m++) {
            float s = 0;
            for (int k = 0; k <= NFFT / 2; k++) if (s_mel[m][k] != 0.f) s += (re[k] * re[k] + im[k] * im[k]) * s_mel[m][k];
            lm[t * NMEL + m] = logf(s + 1e-6f); moy[m] += lm[t * NMEL + m];
        }
    }
    for (int m = 0; m < NMEL; m++) moy[m] /= nt;
    int no = 0;
    for (int t = 0; t < nt && no < DTMAX; t += 2, no++)
        for (int b = 0; b < DB; b++) out[no][b] = (lm[t * NMEL + 2 * b] - moy[2 * b]) + (lm[t * NMEL + 2 * b + 1] - moy[2 * b + 1]);
    heap_caps_free(lm);
    return no;
}
/* DTW, bande de +-1/3 (comme dtw.py), coût moyen par pas. */
static float dtw(const float a[DTMAX][DB], int n, const gab_t *g)
{
    int m = g->n; if (n < 1 || m < 1) return 1e9f;
    static float A0[DTMAX + 1], A1[DTMAX + 1];
    float *P = A0, *C = A1;
    for (int j = 0; j <= m; j++) P[j] = INFINITY;
    P[0] = 0;
    for (int i = 1; i <= n; i++) {
        for (int j = 0; j <= m; j++) C[j] = INFINITY;
        int lo = i * m / n - m / 3, hi = i * m / n + m / 3;
        if (lo < 1) lo = 1;
        if (hi > m) hi = m;
        for (int j = lo; j <= hi; j++) {
            float s = 0;
            for (int b = 0; b < DB; b++) { float v = a[i - 1][b] - g->q[j - 1][b] * .25f; s += v * v; }
            float best = P[j]; if (C[j - 1] < best) best = C[j - 1]; if (P[j - 1] < best) best = P[j - 1];
            C[j] = sqrtf(s) + best;
        }
        float *t = P; P = C; C = t;
    }
    return P[m] / (n + m);
}
/* Seuil : 1,6 x la distance médiane d'un gabarit à son plus proche voisin de la même demande. Le plus proche, et non
 * toutes les paires : Muse apporte d'autres formulations (« bonjour », « salut »), éloignées sans être mal dites. */
static void gab_seuil(void)
{
    static float v[GAB_N]; int nv = 0;
    static float f[DTMAX][DB];
    for (unsigned i = 0; i < s_ng; i++) {
        float m = 1e9f; bool charge_f = false;
        for (unsigned j = 0; j < s_ng; j++) if (i != j && s_g[i].c == s_g[j].c) {
            if (!charge_f) for (int t = 0; t < s_g[i].n; t++) for (int b = 0; b < DB; b++) f[t][b] = s_g[i].q[t][b] * .25f;
            charge_f = true;
            float d = dtw(f, s_g[i].n, &s_g[j]); if (d < m) m = d;
        }
        if (m < 1e8f) v[nv++] = m;
    }
    if (nv < 2) { s_seuil_dtw = 9.f; return; }
    for (int i = 0; i < nv; i++) for (int j = i + 1; j < nv; j++) if (v[j] < v[i]) { float t = v[i]; v[i] = v[j]; v[j] = t; }
    s_seuil_dtw = 1.6f * v[nv / 2];
    if (s_seuil_dtw > SEUIL_MAX) s_seuil_dtw = SEUIL_MAX;
    if (s_seuil_dtw < SEUIL_MIN) s_seuil_dtw = SEUIL_MIN;
}
static const esp_partition_t *gab_part(void) { return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x50, "modeles"); }
static void gab_charge(void)
{
    if (s_g_charge) return;
    s_g_charge = true;
    x_charge();
    const esp_partition_t *p = gab_part();
    gab_tete_t h0 = {0};
    if (p) (void)esp_partition_read(p, GAB_OFF, &h0, sizeof h0);
    s_cap = (!memcmp(h0.magic, "GABA", 4) && h0.ng <= GAB_N ? h0.ng : 0) + 16; if (s_cap > GAB_N) s_cap = GAB_N;
    s_g = heap_caps_calloc(s_cap, sizeof(gab_t), MALLOC_CAP_SPIRAM);
    if (!s_g || !p || p->size < GAB_OFF + GAB_TAILLE) return;
    gab_tete_t h;
    if (esp_partition_read(p, GAB_OFF, &h, sizeof h) != ESP_OK || memcmp(h.magic, "GABA", 4) || h.version != 1 || h.ng > GAB_N) return;
    if (esp_partition_read(p, GAB_OFF + sizeof h, s_g, h.ng * sizeof(gab_t)) != ESP_OK) return;
    if (esp_rom_crc32_le(0, (const uint8_t *)s_g, h.ng * sizeof(gab_t)) != h.crc) { ESP_LOGW(TAG, "gabarits : crc faux, ignorés"); memset(s_g, 0, s_cap * sizeof(gab_t)); return; }
    s_ng = h.ng; gab_seuil();
    ESP_LOGI(TAG, "gabarits d'écoute : %u (seuil %.2f)", s_ng, s_seuil_dtw);
}
static bool gab_sauve(void)
{
    const esp_partition_t *p = gab_part();
    if (!p || p->size < GAB_OFF + GAB_TAILLE) return false;
    gab_tete_t h = {.magic = {'G', 'A', 'B', 'A'}, .version = 1, .ng = s_ng, .crc = esp_rom_crc32_le(0, (const uint8_t *)s_g, s_ng * sizeof(gab_t))};
    size_t eff = (sizeof h + s_ng * sizeof(gab_t) + 4095) & ~(size_t)4095;   /* seulement ce qui sera écrit */
    if (eff > GAB_TAILLE || esp_partition_erase_range(p, GAB_OFF, eff) != ESP_OK) return false;
    if (esp_partition_write(p, GAB_OFF, &h, sizeof h) != ESP_OK) return false;
    return !s_ng || esp_partition_write(p, GAB_OFF + sizeof h, s_g, s_ng * sizeof(gab_t)) == ESP_OK;
}
static void gab_ajoute(int c, const float f[DTMAX][DB], int n)
{
    int deja = 0, vieux = -1;
    for (unsigned i = 0; i < s_ng; i++) if (s_g[i].c == c) { if (deja == GARDES) vieux = (int)i; deja++; }
    gab_t *g;
    if (deja >= GMAX) { memmove(&s_g[vieux], &s_g[vieux + 1], (s_ng - vieux - 1) * sizeof(gab_t)); s_ng--; }
    if (s_ng >= s_cap) {
        unsigned nc = s_cap + 16 > GAB_N ? GAB_N : s_cap + 16; gab_t *q = nc > s_cap ? heap_caps_realloc(s_g, nc * sizeof(gab_t), MALLOC_CAP_SPIRAM) : NULL;
        if (!q) { ESP_LOGW(TAG, "gabarits : plus de place (%u)", s_ng); return; }
        s_g = q; s_cap = nc;
    }
    g = &s_g[s_ng++]; g->c = (uint8_t)c; g->n = (uint8_t)n;
    for (int t = 0; t < n; t++) for (int b = 0; b < DB; b++) { float q = roundf(f[t][b] * 4.f); g->q[t][b] = (int8_t)(q > 127 ? 127 : q < -127 ? -127 : q); }
    gab_seuil();
}
static int reconnait_dtw(const int16_t *pcm, size_t n, float *d1o)
{
    static float f[DTMAX][DB];
    int64_t t0 = esp_timer_get_time();
    int nt = car_dtw(pcm, n, f);
    float best[CL]; for (int c = 0; c < CL; c++) best[c] = 1e9f;
    for (unsigned i = 0; nt > 0 && i < s_ng; i++) { if (s_g[i].c >= CL || (s_g[i].c > EC_N && !est_x(s_g[i].c))) continue; float d = dtw(f, nt, &s_g[i]); if (d < best[s_g[i].c]) best[s_g[i].c] = d; }
    int c1 = -1; float d1 = 1e9f, d2 = 1e9f;
    for (int c = 0; c < CL; c++) { if (best[c] < d1) { d2 = d1; d1 = best[c]; c1 = c; } else if (best[c] < d2) d2 = best[c]; }
    s_dd.d1 = d1; s_dd.d2 = d2; s_dd.ms = (esp_timer_get_time() - t0) / 1000; s_dd.c = c1; *d1o = d1;
    if (c1 < 0 || d1 > s_seuil_dtw || (d2 < 1e8f && d2 / d1 < 1.05f)) return -1;
    return c1;
}
static int forme_de(int c) { for (int i = 0; i < EC_NF; i++) if (ec_formes[i].c == c) return i; return -1; }
static int64_t s_app_vu;   /* dernier signe de vie de l'apprentissage */
/* La phrase attend son tour : bleu_dire_reg refuse sans rien dire si la carte parle encore. */
static bool dire_reg(unsigned reg, const char *t)
{
    for (int i = 0; i < 200 && bleu_voix_occupee(); i++) vTaskDelay(pdMS_TO_TICKS(10));
    bool ok = bleu_dire_reg(reg, t);
    if (!ok) ESP_LOGW(TAG, "phrase refusée : %s", t);
    return ok;
}
static unsigned appris_de(int c) { unsigned m = 0; for (unsigned i = 0; i < s_ng; i++) m += s_g[i].c == c; return m; }
/* Ces phrases sont pré-enregistrées (outils/voix/fabrique_voix.py) : les changer ici, c'est les refaire là-bas. */
static void guide_annonce(void)
{
    static char t[240];
    int i = forme_de(s_app_c);
    const char *f = i >= 0 ? ec_formes[i].t : nom_c(s_app_c);
    s_app_vu = esp_timer_get_time();
    if (s_app_rep) snprintf(t, sizeof t, "Encore une fois : %s.", f);
    else snprintf(t, sizeof t, "Appuie, et dis : %s.", f);
    muse_state_poke();
    ESP_LOGI(TAG, "a dire (%d/%d, fois %d) : %s", s_app_c + 1, s_app_c > EC_N ? CL : EC_N, s_app_rep + 1, f);
    muse_state_set_caption("%d/%d Appuie et dis : %s", s_app_c + 1, s_app_c > EC_N ? CL : EC_N, f);   /* à l'écran aussi, si l'annonce est coupée */
    (void)dire_reg(1, t);
}
/* muse_voice.c : même avec Muse, cet appui est pour moi. Abandonné 3 min, l'apprentissage rend la touche. */
bool bleu_ecoute_force(void)
{
    if (s_app_c >= 0 && esp_timer_get_time() - s_app_vu > 180000000LL) {
        s_app_c = s_app_guide = -1; s_app_rep = 0;
        ESP_LOGI(TAG, "apprentissage abandonné (3 min sans appui) ; >ecoute.apprends le reprend");
    }
    return s_app_c >= 0;
}
void bleu_ecoute_depart(void) { gab_charge(); (void)charge(); }
static int suivant_a_apprendre(int c) { while (c < EC_N && appris_de(c) >= 2) c++; return c; }
bool bleu_ecoute_prete(void)
{
    if (!bleu_voix_active()) return false;
    gab_charge();
    return s_app_c >= 0 || s_ng > 0 || charge();
}
static bool enrole(const int16_t *pcm, size_t n)
{
    static float f[DTMAX][DB];
    int nt = car_dtw(pcm, n, f);
    s_app_vu = esp_timer_get_time();
    if (nt < 6) {
        int i = forme_de(s_app_c);
        ESP_LOGI(TAG, "rien entendu pour %s (%d trames)", nom_c(s_app_c), nt);
        muse_state_set_caption("Rien entendu. Redis : %s", i >= 0 ? ec_formes[i].t : nom_c(s_app_c));
        (void)dire_reg(1, "Je n'ai rien entendu. Recommence, plus près."); return true;
    }
    gab_ajoute(s_app_c, f, nt);
    bool ok = gab_sauve();
    ESP_LOGI(TAG, "appris : %s, %d trames, %u gabarits, seuil %.2f, %s", nom_c(s_app_c), nt, s_ng, s_seuil_dtw, ok ? "gardé en flash" : "flash refusée");
    if (s_app_guide >= 0) {
        if (++s_app_rep < 2) { guide_annonce(); return true; }
        s_app_rep = 0;
        s_app_c = suivant_a_apprendre(s_app_c + 1);
        if (s_app_c >= EC_N) {
            s_app_c = s_app_guide = -1;
            (void)dire_reg(1, "C'est fini, j'ai tout appris. Tu peux me parler.");
            return true;
        }
        guide_annonce(); return true;
    }
    if (s_app_c > EC_N && ++s_app_rep < 2) { guide_annonce(); return true; }   /* une demande à toi : deux fois */
    s_app_c = -1; s_app_rep = 0;
    (void)dire_reg(1, "C'est noté.");
    return true;
}

extern void bleu_mesure_de(int kind, char *o, size_t n);   /* bleu.c : une mesure réelle, en mots */
extern int bleu_registre(void);                             /* bleu.c : 1 le Bleu, 2 Spykorbe */
extern void bleu_registre_regle(int reg);
extern const char *bleu_phrase_libre(unsigned reg);         /* bleu.c : une phrase du répertoire */
extern void bleu_muse_par(const char *qui);

#include "bleu_culture.h"
static bool s_relais, s_laisse;   /* Muse peut prendre la suite ; la carte n'est pas sûre et la lui laisse */
#define MARGE_SURE 1.10f   /* voix réelle, 24/12 : 25 justes, 2 fausses, 17 laissées à Muse sur 44 (sans marge : 30, 9, 5) */
static void comprendre(const int16_t *pcm, size_t n)
{
    if (s_app_c >= 0) { (void)enrole(pcm, n); return; }
    if (!n) { ESP_LOGI(TAG, "rien entendu"); muse_state_set_hint("Je n'ai rien entendu"); return; }
    float conf = 0, seuil = s_t.seuil;
    int c;
    if (s_ng) { float d1; c = reconnait_dtw(pcm, n, &d1); conf = c >= 0 ? 1.f : 0.f; seuil = .5f; s_d.ms_car = s_dd.ms; s_d.ms_res = 0; }
    else if (charge()) c = reconnait(pcm, n, &conf);
    else return;
    s_d.n++; s_d.dernier = c; s_d.conf = conf; s_d.ech = n;
    int reg = bleu_registre(); if (reg != 2) reg = 1;
    static char t[300], m[120];
    const char *dire;
    if (s_ng && est_x(c) && !(s_relais && s_dd.d2 < 1e8f && s_dd.d2 < MARGE_SURE * s_dd.d1)) {   /* une demande à toi */
        s_d.compris++;
        ESP_LOGI(TAG, "entendu %u ms : la tienne « %s » (DTW %.2f / 2e %.2f, seuil %.2f) -> « %s »", (unsigned)(n / 16), nom_c(c), s_dd.d1, s_dd.d2, s_seuil_dtw, s_x[c - EC_N - 1].rep);
        vTaskDelay(pdMS_TO_TICKS(150)); (void)dire_reg((unsigned)reg, s_x[c - EC_N - 1].rep); return;
    }
    bool ok = c >= 0 && c < EC_N && conf >= seuil;
    if (s_relais && (!ok || (s_ng && s_dd.d2 < 1e8f && s_dd.d2 < MARGE_SURE * s_dd.d1))) {
        s_laisse = true;
        ESP_LOGI(TAG, "pas sûr (plus proche %s, %.2f / %.2f, seuil %.2f) : à Muse", nom_c(s_dd.c), s_dd.d1, s_dd.d2, s_seuil_dtw);
        return;
    }
    if (!ok) dire = ec_pas_compris[reg - 1][esp_random() & 1];
    else {
        s_d.compris++;
        if (!strcmp(ec_nom[c], "mode_bleu")) { bleu_registre_regle(1); reg = 1; }
        else if (!strcmp(ec_nom[c], "mode_soutenu")) { bleu_registre_regle(2); reg = 2; }
        else if (!strcmp(ec_nom[c], "muse_on")) { bleu_muse_par("écoute locale"); bleu_muse_change(true); }
        else if (!strcmp(ec_nom[c], "muse_off")) { bleu_muse_par("écoute locale"); bleu_muse_change(false); }
        const char *v0 = ec_rep[c][reg - 1][0], *v1 = ec_rep[c][reg - 1][1];
        dire = v1 && (esp_random() & 1) ? v1 : v0;
        bool parle = !strcmp(ec_nom[c], "parle"), blague = !strcmp(ec_nom[c], "blague") && (esp_random() & 1);
        bleu_ref_t r;
        if ((parle || blague) && bleu_culture((unsigned)reg, blague ? 0 : -1, -1, NULL, true, t, sizeof t, &r)) dire = t;
        if (ec_mesure[c] && strstr(dire, "%s")) { bleu_mesure_de(ec_mesure[c], m, sizeof m); snprintf(t, sizeof t, dire, m); dire = t; }
    }
    ESP_LOGI(TAG, "entendu %u ms : %s (DTW %.2f / 2e %.2f, seuil %.2f, plus proche %s), %u ms de calcul -> « %s »", (unsigned)(n / 16),
             c >= 0 && c <= EC_N ? ec_nom[c] : "?", s_dd.d1, s_dd.d2, s_seuil_dtw, nom_c(s_dd.c), s_d.ms_car + s_d.ms_res, dire);
    if (!strcmp(c >= 0 && c < EC_N ? ec_nom[c] : "", "tais_toi") && ok) bleu_taire();
    vTaskDelay(pdMS_TO_TICKS(150));
    (void)dire_reg((unsigned)reg, dire);
}
/* Muse + voix locale, rien d'appris encore : l'appui court fait parler le Bleu. */
void bleu_duo_parle(void)
{
    int reg = bleu_registre(); if (reg != 2) reg = 1;
    (void)dire_reg((unsigned)reg, bleu_phrase_libre((unsigned)reg));
}
/* La tâche voix de Muse a sa pile en PSRAM et ne doit jamais écrire la flash : gabarits et réglages passent par une
 * tâche à pile interne, attendue ici (le son appartient à l'appelant). */
static struct { const int16_t *pcm; size_t n; SemaphoreHandle_t fini; } s_c;
static int16_t *s_inj; static unsigned s_inj_n;   /* >ecoute.injecte : remplace le micro au prochain appui */
static void comprendre_tache(void *a)
{
    (void)a;
    int64_t t0 = esp_timer_get_time();
    s_laisse = false;
    if (s_inj) { comprendre(s_inj, s_inj_n); heap_caps_free(s_inj); s_inj = NULL; }
    else comprendre(s_c.pcm, s_c.n);
    ESP_LOGI(TAG, "compris en %u ms, pile libre %u", (unsigned)((esp_timer_get_time() - t0) / 1000), (unsigned)uxTaskGetStackHighWaterMark(NULL));
    xSemaphoreGive(s_c.fini);
    vTaskDelete(NULL);
}
/* Muse professeur : elle a transcrit la note que la carte a encore en mémoire. Si la phrase est, mot pour mot, une des
 * formulations d'une demande connue, ce son devient un exemple de plus. Tout le reste est ignoré : ni son ni texte gardé. */
static char s_prof[96];
static struct { unsigned vus, appris; } s_pr;
static volatile bool s_prof_on = true;   /* mode prof (page Mesures, >prof=on|off), gardé en NVS bleu/prof */
static void ph_ajoute(const char *t);
static void simple(const char *t, char *o, size_t cap)   /* minuscules sans accent ni ponctuation, un espace entre les mots */
{
    size_t k = 0;
    for (const uint8_t *p = (const uint8_t *)t; *p && k + 1 < cap; p++) {
        char c = ' ';
        if (*p == 0xC3 && p[1]) {
            uint8_t u = *++p | 0x20;   /* majuscule accentuée -> minuscule */
            c = u >= 0xA0 && u <= 0xA5 ? 'a' : u == 0xA7 ? 'c' : u >= 0xA8 && u <= 0xAB ? 'e' : u >= 0xAC && u <= 0xAF ? 'i' : u >= 0xB2 && u <= 0xB6 ? 'o' : u >= 0xB9 && u <= 0xBC ? 'u' : ' ';
        } else if (*p >= 0x80) { while ((p[1] & 0xC0) == 0x80) p++; }
        else if (*p >= 'A' && *p <= 'Z') c = (char)(*p + 32);
        else if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) c = (char)*p;
        if (c == ' ' && (!k || o[k - 1] == ' ')) continue;
        o[k++] = c;
    }
    while (k && o[k - 1] == ' ') k--;
    o[k] = 0;
}
/* 24/12 — Appeler par le nom, en discutant : « Muse… », « le Bleu… », « Spykorbe… ». Avec Muse connectée, sa transcription
 * arrive ici : si la phrase commence par le Bleu ou Spykorbe, la carte prend le registre nommé et répond elle-même au reste
 * (demande connue, référence 80-90-2000, ou phrase du répertoire). Le nom entendu va aussi à l'aiguilleur (humeur), à la
 * conscience (événement extérieur) et à bleu.etat, pour Muse. Les poids du JEPA ne changent pas de forme : son état appris
 * en flash resterait illisible. */
static const struct { const char *n; int8_t q; } NOMS[] = {{"le bleu", 1}, {"bleu", 1}, {"spykorbe", 2}, {"spikorbe", 2}, {"spycorbe", 2}, {"spy corbe", 2}, {"spyk orbe", 2},
    {"spike orbe", 2}, {"spik orbe", 2}, {"spi corbe", 2}, {"spykeorbe", 2}, {"muse", 0}};
static atomic_int s_qui = -1; static volatile int64_t s_qui_us;
static char s_prof_reste[96];
/* s : phrase simplifiée. Rend 0 Muse, 1 le Bleu, 2 Spykorbe, -1 personne ; *reste : ce qui suit le nom. Le nom doit venir
 * dans les trois premiers mots. */
static int nomme(const char *s, const char **reste)
{
    const char *p = s;
    for (int mot = 0; mot < 3 && *p; mot++) {
        for (size_t i = 0; i < sizeof NOMS / sizeof *NOMS; i++) {
            size_t l = strlen(NOMS[i].n);
            if (!strncmp(p, NOMS[i].n, l) && (!p[l] || p[l] == ' ')) { *reste = p[l] ? p + l + 1 : p + l; return NOMS[i].q; }
        }
        const char *e = strchr(p, ' '); if (!e) break; p = e + 1;
    }
    return -1;
}
int bleu_interlocuteur(int *age_s) { int q = atomic_load(&s_qui); if (age_s) *age_s = q < 0 ? -1 : (int)((esp_timer_get_time() - s_qui_us) / 1000000); return q; }
/* La demande connue la plus proche du texte, par les mots en commun (Jaccard ≥ 0,5), ou -1. */
static int demande_texte(const char *s)
{
    {   /* 25/12 : SENS (n-grammes hachés + projection, 8,9 Ko) d'abord ; en cas de doute (inconnu/sous seuil) -> mots (Jaccard) */
        extern int sens_classe(const char *, float *) __attribute__((weak));
        static const int vers_ec[12] = {12, 3, 7, 1, 17, 11, 13, 14, 5, 0, 9, 4};   /* SENS_NOMS (ordre alphabetique) -> ec_nom */   /* ordre SENS_NOMS -> ec_nom */
        if (sens_classe) { float p = 0; int c = sens_classe(s, &p); if (c >= 0 && c < 12) return vers_ec[c]; }
    }
    static char f[96]; int best = -1; float bs = .5f;
    for (int i = 0; i < EC_NF; i++) {
        if (ec_formes[i].c >= EC_N) continue;
        simple(ec_formes[i].t, f, sizeof f);
        int na = 0, nb = 0, co = 0;
        for (const char *a = s; *a; ) { const char *ae = strchr(a, ' '); size_t la = ae ? (size_t)(ae - a) : strlen(a); na++;
            for (const char *b = f; *b; ) { const char *be = strchr(b, ' '); size_t lb = be ? (size_t)(be - b) : strlen(b);
                if (la == lb && !strncmp(a, b, la)) { co++; break; } b = be ? be + 1 : b + lb; }
            a = ae ? ae + 1 : a + la; }
        for (const char *b = f; *b; ) { const char *be = strchr(b, ' '); nb++; b = be ? be + 1 : b + strlen(b); }
        float j = na + nb - co ? (float)co / (na + nb - co) : 0;
        if (j > bs || (j == bs && best < 0)) { bs = j; best = ec_formes[i].c; }
    }
    return best;
}
static struct { char reste[96]; int q; } s_appel;
static void appel_tache(void *a)   /* pile interne : le registre s'écrit en NVS */
{
    (void)a;
    static char t[300], m[120];
    int reg = s_appel.q, c = s_appel.reste[0] ? demande_texte(s_appel.reste) : -1;
    const char *dire = NULL, *s = s_appel.reste;
    bleu_registre_regle(reg);
    int genre = strstr(s, "musique") || strstr(s, "chanson") || strstr(s, "chante") ? 1 : strstr(s, "comique") || strstr(s, "humour") || strstr(s, "film") || strstr(s, "sketch") ? 0 : -1;
    int dec = strstr(s, "80") || strstr(s, "quatre vingt ") ? 80 : strstr(s, "90") || strstr(s, "quatre vingt dix") ? 90 : strstr(s, "2000") || strstr(s, "deux mille") ? 0 : -1;
    bleu_ref_t r;
    if ((genre >= 0 || dec >= 0 || strstr(s, "reference") || strstr(s, "annees")) && bleu_culture((unsigned)reg, genre, dec, NULL, true, t, sizeof t, &r)) dire = t;
    else if (c >= 0) {
        if (!strcmp(ec_nom[c], "muse_off")) { bleu_muse_par("appel par le nom"); bleu_muse_change(false); }
        const char *v0 = ec_rep[c][reg - 1][0], *v1 = ec_rep[c][reg - 1][1];
        dire = v1 && (esp_random() & 1) ? v1 : v0;
        if ((!strcmp(ec_nom[c], "parle") || !strcmp(ec_nom[c], "blague")) && bleu_culture((unsigned)reg, !strcmp(ec_nom[c], "blague") ? 0 : -1, -1, NULL, true, t, sizeof t, &r)) dire = t;
        else if (ec_mesure[c] && strstr(dire, "%s")) { bleu_mesure_de(ec_mesure[c], m, sizeof m); snprintf(t, sizeof t, dire, m); dire = t; }
    } else dire = s[0] ? bleu_phrase_libre((unsigned)reg) : reg == 2 ? "Oui ? Je vous écoute." : "Ouais ? Je t'écoute.";
    ESP_LOGI(TAG, "appelé par le nom : %s, reste « %s » -> %s -> « %s »", reg == 2 ? "Spykorbe" : "le Bleu", s, c >= 0 ? ec_nom[c] : "-", dire);
    if (c >= 0 && !strcmp(ec_nom[c], "tais_toi")) bleu_taire();
    else (void)dire_reg((unsigned)reg, dire);
    vTaskDelete(NULL);
}
/* Rend vrai si la phrase nommait le Bleu ou Spykorbe (la carte répond). Appelable de n'importe quelle tâche. */
bool bleu_appel_texte(const char *simplifie)
{
    const char *reste = "";
    int q = nomme(simplifie, &reste);
    if (q < 0) return false;
    atomic_store(&s_qui, q); s_qui_us = esp_timer_get_time();
    extern void conscience_external(void); conscience_external();
    strlcpy(s_prof_reste, reste, sizeof s_prof_reste);
    if (q == 0) { ESP_LOGI(TAG, "appelé par le nom : Muse"); return false; }
    strlcpy(s_appel.reste, reste, sizeof s_appel.reste); s_appel.q = q;
    return xTaskCreatePinnedToCore(appel_tache, "appel", 6144, NULL, 3, NULL, 0) == pdPASS;
}
void bleu_prof_texte(const char *t) { s_prof_reste[0] = 0; if (t) { ph_ajoute(t); simple(t, s_prof, sizeof s_prof); (void)bleu_appel_texte(s_prof); } else s_prof[0] = 0; }
static int s_prof_c;
static void prof_tache(void *a)
{
    (void)a;
    static float f[DTMAX][DB];
    int nt = car_dtw(s_c.pcm, s_c.n, f);
    if (nt < 6) ESP_LOGI(TAG, "Muse professeur : %s, son trop court", nom_c(s_prof_c));
    else {
        gab_ajoute(s_prof_c, f, nt);
        bool ok = gab_sauve(); s_pr.appris++;
        ESP_LOGI(TAG, "Muse professeur : appris %s (%d trames, %u exemples, %u en tout, seuil %.2f, %s)", nom_c(s_prof_c), nt,
                 appris_de(s_prof_c), s_ng, s_seuil_dtw, ok ? "gardé en flash" : "flash refusée");
        char h[64]; snprintf(h, sizeof h, "Appris avec Muse : %s", forme_de(s_prof_c) >= 0 ? ec_formes[forme_de(s_prof_c)].t : nom_c(s_prof_c));
        muse_state_set_hint(h);
    }
    xSemaphoreGive(s_c.fini);
    vTaskDelete(NULL);
}
void bleu_prof(const int16_t *pcm, size_t n)
{
    static char x[96];
    if (!pcm || !s_prof[0] || s_essai_ok || !s_prof_on) return;
    s_pr.vus++; s_prof_c = -1;
    for (int i = 0; i < EC_NF && s_prof_c < 0; i++) if (ec_formes[i].c < EC_N) { simple(ec_formes[i].t, x, sizeof x); if (!strcmp(x, s_prof) || (s_prof_reste[0] && !strcmp(x, s_prof_reste))) s_prof_c = ec_formes[i].c; }
    s_prof[0] = 0;
    x_charge();
    for (int k = 0; k < NX && s_prof_c < 0 && s_x; k++) if (s_x[k].dit[0] && (!strcmp(s_x[k].dit, s_prof) || (s_prof_reste[0] && !strcmp(s_x[k].dit, s_prof_reste)))) s_prof_c = EC_N + 1 + k;
    if (s_prof_c < 0 || n > 16000 * 8) { ESP_LOGI(TAG, "Muse professeur : pas une demande connue, rien gardé"); return; }
    if (!s_g || (!s_c.fini && !(s_c.fini = xSemaphoreCreateBinary()))) return;
    s_c.pcm = pcm; s_c.n = n;
    if (xTaskCreatePinnedToCore(prof_tache, "professeur", 6144, NULL, 3, NULL, 0) == pdPASS) xSemaphoreTake(s_c.fini, portMAX_DELAY);
}
void bleu_comprendre(const int16_t *pcm, size_t n)
{
    s_laisse = s_relais;   /* tant que rien n'a répondu */
    if (s_essai_ok) return;   /* l'essai a prêté les gabarits */
    if (!s_c.fini && !(s_c.fini = xSemaphoreCreateBinary())) return;
    s_c.pcm = pcm; s_c.n = n;
    if (xTaskCreatePinnedToCore(comprendre_tache, "comprendre", 6144, NULL, 4, NULL, 0) != pdPASS) { ESP_LOGE(TAG, "tâche refusée"); return; }
    xSemaphoreTake(s_c.fini, portMAX_DELAY);
}

/* Vrai si la carte a répondu ; faux si elle n'est pas sûre : la phrase est alors pour Muse. */
bool bleu_comprendre_sur(const int16_t *pcm, size_t n)
{
    if (!bleu_ecoute_prete()) return false;
    s_relais = true; s_laisse = false;
    bleu_comprendre(pcm, n);
    s_relais = false;
    return !s_laisse;
}
/* >ecoute.essai : enrôlement simulé sur la carte, sans micro ni haut-parleur. PicoTTS dit la première formulation de
 * chaque demande à deux timbres (gabarits en RAM, jamais écrits), puis à un troisième timbre (test), et les phrases
 * quelconques (doivent être refusées). Teste la chaîne C (caractéristiques, DTW, seuil, durée), pas l'acoustique. */
static void essai(void *a)
{
    (void)a;
    static const uint16_t TB[3][2] = {{100, 100}, {112, 92}, {90, 108}};   /* vitesse %, hauteur % */
    gab_t *sauve = s_g; unsigned ng0 = s_ng; float seuil0 = s_seuil_dtw;
    unsigned cap0 = s_cap; s_cap = EC_N * GMAX;
    s_g = heap_caps_calloc(s_cap, sizeof(gab_t), MALLOC_CAP_SPIRAM); s_ng = 0;
    unsigned bon = 0, n = 0, rej = 0, faux = 0, na = 0, ms = 0;
    int64_t t0 = esp_timer_get_time();
    static float f[DTMAX][DB];
    for (int pass = 0; s_g && pass < 3; pass++) {
        for (int i = 0; i < EC_NF; i++) {
            int c = ec_formes[i].c;
            if (pass < 2 ? (c >= EC_N || forme_de(c) != i) : (c < EC_N && forme_de(c) != i)) continue;
            int16_t *pcm = NULL; unsigned k = 0;
            if (!bleu_synth_muet_tb(ec_formes[i].t, TB[pass][0], TB[pass][1], &pcm, &k) || !pcm) { ESP_LOGW(TAG, "essai %d : synthèse refusée", i); continue; }
            if (pass < 2) { int nt = car_dtw(pcm, k, f); if (nt >= 6) gab_ajoute(c, f, nt); }
            else {
                if (pass == 2 && n == 0 && na == 0) printf("@ecoute.essai %u gabarits appris, seuil %.2f\n", s_ng, s_seuil_dtw);
                float d1; int r = reconnait_dtw(pcm, k, &d1); ms += s_dd.ms;
                if (c < EC_N) { n++; bon += r == c; rej += r < 0; }
                else { na++; faux += r >= 0; }
                printf("@ecoute.essai %s -> %s (plus proche %s, %.2f / %.2f, %u ms) %s\n", ec_nom[c], r >= 0 ? ec_nom[r] : "refus",
                       s_dd.c >= 0 ? ec_nom[s_dd.c] : "-", s_dd.d1, s_dd.d2, s_dd.ms, (c < EC_N ? r == c : r < 0) ? "ok" : "FAUX");
            }
            heap_caps_free(pcm);
        }
    }
    printf("@ecoute.essai fini : demandes %u/%u justes (%.1f %%), %u refusées ; phrases quelconques acceptées à tort %u/%u ; %u ms par phrase ; seuil %.2f ; %u s\n",
           bon, n, n ? 100.f * bon / n : 0.f, rej, faux, na, (n + na) ? ms / (n + na) : 0, s_seuil_dtw, (unsigned)((esp_timer_get_time() - t0) / 1000000));
    heap_caps_free(s_g); s_g = sauve; s_ng = ng0; s_cap = cap0; s_seuil_dtw = seuil0;
    s_essai_ok = false;
    vTaskDelete(NULL);
}

/* bleu_outils.c */
void bleu_ecoute_info(char *dem, size_t cap, unsigned *ex, unsigned *entendues, unsigned *comprises, const char **derniere, unsigned *de_muse)
{
    size_t k = 0; dem[0] = 0;
    for (int c = 0; c < CL && k + 24 < cap; c++) { if (c >= EC_N && !est_x(c)) continue; int m = 0; for (unsigned i = 0; i < s_ng; i++) m += s_g[i].c == c; if (m) k += snprintf(dem + k, cap - k, "%s%s:%d", k ? ", " : "", nom_c(c), m); }
    *ex = s_ng; *entendues = s_d.n; *comprises = s_d.compris; *de_muse = s_pr.appris;
    *derniere = s_d.n && s_d.dernier >= 0 ? nom_c(s_d.dernier) : "aucune";
}
bool bleu_ecoute_console(const char *line)
{
    if (!strcmp(line, "ecoute")) {
        bool p = charge();
        gab_charge();
        printf("@ecoute gabarits=%u muse_prof=%u/%u seuil_dtw=%.2f apprentissage=%s reseau=%d n=%u compris=%u dernier=%s dtw=%.2f/%.2f ms=%u son_ms=%u\n",
               s_ng, s_pr.appris, s_pr.vus, s_seuil_dtw, s_app_c >= 0 ? nom_c(s_app_c) : "non", (int)p, s_d.n, s_d.compris,
               nom_c(s_d.dernier), s_dd.d1, s_dd.d2, s_d.ms_car + s_d.ms_res, s_d.ech / 16);
        return true;
    }
    if (!strcmp(line, "ecoute.apprends")) {
        gab_charge();
        int c = suivant_a_apprendre(0); if (c >= EC_N) c = 0;   /* reprend où il en était ; complet : on affine tout */
        s_app_vu = esp_timer_get_time(); s_app_guide = 0; s_app_rep = 0; s_app_c = c;
        bleu_taire();
        printf("@ecoute.apprends guidé : %d demandes, 2 fois chacune (appui bref sur la touche puis parler, ou la garder enfoncée en parlant)\n", EC_N);
        guide_annonce(); return true;
    }
    if (!strncmp(line, "ecoute.apprends=", 16)) {
        gab_charge();
        if (!strcmp(line + 16, "fin")) { s_app_c = s_app_guide = -1; printf("@ecoute.apprends arrêté, %u gabarits\n", s_ng); return true; }
        for (int c = 0; c < EC_N; c++) if (!strcmp(line + 16, ec_nom[c])) {
            s_app_vu = esp_timer_get_time(); s_app_guide = -1; s_app_rep = 0; s_app_c = c;
            printf("@ecoute.apprends %s : appuyer, puis dire la demande\n", ec_nom[c]); bleu_taire(); guide_annonce(); return true;
        }
        printf("@ecoute.apprends demande inconnue\n"); return true;
    }
    if (!strncmp(line, "ecoute.nouvelle=", 16)) {   /* « ce que je dis|ce que tu réponds » : puis deux appuis pour l'apprendre */
        gab_charge(); const char *b = strchr(line + 16, '|'); int k = -1;
        if (!b || b == line + 16 || !b[1]) { printf("@ecoute.nouvelle forme : ecoute.nouvelle=ce que je dis|ce que tu réponds\n"); return true; }
        static char x[96]; char d[96]; size_t l = (size_t)(b - line - 16); if (l >= sizeof d) l = sizeof d - 1;
        memcpy(d, line + 16, l); d[l] = 0; simple(d, x, sizeof x);
        printf("@ecoute.nouvelle %s\n", bleu_demande_nouvelle(x, b + 1, &k) ? "prête : appuie et dis-la, deux fois" : k == -2 ? "pleine (32)" : "refus"); return true;
    }
    if (!strncmp(line, "ecoute.examen=", 14)) {
        extern int bleu_exam_phrase(const char *t, char *o, size_t cap); static char o[300];
        bleu_exam_phrase(line + 14, o, sizeof o); printf("@ecoute.examen %s\n", o); return true;
    }
    if (!strncmp(line, "ecoute.discute=", 15)) {
        extern int bleu_agent_repond(const char *t, char *o, size_t cap, const char **nom); static char o[300]; const char *dn;
        int c = bleu_agent_repond(line + 15, o, sizeof o, &dn); printf("@ecoute.discute %s -> %s\n", c >= 0 ? dn : "aucune", o); return true;
    }
    if (!strcmp(line, "ecoute.miennes")) {
        x_charge(); int n = 0;
        for (int k = 0; k < NX && s_x; k++) if (s_x[k].dit[0]) { printf("@ecoute.mienne %d « %s » -> « %s » (%u gabarits)\n", k, s_x[k].dit, s_x[k].rep, appris_de(EC_N + 1 + k)); n++; }
        printf("@ecoute.miennes %d/%d\n", n, NX); return true;
    }
    if (!strncmp(line, "ecoute.oublie_mienne=", 21)) {
        int k = atoi(line + 21); printf("@ecoute.oublie_mienne %s\n", bleu_demande_oublie(k) ? "faite" : "refus"); return true;
    }
    if (!strcmp(line, "ecoute.oublie")) {
        gab_charge(); s_ng = 0; if (s_g) memset(s_g, 0, s_cap * sizeof(gab_t)); gab_seuil();
        printf("@ecoute.oublie %s\n", gab_sauve() ? "gabarits effacés" : "flash refusée"); return true;
    }
    if (!strcmp(line, "ecoute.gabarits")) {
        gab_charge(); static char o[1400]; int k = 0;
        for (int c = 0; c < CL && k < (int)sizeof o - 64; c++) { if (c >= EC_N && !est_x(c)) continue; int m = 0; for (unsigned i = 0; i < s_ng; i++) m += s_g[i].c == c; if (m) k += snprintf(o + k, sizeof o - k, "%s:%d ", nom_c(c), m); }
        printf("@ecoute.gabarits n=%u seuil=%.2f %s\n", s_ng, s_seuil_dtw, k ? o : "aucun"); return true;
    }
    if (!strncmp(line, "ecoute.injecte=", 15)) {   /* essai de bout en bout : l'appui, puis cette phrase au lieu du micro */
        int16_t *q = NULL; unsigned k = 0;
        bleu_taire();
        for (int i = 0; i < 200 && bleu_voix_occupee(); i++) vTaskDelay(pdMS_TO_TICKS(10));
        bool ok = bleu_synth_muet(line + 15, &q, &k) && q;
        if (ok) { if (s_inj) heap_caps_free(s_inj); s_inj_n = k; s_inj = q; }
        printf("@ecoute.injecte %s, %u ms\n", ok ? "prêt" : "refus", k / 16); return true;
    }
    if (!strncmp(line, "ecoute.appel=", 13)) {   /* essai : comme si Muse avait transcrit cette phrase */
        static char x[96]; simple(line + 13, x, sizeof x);
        int age; bool rep = bleu_appel_texte(x); int q = bleu_interlocuteur(&age);
        printf("@ecoute.appel « %s » -> %s%s\n", x, q == 1 ? "le Bleu" : q == 2 ? "Spykorbe" : q == 0 && age == 0 ? "Muse" : "personne", rep ? ", la carte répond" : ""); return true;
    }
    if (!strncmp(line, "ecoute.prof=", 12)) {   /* essai : comme si Muse avait transcrit ainsi le son de >ecoute.injecte */
        unsigned av = s_pr.appris;
        bleu_prof_texte(line + 12); bleu_prof(s_inj, s_inj_n);
        printf("@ecoute.prof vus=%u appris=%u %s\n", s_pr.vus, s_pr.appris, s_pr.appris > av ? "appris" : "rien appris"); return true;
    }
    if (!strcmp(line, "ecoute.essai")) {
        if (s_essai_ok) { printf("@ecoute.essai déjà en cours\n"); return true; }
        s_essai_ok = true;
        if (xTaskCreatePinnedToCore(essai, "ecoute_essai", 6144, NULL, 2, NULL, 0) != pdPASS) { s_essai_ok = false; printf("@ecoute.essai tâche refusée\n"); }
        return true;
    }
    return false;
}

/* ---- Mode prof, 24/12 ----
 * Muse entraîne la carte sans qu'on apprenne jamais de ses réponses (ses conditions interdisent de la distiller) : seule
 * sa transcription de TA voix sert. 1) Une transcription qui est une demande connue donne un exemple d'écoute de plus
 * (bleu_prof). 2) Tes phrases transcrites sont gardées (24 dernières, NVS bleu/phrases) : >prof.phrases les sort pour
 * l'entraînement du modèle de langue sur le PC. 3) Muse peut lancer une leçon (outil bleu.lecon) : la carte guide
 * l'enrôlement de la demande la moins apprise. Mode coupé : rien n'est appris ni gardé. */
#include "nvs.h"
#define PH_N 24
#define PH_L 80
static char (*s_ph)[PH_L];
static uint32_t s_ph_tot;
static volatile bool s_ph_ecrit;
static void prof_ecrit(void *a)   /* pile interne : on écrit la flash */
{
    (void)a; nvs_handle_t h;
    if (nvs_open("bleu", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "prof", s_prof_on);
        if (s_ph) { nvs_set_blob(h, "phrases", s_ph, PH_N * PH_L); nvs_set_u32(h, "ph_tot", s_ph_tot); }
        nvs_commit(h); nvs_close(h);
    }
    s_ph_ecrit = false; vTaskDelete(NULL);
}
static void prof_sauve(void)
{
    if (s_ph_ecrit) return;
    s_ph_ecrit = true;
    if (xTaskCreatePinnedToCore(prof_ecrit, "prof", 3072, NULL, 2, NULL, 0) != pdPASS) s_ph_ecrit = false;
}
void bleu_prof_charge(void)   /* bleu.c, au démarrage */
{
    if (!s_ph) s_ph = heap_caps_calloc(PH_N, PH_L, MALLOC_CAP_SPIRAM);
    nvs_handle_t h; uint8_t v;
    if (nvs_open("bleu", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_u8(h, "prof", &v) == ESP_OK) s_prof_on = v;
    size_t n = PH_N * PH_L; if (s_ph && nvs_get_blob(h, "phrases", s_ph, &n) != ESP_OK) memset(s_ph, 0, PH_N * PH_L);
    if (nvs_get_u32(h, "ph_tot", &s_ph_tot) != ESP_OK) s_ph_tot = 0;
    nvs_close(h);
}
bool bleu_prof_actif(void) { return s_prof_on; }
void bleu_prof_change(bool on) { s_prof_on = on; ESP_LOGI(TAG, "mode prof %s", on ? "oui" : "non"); prof_sauve(); }
static void ph_ajoute(const char *t)   /* tâche de la voix : copie en PSRAM, l'écriture part dans sa tâche */
{
    if (!s_prof_on || !s_ph || strlen(t) < 6) return;
    strlcpy(s_ph[s_ph_tot % PH_N], t, PH_L); s_ph_tot++;
    prof_sauve();
}
/* Page Mesures : demandes apprises (2 exemples ou plus), leçons de Muse, phrases gardées. */
void bleu_ecoute_axes(unsigned *dem_ok, unsigned *dem_n, unsigned *prof_appris, unsigned *prof_vus, unsigned *phrases)
{
    unsigned k = 0; for (int c = 0; c < EC_N; c++) k += appris_de(c) >= 2;
    *dem_ok = k; *dem_n = EC_N; *prof_appris = s_pr.appris; *prof_vus = s_pr.vus; *phrases = s_ph_tot;
}
/* Outil bleu.lecon : lance l'enrôlement guidé là où il en est ; rend la demande à dire et combien restent. */
const char *bleu_prof_lecon(unsigned *reste)
{
    gab_charge();
    unsigned k = 0; for (int c = 0; c < EC_N; c++) k += appris_de(c) < 2;
    *reste = k;
    if (!s_prof_on) return NULL;
    (void)bleu_ecoute_console("ecoute.apprends");
    if (s_app_c < 0 || s_app_c >= EC_N) return NULL;
    int f = forme_de(s_app_c); return f >= 0 ? ec_formes[f].t : nom_c(s_app_c);
}
bool bleu_prof_console(const char *line)
{
    if (!strcmp(line, "prof")) { printf("@prof %s phrases=%u appris=%u vus=%u\n", s_prof_on ? "oui" : "non", (unsigned)s_ph_tot, s_pr.appris, s_pr.vus); return true; }
    if (!strcmp(line, "prof=on") || !strcmp(line, "prof=off")) { bleu_prof_change(line[6] == 'n'); printf("@prof %s\n", s_prof_on ? "oui" : "non"); return true; }
    if (!strcmp(line, "prof.phrases")) {
        unsigned n = s_ph_tot < PH_N ? s_ph_tot : PH_N;
        for (unsigned i = 0; s_ph && i < n; i++) printf("@prof.phrase %s\n", s_ph[(s_ph_tot - n + i) % PH_N]);
        printf("@prof.phrases %u\n", n); return true;
    }
    return false;
}
unsigned bleu_paroles(void) { return s_d.n; }   /* avatar/liens.h : le signal « parole » */

/* Tes demandes à toi (bleu_outils.c : bleu.nouvelle_demande ; console ecoute.nouvelle). dit : ce que tu dis, déjà simplifié
 * ou non ; rep : ce que le Bleu répond (dit par la voix locale). Arme l'apprentissage : deux appuis. k = -2 : plein. */
bool bleu_demande_nouvelle(const char *dit, const char *rep, int *ko)
{
    gab_charge(); x_charge(); *ko = -1;
    if (!s_x || !dit || !rep || !*rep) return false;
    char x[48]; simple(dit, x, sizeof x);
    if (!x[0]) return false;
    int k = -1;
    for (int i = 0; i < NX; i++) if (!strcmp(s_x[i].dit, x)) { k = i; break; }   /* même phrase : nouvelle réponse */
    for (int i = 0; i < NX && k < 0; i++) if (!s_x[i].dit[0]) k = i;
    if (k < 0) { *ko = -2; return false; }
    snprintf(s_x[k].dit, sizeof s_x[k].dit, "%s", x); snprintf(s_x[k].rep, sizeof s_x[k].rep, "%s", rep);
    if (!x_sauve()) return false;
    *ko = k;
    s_app_vu = esp_timer_get_time(); s_app_guide = -1; s_app_rep = 0; s_app_c = EC_N + 1 + k;
    ESP_LOGI(TAG, "demande à toi %d : « %s » -> « %s » ; à apprendre", k, x, rep);
    bleu_taire(); guide_annonce();
    return true;
}
bool bleu_demande_oublie(int k)
{
    gab_charge(); x_charge();
    if (!s_x || k < 0 || k >= NX || !s_x[k].dit[0]) return false;
    int c = EC_N + 1 + k; unsigned j = 0;
    for (unsigned i = 0; i < s_ng; i++) if (s_g[i].c != c) { if (j != i) s_g[j] = s_g[i]; j++; }
    s_ng = j; gab_seuil(); (void)gab_sauve();
    memset(&s_x[k], 0, sizeof s_x[k]); return x_sauve();
}
unsigned bleu_demandes_miennes(unsigned *apprises)
{
    x_charge(); unsigned n = 0, a = 0;
    for (int k = 0; k < NX && s_x; k++) if (s_x[k].dit[0]) { n++; a += appris_de(EC_N + 1 + k) >= 2; }
    if (apprises) *apprises = a;
    return n;
}

/* Muse discute avec l'agent : un texte -> la demande que la carte y reconnaît (formulations connues ou les tiennes,
 * phrase entière ou contenue), et la réponse qu'elle donnerait. -1 : aucune. */
static int texte_demande(const char *t)
{
    static char x[96], y[96]; simple(t, x, sizeof x); x_charge();
    int c = -1; size_t best = 0;
    for (int i = 0; i < EC_NF; i++) if (ec_formes[i].c < EC_N) {
        simple(ec_formes[i].t, y, sizeof y); size_t l = strlen(y);
        if (!strcmp(x, y)) return ec_formes[i].c;
        if (l > best && l > 3 && strstr(x, y)) { best = l; c = ec_formes[i].c; }
    }
    for (int k = 0; k < NX && s_x; k++) if (s_x[k].dit[0]) {
        size_t l = strlen(s_x[k].dit);
        if (!strcmp(x, s_x[k].dit)) return EC_N + 1 + k;
        if (l > best && strstr(x, s_x[k].dit)) { best = l; c = EC_N + 1 + k; }
    }
    return c;
}
int bleu_agent_repond(const char *t, char *o, size_t cap, const char **nom)
{
    int c = texte_demande(t), reg = bleu_registre(); if (reg != 2) reg = 1;
    *nom = nom_c(c);
    if (c < 0) { snprintf(o, cap, "%s", ec_pas_compris[reg - 1][0]); return -1; }
    if (est_x(c)) { snprintf(o, cap, "%s", s_x[c - EC_N - 1].rep); return c; }
    const char *d = ec_rep[c][reg - 1][0];
    if (ec_mesure[c] && strstr(d, "%s")) { char m[120]; bleu_mesure_de(ec_mesure[c], m, sizeof m); snprintf(o, cap, d, m); }
    else snprintf(o, cap, "%s", d);
    return c;
}
/* Examen que Muse fait passer : Muse donne une phrase ; la carte la fait dire par sa voix de synthèse sans la jouer,
 * l'écoute avec ses gabarits (la vraie chaîne : caractéristiques, DTW, seuil) et dit ce qu'elle a compris. Juste si
 * c'est la demande que le texte désigne ; « refus » si elle n'est pas sûre. Le score est gardé (NVS bleu/exam).
 * La voix de synthèse n'est pas la tienne : le score mesure la généralisation, il est plus bas qu'avec toi. */
static struct { uint32_t n, juste, faux, refus; } s_ex;
static bool s_ex_charge;
static void ex_charge(void)
{
    if (s_ex_charge) return;
    s_ex_charge = true; nvs_handle_t h; size_t n = sizeof s_ex;
    if (nvs_open("bleu", NVS_READONLY, &h) == ESP_OK) { if (nvs_get_blob(h, "exam", &s_ex, &n) != ESP_OK) memset(&s_ex, 0, sizeof s_ex); nvs_close(h); }
}
void bleu_exam_score(unsigned *n, unsigned *juste, unsigned *faux, unsigned *refus)
{
    ex_charge(); *n = s_ex.n; *juste = s_ex.juste; *faux = s_ex.faux; *refus = s_ex.refus;
}
bool bleu_exam_raz(void)
{
    ex_charge(); memset(&s_ex, 0, sizeof s_ex); nvs_handle_t h; bool ok = false;
    if (nvs_open("bleu", NVS_READWRITE, &h) == ESP_OK) { ok = nvs_set_blob(h, "exam", &s_ex, sizeof s_ex) == ESP_OK && nvs_commit(h) == ESP_OK; nvs_close(h); }
    return ok;
}
static SemaphoreHandle_t s_ex_mx;
int bleu_exam_phrase(const char *t, char *o, size_t cap)
{
    gab_charge(); ex_charge();
    if (!s_ng) { snprintf(o, cap, "aucun gabarit : rien appris à écouter"); return -2; }
    int attendu = texte_demande(t);
    if (attendu < 0) { snprintf(o, cap, "la phrase ne désigne aucune demande connue : pas notée"); return -2; }
    if (!s_ex_mx) s_ex_mx = xSemaphoreCreateMutex();
    if (!s_ex_mx || xSemaphoreTake(s_ex_mx, pdMS_TO_TICKS(100)) != pdTRUE) { snprintf(o, cap, "occupé"); return -2; }
    int16_t *pcm = NULL; unsigned n = 0; float d1 = 0; int r = -2;
    if (bleu_synth_muet(t, &pcm, &n) && pcm) {
        r = reconnait_dtw(pcm, n, &d1); heap_caps_free(pcm);
        s_ex.n++; if (r < 0) s_ex.refus++; else if (r == attendu) s_ex.juste++; else s_ex.faux++;
        nvs_handle_t h; if (nvs_open("bleu", NVS_READWRITE, &h) == ESP_OK) { nvs_set_blob(h, "exam", &s_ex, sizeof s_ex); nvs_commit(h); nvs_close(h); }
        snprintf(o, cap, "attendu=%s compris=%s %s plus_proche=%s%s dtw=%.2f/2e %.2f seuil=%.2f score=%u/%u (faux %u, refus %u)", nom_c(attendu), r >= 0 ? nom_c(r) : "refus",
                 r == attendu ? "JUSTE" : r < 0 ? "REFUS" : "FAUX", nom_c(s_dd.c), s_dd.c == attendu ? " (le bon)" : "", s_dd.d1, s_dd.d2, s_seuil_dtw, (unsigned)s_ex.juste, (unsigned)s_ex.n, (unsigned)s_ex.faux, (unsigned)s_ex.refus);
    } else snprintf(o, cap, "synthèse refusée (la voix parle ?)");
    xSemaphoreGive(s_ex_mx);
    return r;
}
