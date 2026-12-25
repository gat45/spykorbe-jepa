/* lettres.c 24/12 — le Bleu parle lettre par lettre (modèle LMO1, outils/carnet/lettres_moe.py + lettres_export.py).
 * Rien n'est écrit à l'écran : la phrase composée va à la voix (bleu_dire). Pas de réserve de mots : il choisit
 * chaque lettre ; les experts (int4) restent en flash, lus seulement quand le routeur les choisit.
 * Poids en flash : partition « modeles » + LMO_OFF (11 Mio ; le pack s'arrête avant, gabarits voix à 15 Mio).
 * Console : lettres            état
 *           lettres=début      compose la suite et la dit
 *           lettres.sujet=X    lit la fiche de savoir X et en parle (la fiche guide, il dit avec ses lettres)
 *           lettres.muet=début compose sans parler (mesure de vitesse) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "esp_partition.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_log.h"
#include "picotts.h"

#define LMO_OFF 0xB00000u
#define CTX_MAX 256      /* le modèle connaît 288 positions ; la carte en garde ce que la PSRAM permet (M.ctx) */
#define CTX_MIN 32
#define RESERVE (160u * 1024)   /* laissé libre pour le reste de la carte pendant qu'il compose */
#define MAXV 128
#define MAXL 8
#define MAXE 16
static const char *TAG = "lettres";
/* Mémoire : d'abord l'arène de la voix (réservée au démarrage, libre quand elle se tait), sinon le tas PSRAM. */
static struct { char *base; size_t n, pris; } A;
extern void *picotts_arene_prend(size_t *n) __attribute__((weak));   /* 1.75C : arène partagée voix/lettres */
extern void picotts_arene_rend(void) __attribute__((weak));
static void *prend(size_t n)
{
    if (A.base) { n = (n + 15) & ~(size_t)15; if (A.pris + n > A.n) return NULL; void *p = A.base + A.pris; A.pris += n; return p; }
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
}
static void rend(void *p) { if (!A.base) heap_caps_free(p); }

typedef struct { unsigned k, r, c, off, n; const float *s; const void *d; } ten_t;   /* off : en flash (échelles puis données) */
typedef struct { ten_t n1, qkv, o, n2, r, w1[MAXE], w2[MAXE]; } couche_t;
static struct {
    int ok, V, D, L, E, F, H, P; const char *sym[MAXV]; unsigned char lsym[MAXV];
    ten_t emb, pos, etat, porte, nf; couche_t c[MAXL];
    int16_t *K[MAXL], *Vc[MAXL]; float *Ks[MAXL], *Vs[MAXL]; int n;   /* cache d'attention en int16 + échelle par position */
    const esp_partition_t *pt; FILE *sd; unsigned flash_off; void *cache[MAXL][MAXE][2]; int cache_id[MAXL][MAXE]; unsigned cache_age[MAXL][MAXE]; int nslot; unsigned age, lus;   /* cache LRU de nslot experts par couche (jusqu'à MAXE) */
    int ctx, partage, arene;                     /* choisis à chaque phrase selon la mémoire libre */
    unsigned psram_kb, bloc_kb;
    unsigned lettres, ms; float jet_s;
} M;

/* Lecture du modèle : partition « modeles » (1.75C, LMO_OFF) ou, si absente (S3-18), fichier SD
   /sdcard/orbe/lettres.lmo. L'espace d'adressage de la flash est déjà pris (pack de voix) : on lit en place. */
