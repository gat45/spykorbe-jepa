#pragma once
#include <stddef.h>

/* Encode du texte UTF-8 en IDs du tokenizer BPE 1024 du modèle P4.
 * Même découpage et mêmes fusions que lang-fr/bpe.py:encode (merges
 * ordonnées, 256 octets de base + 768 fusions). Écrit au plus cap IDs.
 * Retourne le nombre d'IDs écrits, ou SIZE_MAX si text == NULL, si len > 0
 * avec ids == NULL, ou si la sortie ne tient pas dans cap. */
size_t orbe_encode(const char *text, size_t len, int *out_ids, size_t cap);
