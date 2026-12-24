/* bleu_outils.h 24/12 — les outils que Muse peut appeler pour interroger l'agent local (Link, evergost_link.inc). */
#pragma once
#include <stdbool.h>
#include "cJSON.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { const char *nom, *desc, *param[4], *aide[4]; } bleu_outil_t;
extern const bleu_outil_t bleu_outils[];
extern const int bleu_outils_n;
bool bleu_outil_connu(const char *nom);
cJSON *bleu_outil(const char *nom, const cJSON *params);   /* {ok, payload|error}, à libérer ; tout sauf bleu.llm, immédiat */
/* Vrai : fin(ctx, résultat) sera appelé depuis la tâche du modèle. Faux : *err dit pourquoi. */
bool bleu_outil_llm(const cJSON *params, void (*fin)(void *ctx, cJSON *result), void *ctx, cJSON **err);
#ifdef __cplusplus
}
#endif