#define LMO_SD "/sdcard/orbe/lettres.lmo"
static bool lmo_read(unsigned off, void *buf, size_t n)
{
    if (M.sd) { if (fseek(M.sd, (long)off, SEEK_SET) != 0) return false; return fread(buf, 1, n, M.sd) == n; }
    return M.pt && esp_partition_read(M.pt, M.flash_off + off, buf, n) == ESP_OK;
}
static unsigned lit_ten(unsigned off, ten_t *t)
{
    unsigned h[4]; if (!lmo_read(off, h, 16)) { ESP_LOGE(TAG, "lit_ten off=%u read ko", off); return 0; }
    t->k = h[0]; t->r = h[1]; t->c = h[2]; t->s = NULL; t->d = NULL; off += 16; t->off = off;
    t->n = (t->k ? 4 * t->r : 0) + (t->k == 0 ? 4u * t->r * t->c : t->k == 1 ? t->r * t->c : t->r * t->c / 2);
    off += t->n; return off + ((16 - (off & 15)) & 15);
}
static bool charge_ten(ten_t *t, void *dst)
{
    void *b = dst ? dst : prend(t->n);
    if (!b || !lmo_read(t->off, b, t->n)) { if (!dst) rend(b); return false; }
    t->s = t->k ? (const float *)b : NULL; t->d = (const char *)b + (t->k ? 4 * t->r : 0); return true;
}
static void decharge_ten(ten_t *t, bool possede) { if (possede && t->d) rend((void *)(t->s ? (const void *)t->s : t->d)); t->s = NULL; t->d = NULL; }
static int ouvre(void)
{
    if (M.ok > 0) return M.ok;   /* un échec (SD pas encore montée) n'est plus mis en cache : on réessaie */
    M.ok = -1;
    const esp_partition_t *pt = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x50, "modeles");
    unsigned h[16];
    /* 1.75C : LMO1 dans « modeles » à 0xB00000 ; S3-18 repartitionnée : « modeles » compacte à l'offset 0 */
    bool par_flash = false; M.flash_off = LMO_OFF;
    if (pt && pt->size >= LMO_OFF + 64u && esp_partition_read(pt, LMO_OFF, h, 64) == ESP_OK && !memcmp(h, "LMO1", 4)) par_flash = true;
    else if (pt && pt->size >= 64u && esp_partition_read(pt, 0, h, 64) == ESP_OK && !memcmp(h, "LMO1", 4)) { par_flash = true; M.flash_off = 0; }
    if (par_flash) { M.pt = pt; M.sd = NULL; }
    else {   /* S3-18 (pas de partition modeles) : le MoE LMO1 est sur la carte SD */
        M.sd = fopen(LMO_SD, "rb"); M.pt = NULL;
        if (!M.sd || fread(h, 1, 64, M.sd) != 64 || memcmp(h, "LMO1", 4)) {
            if (M.sd) { fclose(M.sd); M.sd = NULL; }
            ESP_LOGW(TAG, "pas de modèle LMO1 (ni modeles+0x%X, ni %s)", LMO_OFF, LMO_SD); return -1;
        }
    }
    unsigned taille = h[10];
    if (h[2] > MAXV || h[4] > MAXL || h[5] > MAXE || (par_flash ? (M.flash_off ? LMO_OFF + taille > 0xF00000u : taille > 4u * 1024 * 1024) : taille > 16u * 1024 * 1024)) { ESP_LOGE(TAG, "en-tête refusé"); return -1; }
    M.V = h[2]; M.D = h[3]; M.L = h[4]; M.E = h[5]; M.F = h[6]; M.H = h[7]; M.P = h[8];
    static char alpha[1024]; if (h[12] > sizeof alpha || !lmo_read(64, alpha, h[12])) { ESP_LOGE(TAG, "ouvre alpha h12=%u", h[12]); return -1; }
    const char *a = alpha + 2;   /* symbole 0 = fin (« \0 ») */
    M.sym[0] = ""; M.lsym[0] = 0;
    for (int i = 1; i < M.V; i++) { M.sym[i] = a; M.lsym[i] = strlen(a); a += M.lsym[i] + 1; }
    unsigned p = 64 + h[12]; p += (16 - (p & 15)) & 15;
    p = lit_ten(p, &M.emb); p = lit_ten(p, &M.pos); p = lit_ten(p, &M.etat); p = lit_ten(p, &M.porte);
    for (int l = 0; l < M.L && p; l++) {
        couche_t *c = &M.c[l];
        p = lit_ten(p, &c->n1); p = lit_ten(p, &c->qkv); p = lit_ten(p, &c->o); p = lit_ten(p, &c->n2); p = lit_ten(p, &c->r);
        for (int e = 0; e < M.E && p; e++) { p = lit_ten(p, &c->w1[e]); p = lit_ten(p, &c->w2[e]); }
    }
    if (p) p = lit_ten(p, &M.nf);
    if (!p || p > taille + 16) { ESP_LOGE(TAG, "tenseurs au-dela p=%u taille=%u", p, taille); return -1; }
    ESP_LOGI(TAG, "modèle LMO1 : V=%d D=%d L=%d E=%d F=%d, %u o en %s", M.V, M.D, M.L, M.E, M.F, taille, par_flash ? "flash" : "SD");
    return M.ok = 1;
}
#define TRONC(X) X(&M.emb) X(&M.pos) X(&M.etat) X(&M.porte) X(&M.nf)
static void libere(void)
{
    for (int l = 0; l < MAXL; l++) {
        rend(M.K[l]); rend(M.Vc[l]); M.K[l] = M.Vc[l] = NULL; rend(M.Ks[l]); rend(M.Vs[l]); M.Ks[l] = M.Vs[l] = NULL;
        int ns = l < M.L ? M.nslot : 0;
        for (int s = 0; s < ns; s++) {
            if (!M.partage || l == 0) { rend(M.cache[l][s][0]); rend(M.cache[l][s][1]); }
            M.cache[l][s][0] = M.cache[l][s][1] = NULL; M.cache_id[l][s] = -1;
        }
        if (l < M.L) { couche_t *c = &M.c[l]; decharge_ten(&c->n1, 1); decharge_ten(&c->qkv, 1); decharge_ten(&c->o, 1); decharge_ten(&c->n2, 1); decharge_ten(&c->r, 1); }
    }
#define D_(t) decharge_ten(t, 1);
    TRONC(D_)
    M.n = 0; M.partage = 0; M.nslot = 0;
    if (A.base) { A.base = NULL; A.n = A.pris = 0; if (picotts_arene_rend) picotts_arene_rend(); }
}
static unsigned tronc_octets(void)
{
#define T_(t) n += (t)->n;
    unsigned n = 0; TRONC(T_)
    for (int l = 0; l < M.L; l++) n += M.c[l].n1.n + M.c[l].qkv.n + M.c[l].o.n + M.c[l].n2.n + M.c[l].r.n;
    return n;
}
static bool alloue(void)   /* tronc en PSRAM (morceaux de 110 Ko au plus), cache d'experts N par couche, place pour le contexte */
{
#define C_(t) ok = ok && charge_ten(t, NULL);
    /* Auto-réglage : PSRAM libre - réserve - tronc = budget. Chaque emplacement d'expert par couche coûte
     * L * (w1+w2) ; on en prend le plus possible (jusqu'à E = tous les experts de la couche) en gardant
     * au moins CTX_MIN positions de contexte. Le reste donne la longueur du contexte. */
    M.psram_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10; M.bloc_kb = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >> 10;
    size_t an = 0; A.base = picotts_arene_prend ? picotts_arene_prend(&an) : NULL; A.n = an; A.pris = 0;
    long budget = (A.base ? (long)an - 2048 : (long)M.psram_kb * 1024 - RESERVE) - tronc_octets();
    long exp1 = M.c[0].w1[0].n + M.c[0].w2[0].n, pos = (long)M.L * 2 * (2 * M.D + 4 * M.H);
    M.partage = budget - M.L * exp1 < CTX_MIN * pos;
    int ns = 1;
    if (!M.partage) {
        long dispo = budget - 192 * pos;   /* garder au moins 192 positions de contexte avant d'ajouter des emplacements */
        ns = (int)(dispo / ((long)M.L * exp1));
        if (ns < 1) ns = 1;
        if (ns > M.E) ns = M.E;
        budget -= (long)M.L * ns * exp1;
    } else { budget -= exp1; ns = 1; }
    M.nslot = ns;
    M.ctx = budget / pos > CTX_MAX ? CTX_MAX : (int)(budget / pos);
    if (M.ctx < CTX_MIN) { ESP_LOGW(TAG, "%s : pas assez pour composer (ns=%d ctx=%d)", A.base ? "arène" : "PSRAM", ns, M.ctx); libere(); return false; }
    bool ok = true; TRONC(C_)
    for (int l = 0; l < M.L && ok; l++) {
        couche_t *c = &M.c[l];
        ok = charge_ten(&c->n1, NULL) && charge_ten(&c->qkv, NULL) && charge_ten(&c->o, NULL) && charge_ten(&c->n2, NULL) && charge_ten(&c->r, NULL);
        M.K[l] = prend(2u * M.ctx * M.D); M.Vc[l] = prend(2u * M.ctx * M.D);
        M.Ks[l] = prend(4u * M.ctx * M.H); M.Vs[l] = prend(4u * M.ctx * M.H);
        for (int s = 0; s < M.nslot; s++) {
            M.cache_id[l][s] = -1; M.cache_age[l][s] = 0;
            if (M.partage && l > 0) { M.cache[l][s][0] = M.cache[0][s][0]; M.cache[l][s][1] = M.cache[0][s][1]; }
            else { M.cache[l][s][0] = prend(c->w1[0].n); M.cache[l][s][1] = prend(c->w2[0].n); }
            ok = ok && M.cache[l][s][0] && M.cache[l][s][1];
        }
        ok = ok && M.K[l] && M.Vc[l] && M.Ks[l] && M.Vs[l];
    }
    if (!ok) { libere(); return false; }
    M.arene = A.base != NULL; M.n = 0; M.lus = 0; M.age = 0; return true;
}
static bool expert(int l, int e)   /* SD/flash seulement si l'expert n'est dans aucun emplacement de sa couche */
{
    int id = l * MAXE + e;
    if (M.partage) {   /* un seul emplacement partagé : M.cache[0][0] sert à toutes les couches */
        if (M.cache_id[0][0] == id) return true;
        couche_t *c = &M.c[l];
        if (!charge_ten(&c->w1[e], M.cache[0][0][0]) || !charge_ten(&c->w2[e], M.cache[0][0][1])) { M.cache_id[0][0] = -1; return false; }
        M.cache_id[0][0] = id; M.lus++; return true;
    }
    couche_t *c = &M.c[l];
    int victim = 0; unsigned oldest = 0xffffffffu;
    for (int s = 0; s < M.nslot; s++) {
        if (M.cache_id[l][s] == id) { M.cache_age[l][s] = ++M.age; return true; }
        if (M.cache_id[l][s] < 0) { victim = s; oldest = 0; break; }
        if (M.cache_age[l][s] < oldest) { oldest = M.cache_age[l][s]; victim = s; }
    }
    if (!charge_ten(&c->w1[e], M.cache[l][victim][0]) || !charge_ten(&c->w2[e], M.cache[l][victim][1])) { M.cache_id[l][victim] = -1; return false; }
    M.cache_id[l][victim] = id; M.cache_age[l][victim] = ++M.age; M.lus++; return true;
}

