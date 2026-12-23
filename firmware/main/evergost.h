#ifndef EVERGOST_H
#define EVERGOST_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {const char *id,*category,*context,*text;} eg_answer_t;
/* Independent rotations. Reseed with zero at the start of a session. */
typedef struct {
    uint16_t ref_cursor, personal_cursor, reply_cursor;
    uint8_t joke_cursor, cult_cursor, clin_cursor, blue_cursor;
    uint8_t perso;        /* 0 neutre, 1 « le bleu », 2 « Spykorbe » */
    uint8_t perso_cursor; /* rotation des répliques du registre actif */
} eg_state_t;
/* Only returns immutable corpus data. No side effects outside cursor update. */
bool eg_consult(eg_state_t *state,const char *kind,const char *key,eg_answer_t *out);
size_t eg_reply_count(void);
size_t eg_cult_joke_count(void);
size_t eg_clin_count(void);
size_t eg_reference_count(void);
#endif
