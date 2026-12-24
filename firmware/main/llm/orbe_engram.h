#pragma once
#include <stddef.h>

/* Engram P4 : mémoire conditionnelle de n-grams, branchée dans le Transformer
 * du firmware (V1024, d96, L3, contexte 64). Table 4096 × 96, gate 96 × 96,
 * gate_b 96, proj 96 × 96, n-gram 3, vocabulaire 1024 (411 744 paramètres,
 * poids Q8 dans orbe_engram_q8.h généré depuis artifacts/engram_p4.npz).
 * Intégration : résidu ajouté au hidden avant la LayerNorm finale, puis
 * logits = LN(hidden) @ wte^T. Singleton, un seul propriétaire.
 * orbe_engram_reset() est appelé par transformer_reset(). */
/* 24/12 : la table (384 Kio) reste en flash, une ligne de 96 octets lue par jeton ; seul le reste est en PSRAM. */
#include <stdbool.h>
#include <stdint.h>
typedef struct { float s_table, s_gw, s_gb, s_proj; int8_t gw[96 * 96], gb[96], proj[96 * 96]; } eng_reste_t;
#define ENG_TABLE_OFF 16u
#define ENG_SUITE_OFF (16u + 4096u * 96u)
extern const eng_reste_t *eng_r;
extern bool (*eng_ligne)(unsigned idx, int8_t out[96]);
extern const float *(*eng_appris)(unsigned idx);
void orbe_engram_reset(void);
/* Ajoute la contribution Engram du token tok au hidden (D = 96) :
 *   emb  = table[hash(3 derniers tokens)]
 *   gate = sigmoid(hidden @ gate_W + gate_b)
 *   hidden += (gate * emb) @ proj
 * Sans effet tant que moins de 3 tokens ont été vus depuis le dernier reset
 * (fenêtre incomplète), comme engram_lookup côté Python (vecteur nul).
 * Retourne 0, ou -1 si hidden == NULL ou tok hors [0, 1024). */
int orbe_engram_step(int tok, float *hidden);
unsigned orbe_engram_dim(void);
unsigned orbe_engram_vocab(void);