/* y[r] = W x ; W int8/int4 par ligne */
static void matvec(const ten_t *t, const float *x, float *y)
{
    for (unsigned i = 0; i < t->r; i++) {
        float s = 0;
        if (t->k == 0) { const float *w = (const float *)t->d + i * t->c; for (unsigned j = 0; j < t->c; j++) s += w[j] * x[j]; }
        else if (t->k == 1) { const signed char *w = (const signed char *)t->d + i * t->c; for (unsigned j = 0; j < t->c; j++) s += w[j] * x[j]; s *= t->s[i]; }
        else {
            const unsigned char *w = (const unsigned char *)t->d + i * t->c / 2;
            for (unsigned j = 0; j < t->c / 2; j++) { int lo = w[j] & 15, hi = w[j] >> 4; lo -= (lo & 8) << 1; hi -= (hi & 8) << 1; s += lo * x[2 * j] + hi * x[2 * j + 1]; }
            s *= t->s[i];
        }
        y[i] = s;
    }
}
static void ln(const float *h, const ten_t *p, float *z, int D)
{
    float m = 0, v = 0; for (int i = 0; i < D; i++) m += h[i]; m /= D;
    for (int i = 0; i < D; i++) v += (h[i] - m) * (h[i] - m);
    v = 1.f / sqrtf(v / D + 1e-5f);
    const float *g = (const float *)p->d, *b = g + D; for (int i = 0; i < D; i++) z[i] = (h[i] - m) * v * g[i] + b[i];
}
static float gelu(float x) { return 0.5f * x * (1.f + erff(x * 0.70710678f)); }

