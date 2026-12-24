#pragma once
// A population of 50 to 4000 neurons, built on the board, stepped event by event.
//
// Neurons 0..199 are the trained cortex of model.h (INT16 bank, same dynamics as orb_run).
// Beyond 200, each block of 200 clones the trained motifs: neuron i copies the face, kind,
// decay and incoming weights of neuron i%200, its sources stay in its own block, and one
// synapse in four reaches the previous block, so the blocks talk to each other. Under 200,
// the first n trained neurons run and synapses from absent neurons are dropped.
// Only the neurons that fired push their weights (fan-out lists): the cost follows the
// spikes, not n times the fan-in. The readout (orb_readout) learns from the eleven face
// rates whatever n is, so its weights carry over when n changes.
// Clones vary their weights a little (orb_w16_clone) so they do not fire as exact copies.
// 24/12: mixed precision of the fan-out weights, chosen at each rebuild by the governor (gov.h, paliers):
// INT8, INT4 or INT2 packed with one scale for the population, INT16 only if the measures say it is needed.
// Not yet here: learned synapses, pruning and regrowth (steps B, C).
#include "cortex.h"
#include <stdlib.h>

enum { ORB_POP_MIN = 50, ORB_POP_MAX = 8000 };   /* 24/12 : 8000 (uint16 des cibles : 65535) ; le plafond réel est mesuré (gov.h) */
#define ORB_W16 (ORB_SCALE/32767)

typedef struct {
    unsigned n, syn, bytes, bits;   /* bits : 16, 8, 4 ou 2 */
    float wscale;                    /* poids réel = code x wscale, en unités INT16 */
    uint8_t *out_q;                  /* poids codés sur `bits`, empaquetés (bits < 16) */
    unsigned count[11];
    OrbCell *cell;
    uint8_t *face, *kind, *decay, *fired;
    int16_t *win;              /* 4 input weights per neuron, INT16 bank units */
    uint32_t *out_off;         /* n+1: fan-out list of each neuron */
    uint16_t *out_dst;
    int16_t *out_w;
    float *in;                 /* current from the previous sub-step's spikes */
    OrbNet net;
    void *block;
} OrbPop;

#ifndef ORB_POP_ALLOC
#define ORB_POP_ALLOC(size) calloc(1, size)
#define ORB_POP_FREE(p) free(p)
#endif

static inline int16_t orb_w16(unsigned k) { return (int16_t)lroundf(orb_weight(k, 3) / ORB_W16); }
/* A clone (block b > 0) varies its copied weight by up to +-25%, from a fixed hash of (neuron,
   synapse): identical clones see the same inputs and fire alike, so without it 4000 neurons
   predicted exactly as 200 (check-pop.c, 19/12). Block 0 keeps the trained weights. */
static inline int16_t orb_w16_clone(unsigned k, unsigned i) {
    int32_t w = orb_w16(k);
    if (i < 200) return (int16_t)w;
    uint32_t h = (i * 2654435761u) ^ (k * 2246822519u);
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    float f = 1.f + .25f * (((h >> 8) & 1023) / 511.5f - 1.f);
    w = lroundf(w * f);
    return (int16_t)(w > 32767 ? 32767 : w < -32767 ? -32767 : w);
}

/* Source of synapse k (template neuron t's k-th input) for neuron i, or -1 when absent. */
static inline int orb_pop_source(unsigned n, unsigned i, unsigned k) {
    unsigned b = i / 200, src = orb_source[k];
    if (b && (k & 3) == 0) b--;
    unsigned j = b * 200 + src;
    if (j < n) return (int)j;
    return src < n ? (int)src : -1;
}

static inline void orb_pop_free(OrbPop *p) {
    if (p && p->block) ORB_POP_FREE(p->block);
    if (p) memset(p, 0, sizeof *p);
}

/* Builds n neurons. 0 on success. The state of the first neurons and the readout come from
   `cells`/`net` (the running population), so what was learned is kept. */
