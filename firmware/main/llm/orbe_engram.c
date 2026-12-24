#include "orbe_engram.h"
#include "llm_poids.h"
#include <math.h>
#include <stdint.h>

const eng_reste_t *eng_r;   /* posés par bleu_llm.c une fois le pack chargé */
bool (*eng_ligne)(unsigned idx, int8_t out[96]);
const float *(*eng_appris)(unsigned idx);   /* 24/12 : ajout appris sur la carte, ou NULL */
_Static_assert(ENG_SUITE_OFF + sizeof(eng_reste_t) - 16 == sizeof(eng_poids_t), "disposition du pack");
#undef ORBE_ENGRAM_SCALE_TABLE
#undef ORBE_ENGRAM_SCALE_GATE_W
#undef ORBE_ENGRAM_SCALE_GATE_B
#undef ORBE_ENGRAM_SCALE_PROJ
#undef ORBE_ENGRAM_GATE_W
#undef ORBE_ENGRAM_GATE_B
#undef ORBE_ENGRAM_PROJ
#define ORBE_ENGRAM_SCALE_TABLE (eng_r->s_table)
#define ORBE_ENGRAM_SCALE_GATE_W (eng_r->s_gw)
#define ORBE_ENGRAM_SCALE_GATE_B (eng_r->s_gb)
#define ORBE_ENGRAM_SCALE_PROJ (eng_r->s_proj)
#define ORBE_ENGRAM_GATE_W (eng_r->gw)
#define ORBE_ENGRAM_GATE_B (eng_r->gb)
#define ORBE_ENGRAM_PROJ (eng_r->proj)
static int s_hist[ORBE_ENGRAM_NGRAM];
static unsigned s_seen;

void orbe_engram_reset(void)
{
    for (int i = 0; i < ORBE_ENGRAM_NGRAM; i++) {
        s_hist[i] = 0;
    }
    s_seen = 0;
}

unsigned orbe_engram_dim(void)
{
    return ORBE_ENGRAM_D;
}

unsigned orbe_engram_vocab(void)
{
    return ORBE_ENGRAM_VOCAB;
}

static float sigmoid(float x)
{
    if (x >= 0.0f) {
        return 1.0f / (1.0f + expf(-x));
    }
    float e = expf(x);
    return e / (1.0f + e);
}

int orbe_engram_step(int tok, float *hidden)
{
    if (hidden == NULL || eng_r == NULL || eng_ligne == NULL || tok < 0 || tok >= ORBE_ENGRAM_VOCAB) {
        return -1;
    }
    for (int i = 0; i + 1 < ORBE_ENGRAM_NGRAM; i++) {
        s_hist[i] = s_hist[i + 1];
    }
    s_hist[ORBE_ENGRAM_NGRAM - 1] = tok;
    if (s_seen < ORBE_ENGRAM_NGRAM) {
        s_seen++;
    }
    if (s_seen < ORBE_ENGRAM_NGRAM) {
        return 0;
    }
    uint32_t h = 0;
    for (int i = 0; i < ORBE_ENGRAM_NGRAM; i++) {
        h = (h * 31u + (uint32_t)s_hist[i]);
    }
    const unsigned idx = (unsigned)(h % ORBE_ENGRAM_TABLE_SIZE);
    int8_t row[ORBE_ENGRAM_D];
    if (!eng_ligne(idx, row)) return -1;
    const float *ajout = eng_appris ? eng_appris(idx) : NULL;

    /* Lignes lues dans l'ordre de la mémoire ; chaque somme garde l'ordre de la P4. */
    float gated[ORBE_ENGRAM_D], acc_[ORBE_ENGRAM_D];
    const float sw = ORBE_ENGRAM_SCALE_GATE_W, sp = ORBE_ENGRAM_SCALE_PROJ;
    for (int j = 0; j < ORBE_ENGRAM_D; j++) acc_[j] = (float)ORBE_ENGRAM_GATE_B[j] * ORBE_ENGRAM_SCALE_GATE_B;
    for (int i = 0; i < ORBE_ENGRAM_D; i++) {
        const int8_t *w = &ORBE_ENGRAM_GATE_W[i * ORBE_ENGRAM_D];
        for (int j = 0; j < ORBE_ENGRAM_D; j++) acc_[j] += hidden[i] * (float)w[j] * sw;
    }
    for (int j = 0; j < ORBE_ENGRAM_D; j++) {
        float g = sigmoid(acc_[j]);
        float emb = (float)row[j] * ORBE_ENGRAM_SCALE_TABLE + (ajout ? ajout[j] : 0.0f);
        gated[j] = g * emb;
    }
    for (int j = 0; j < ORBE_ENGRAM_D; j++) acc_[j] = 0.0f;
    for (int i = 0; i < ORBE_ENGRAM_D; i++) {
        const int8_t *w = &ORBE_ENGRAM_PROJ[i * ORBE_ENGRAM_D];
        for (int j = 0; j < ORBE_ENGRAM_D; j++) acc_[j] += gated[i] * (float)w[j] * sp;
    }
    for (int j = 0; j < ORBE_ENGRAM_D; j++) hidden[j] += acc_[j];
    return 0;
}
