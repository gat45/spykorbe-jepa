#pragma once
#include <stddef.h>
/* Singleton, one task owner; step commits position only on success.
 * Last logits valid after a successful step until next step/reset/deinit. */
int transformer_init(void);
void transformer_reset(void);
void transformer_deinit(void);
unsigned transformer_position(void);
unsigned transformer_capacity(void);
unsigned transformer_vocab_size(void);
size_t transformer_state_bytes(void);
const float *transformer_logits(void);
int transformer_step(int tok);