static inline int orb_pop_build(OrbPop *p, unsigned n, unsigned bits, const OrbCell *cells, unsigned have, const OrbNet *net) {
    if (bits != 16 && bits != 8 && bits != 4 && bits != 2) bits = 8;
    if (n < ORB_POP_MIN) n = ORB_POP_MIN;
    if (n > ORB_POP_MAX) n = ORB_POP_MAX;
    unsigned syn = 0;
    for (unsigned i = 0; i < n; i++) {
        unsigned t = i % 200;
        for (unsigned k = orb_offset[t]; k < orb_offset[t + 1]; k++) syn += orb_pop_source(n, i, k) >= 0;
    }
    size_t sz = n * sizeof(OrbCell) + 4 * n * sizeof(int16_t) + (n + 1) * sizeof(uint32_t) + n * sizeof(float)
              + syn * sizeof(uint16_t) + (bits == 16 ? syn * sizeof(int16_t) : (syn * bits + 7) / 8) + 3 * n + (n + 7) / 8 + 64;
    uint8_t *m = ORB_POP_ALLOC(sz);
    if (!m) return -1;
    memset(p, 0, sizeof *p);   /* built in place: an OrbPop (~1 KB, its readout) never sits on the worker's stack */
    OrbPop *const q = p;
    q->block = m; q->n = n; q->syn = syn; q->bytes = (unsigned)sz; q->bits = bits;
    q->cell = (OrbCell *)m;                   m += n * sizeof(OrbCell);
    q->in = (float *)m;                       m += n * sizeof(float);
    q->out_off = (uint32_t *)m;               m += (n + 1) * sizeof(uint32_t);
    q->win = (int16_t *)m;                    m += 4 * n * sizeof(int16_t);
    q->out_dst = (uint16_t *)m;               m += syn * sizeof(uint16_t);
    if (bits == 16) { q->out_w = (int16_t *)m; m += syn * sizeof(int16_t); }
    else { q->out_q = m; m += (syn * bits + 7) / 8; }
    q->face = m; m += n; q->kind = m; m += n; q->decay = m; m += n;
    q->fired = m;
    for (unsigned i = 0; i < n; i++) {
        unsigned t = i % 200;
        q->face[i] = orb_face[t]; q->kind[i] = orb_kind[t]; q->decay[i] = orb_decay[t];
        q->count[q->face[i]]++;
        for (unsigned j = 0; j < 4; j++) q->win[i * 4 + j] = orb_w16_clone(t * 4 + j, i);
        for (unsigned k = orb_offset[t]; k < orb_offset[t + 1]; k++) {
            int s = orb_pop_source(n, i, k);
            if (s >= 0) q->out_off[s + 1]++;
        }
    }
    for (unsigned i = 0; i < n; i++) q->out_off[i + 1] += q->out_off[i];
    /* Fill with a running cursor per source; in[] serves as the cursor, cleared after. */
    uint32_t *cursor = (uint32_t *)q->in;
    for (unsigned i = 0; i < n; i++) cursor[i] = q->out_off[i];
    for (unsigned i = 0; i < n; i++) {
        unsigned t = i % 200;
        for (unsigned k = orb_offset[t]; k < orb_offset[t + 1]; k++) {
            int s = orb_pop_source(n, i, k);
            if (s < 0) continue;
            uint32_t e = cursor[s]++;
            q->out_dst[e] = (uint16_t)i;
            if (bits == 16) q->out_w[e] = orb_w16_clone(800 + k, i);
        }
    }
    if (bits != 16) {   /* 2e passage : échelle commune, puis codes arrondis et empaquetés */
        int mx = 1, lim = (1 << (bits - 1)) - 1; if (bits == 2) lim = 1;
        for (unsigned i = 0; i < n; i++) for (unsigned k = orb_offset[i % 200]; k < orb_offset[i % 200 + 1]; k++)
            if (orb_pop_source(n, i, k) >= 0) { int w = abs(orb_w16_clone(800 + k, i)); if (w > mx) mx = w; }
        q->wscale = (float)mx / lim;
        for (unsigned i = 0; i < n; i++) cursor[i] = q->out_off[i];
        for (unsigned i = 0; i < n; i++) {
            unsigned t = i % 200;
            for (unsigned k = orb_offset[t]; k < orb_offset[t + 1]; k++) {
                int s = orb_pop_source(n, i, k);
                if (s < 0) continue;
                uint32_t e = cursor[s]++;
                int c = (int)lroundf(orb_w16_clone(800 + k, i) / q->wscale);
                c = c > lim ? lim : c < -lim ? -lim : c;
                if (bits == 8) q->out_q[e] = (uint8_t)(int8_t)c;
                else { unsigned per = 8 / bits, sh = (e % per) * bits; q->out_q[e / per] |= (uint8_t)((c & ((1 << bits) - 1)) << sh); }
            }
        }
    }
    memset(q->in, 0, n * sizeof(float));
    if (cells) memcpy(q->cell, cells, (have < n ? have : n) * sizeof(OrbCell));
    if (net) q->net = *net;
    return 0;
}