/* une lettre : met à jour le cache, rend les logits */
static bool pas(int lettre, float reg, float *lo)
{
    int D = M.D, H = M.H, hd = D / H, t = M.n;
    if (t >= M.ctx) return false;
    static EXT_RAM_BSS_ATTR float h[256], z[256], qkv[768], at[256], y[256], u[1024], pr[MAXE], sc[CTX_MAX];   /* PSRAM : 12 Ko hors RAM interne (DMA i2s) */
    const signed char *e8 = (const signed char *)M.emb.d + lettre * D, *p8 = (const signed char *)M.pos.d + t * D;
    float porte = *(const float *)M.porte.d, *et = (float *)M.etat.d;   /* etat (22 x D) : seul le registre (19) est connu */
    for (int i = 0; i < D; i++) h[i] = e8[i] * M.emb.s[lettre] + p8[i] * M.pos.s[t] + porte * reg * et[19 * D + i];
    for (int l = 0; l < M.L; l++) {
        couche_t *c = &M.c[l]; ln(h, &c->n1, z, D); matvec(&c->qkv, z, qkv);
        for (int hh = 0; hh < H; hh++)   /* range K et V de cette position en int16, une échelle par tête */
            for (int w = 0; w < 2; w++) {
                const float *src = qkv + (1 + w) * D + hh * hd; float m = 1e-9f;
                for (int i = 0; i < hd; i++) if (fabsf(src[i]) > m) m = fabsf(src[i]);
                int16_t *dst = (w ? M.Vc[l] : M.K[l]) + t * D + hh * hd; (w ? M.Vs[l] : M.Ks[l])[t * H + hh] = m / 32767.f;
                for (int i = 0; i < hd; i++) dst[i] = (int16_t)lrintf(src[i] * 32767.f / m);
            }
        for (int hh = 0; hh < H; hh++) {
            const float *q = qkv + hh * hd; float mx = -1e30f, sm = 0, isq = 1.f / sqrtf(hd);
            for (int j = 0; j <= t; j++) { const int16_t *k = M.K[l] + j * D + hh * hd; float s = 0; for (int i = 0; i < hd; i++) s += q[i] * k[i]; sc[j] = s * M.Ks[l][j * H + hh] * isq; if (sc[j] > mx) mx = sc[j]; }
            for (int j = 0; j <= t; j++) { sc[j] = expf(sc[j] - mx) * M.Vs[l][j * H + hh]; sm += sc[j] / M.Vs[l][j * H + hh]; }
            for (int i = 0; i < hd; i++) { float s = 0; for (int j = 0; j <= t; j++) s += sc[j] * M.Vc[l][j * D + hh * hd + i]; at[hh * hd + i] = s / sm; }
        }
        matvec(&c->o, at, y); for (int i = 0; i < D; i++) h[i] += y[i];
        ln(h, &c->n2, z, D); matvec(&c->r, z, pr);
        int e = 0; float mx = pr[0], sm = 0; for (int k = 1; k < M.E; k++) if (pr[k] > mx) { mx = pr[k]; e = k; }
        for (int k = 0; k < M.E; k++) sm += expf(pr[k] - mx);
        float g = 1.f / sm;                               /* probabilité de l'expert choisi */
        if (!expert(l, e)) return false;
        matvec(&c->w1[e], z, u); for (int f = 0; f < M.F; f++) u[f] = gelu(u[f]);
        matvec(&c->w2[e], u, y); for (int i = 0; i < D; i++) h[i] += g * y[i];
    }
    ln(h, &M.nf, z, D); matvec(&M.emb, z, lo); M.n++;
    return true;
}
static int code_lettre(const char **s)
{
    for (int i = 1; i < M.V; i++) if (M.lsym[i] && !strncmp(*s, M.sym[i], M.lsym[i])) { *s += M.lsym[i]; return i; }
    const unsigned char *u = (const unsigned char *)*s; int n = *u < 0x80 ? 1 : *u < 0xE0 ? 2 : *u < 0xF0 ? 3 : 4;
    while (n-- && **s) (*s)++;
    for (int i = 1; i < M.V; i++) if (M.lsym[i] == 1 && M.sym[i][0] == ' ') return i;
    return 1;
}

