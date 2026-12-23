#pragma once
#include <stddef.h>

/* Décode des IDs du tokenizer BPE 1024 en UTF-8 (sans BPE dynamique).
 * Écrit au plus cap-1 octets plus le nul. Retourne le nombre d'octets écrits,
 * ou SIZE_MAX si un ID est invalide ou si la sortie ne tient pas dans cap. */
size_t orbe_detokenize(const int *ids, int n, char *out, size_t cap);
