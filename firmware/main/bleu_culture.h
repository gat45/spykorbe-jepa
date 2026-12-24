/* bleu_culture.h 24/12 — références de comiques et de musique 80-90-2000, choisies par l'aiguilleur (bleu.c). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef struct { const char *famille, *humeur; float p_famille, p_humeur, jepa, faces, monde, snn; bool snn_vote; } bleu_ref_t;
bool bleu_culture(unsigned reg, int genre, int dec, const char *sujet, bool gout, char *o, size_t cap, bleu_ref_t *r);