/* compose : amorce -> suite (sans l'amorce) dans o ; s'arrête en fin de texte ou après une phrase finie de >= 40 lettres */
int lettres_compose(const char *amorce, float reg, char *o, size_t cap, int max)
{
    if (ouvre() < 0) { snprintf(o, cap, "pas de modèle"); return -1; }
    if (!alloue()) { snprintf(o, cap, "pas de mémoire pour le contexte (PSRAM libre %u Ko, plus grand bloc %u Ko)", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >> 10)); return -1; }
    static float lo[MAXV]; int64_t t0 = esp_timer_get_time(); size_t k = 0; unsigned nl = 0;
    const char *s = amorce; int x = 0;
    if (max > M.ctx / 2) max = M.ctx / 2;   /* garde la moitié du contexte pour l'amorce */
    while (*s && M.n < M.ctx - max - 1) { x = code_lettre(&s); pas(x, reg, lo); }
    if (!M.n) { const char *sp = " "; pas(code_lettre(&sp), reg, lo); }
    static uint8_t hist[32]; int hn = 0, hp = 0;   /* 32 dernières lettres : pénalité de répétition */
    for (int i = 0; i < max && M.n < M.ctx; i++) {
        /* décodage : température 0,75, pénalité de répétition 1,4 sur les 32 dernières lettres, noyau à e^-5 */
        float mx = -1e30f, sm = 0;
        for (int v = 0; v < M.V; v++) { lo[v] /= 0.75f; if (v) { for (int h = 0; h < hn; h++) if (hist[h] == v) { lo[v] -= 1.4f; break; } } if (lo[v] > mx) mx = lo[v]; }
        for (int v = 0; v < M.V; v++) { lo[v] = lo[v] < mx - 5.f ? 0.f : expf(lo[v] - mx); sm += lo[v]; }
        float r = (esp_random() / 4294967296.f) * sm; int c = 0; while (c < M.V - 1 && (r -= lo[c]) > 0) c++;
        if (c == 0) break;
        hist[hp] = (uint8_t)c; hp = (hp + 1) & 31; if (hn < 32) hn++;
        if (k + M.lsym[c] + 1 < cap) { memcpy(o + k, M.sym[c], M.lsym[c]); k += M.lsym[c]; }
        nl++;
        if (nl >= 40 && (M.sym[c][0] == '.' || M.sym[c][0] == '!' || M.sym[c][0] == '?') && M.lsym[c] == 1) break;
        if (!pas(c, reg, lo)) break;
    }
    o[k] = 0; unsigned n_tot = M.n, lus = M.lus; libere(); M.lus = lus;
    M.ms = (esp_timer_get_time() - t0) / 1000; M.lettres = n_tot; M.jet_s = M.ms ? 1000.f * n_tot / M.ms : 0;
    for (size_t i = 0; i < k; i++) if (o[i] == '\n') o[i] = ' ';
    return (int)k;
}