static inline void orb_pop_gap(OrbPop *p) {
    memset(p->cell, 0, p->n * sizeof(OrbCell));
    OrbNet *net = &p->net;
    memset(net->error, 0, sizeof(net->error));
    memset(net->residual, 0, sizeof(net->residual));
    memset(net->history, 0, sizeof(net->history));
    net->cursor = net->length = 0;
    net->samples = 0;
    net->loss = 0;
}

static inline void orb_pop_step(OrbPop *p, const float *u_raw) {
    float u[4];
    for (unsigned j = 0; j < 4; j++) {
        if (!isfinite(u_raw[j])) { orb_pop_gap(p); return; }
        u[j] = orb_clip(u_raw[j]);
    }
    unsigned n = p->n, hits[11] = {0};
    memset(p->fired, 0, (n + 7) / 8);
    for (unsigned t = 0; t < 5; t++) {
        memset(p->in, 0, n * sizeof(float));
        if (p->bits == 16) {
            for (unsigned j = 0; j < n; j++) if (p->cell[j].spike)
                for (uint32_t e = p->out_off[j]; e < p->out_off[j + 1]; e++) p->in[p->out_dst[e]] += p->out_w[e];
        } else {
            const unsigned b = p->bits, per = 8 / b; const float sc = p->wscale;
            for (unsigned j = 0; j < n; j++) if (p->cell[j].spike)
                for (uint32_t e = p->out_off[j]; e < p->out_off[j + 1]; e++) {
                    int c;
                    if (b == 8) c = (int8_t)p->out_q[e];
                    else { unsigned sh = (e % per) * b; c = (int8_t)(p->out_q[e / per] << (8 - b - sh)) >> (8 - b); }
                    p->in[p->out_dst[e]] += c * sc;
                }
        }
        for (unsigned i = 0; i < n; i++) {
            OrbCell *z = &p->cell[i];
            unsigned kind = p->kind[i], prev = z->spike;
            float base = p->decay[i] * .01f * z->v;
            if (kind == 2) {
                z->x = .72f * z->x + .24f * prev;
                z->y = .96f * z->y - .07f * prev;
                base += z->x + z->y;
            } else if (kind == 3) {
                base = .83091f * z->v - .37106f * z->x;
                z->x = .37106f * z->v + .83091f * z->x;
            }
            z->a *= .95f;
            float threshold = 1 + z->a;
            const int16_t *w = p->win + 4 * i;
            float v = base + ORB_W16 * (p->in[i] + u[0] * w[0] + u[1] * w[1] + u[2] * w[2] + u[3] * w[3]);
            z->precision = 3;
            z->spike = !z->refractory && v >= threshold;
            z->v = (z->spike || z->refractory) ? 0 : fmaxf(-8, fminf(8, v));
            if (z->refractory) z->refractory--;
            if (z->spike) {
                p->fired[i >> 3] |= 1u << (i & 7);
                z->refractory = 2;
                if (kind == 1) z->a += .2f;
                hits[p->face[i]]++;
            }
        }
    }
    orb_readout(&p->net, u, hits, p->count);
}