extern bool bleu_dire(const char *texte);   /* voix.c */
extern int savoir_cherche_texte(const char *terme, char *o, size_t cap) __attribute__((weak));
bool lettres_console(const char *line)
{
    static char sortie[600], amorce[480];
    if (!strcmp(line, "lettres")) {
        int r = ouvre();
        printf("@lettres modele=%s V=%d D=%d couches=%d experts=%dx%d derniere=%u lettres en %u ms (%.1f lettres/s) contexte=%d experts_%s psram_kb=%u\n",
               r > 0 ? "oui" : "non", M.V, M.D, M.L, M.L, M.E, M.lettres, M.ms, M.jet_s, M.ctx, M.partage ? "partages" : "par_couche", M.psram_kb);
        return true;
    }
    bool muet = !strncmp(line, "lettres.muet=", 13), sujet = !strncmp(line, "lettres.sujet=", 14);
    if (!muet && !sujet && strncmp(line, "lettres=", 8)) return false;
    const char *a = line + (muet ? 13 : sujet ? 14 : 8);
    if (sujet) {
        if (!savoir_cherche_texte || savoir_cherche_texte(a, amorce, 300) <= 0) { printf("@lettres sujet inconnu : %s\n", a); return true; }
        strlcat(amorce, " Le Bleu : ", sizeof amorce);
    } else snprintf(amorce, sizeof amorce, "%s", a);
    int n = lettres_compose(amorce, 1.f, sortie, sizeof sortie, 200);
    if (n < 0) { printf("@lettres silence : %s\n", sortie); return true; }   /* une erreur ne se dit pas */
    printf("@lettres dit=\"%s\" (%d octets, %u lettres en %u ms, %.1f lettres/s, %u experts lus en flash ; contexte %d, experts %s, %s)%s\n",
           sortie, n, M.lettres, M.ms, M.jet_s, M.lus, M.ctx, M.partage ? "partagés" : "par couche", M.arene ? "dans l'arène de la voix" : "dans le tas PSRAM", muet ? " muet" : "");
    if (!muet && n > 0 && !bleu_dire(sortie)) printf("@lettres voix refusée (occupée)\n");
    return true;
}

/* tuile SAVOIR */
bool lettres_info(float *ls, int *ctx, unsigned *ko) { int r = ouvre(); *ls = M.jet_s; *ctx = M.ctx; *ko = r > 0 ? (tronc_octets() >> 10) : 0; return r > 0; }
