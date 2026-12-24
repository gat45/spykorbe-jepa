/* bleu_pack.h 23/12 — modèles rangés en flash hors de l'application (outils/experts/export_experts.py). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
bool bleu_pack_a(const char *nom);   /* présent dans le pack */
void *bleu_pack_load(const char *nom, size_t taille);   /* copie en PSRAM, CRC vérifié ; heap_caps_free ; taille 0 = libre */
const void *bleu_pack_map(const char *nom, uint32_t *handle);   /* lecture directe : seulement sous bleu_flash_lock */
void bleu_pack_unmap(uint32_t handle);
/* Où se trouve une entrée ; le contenu a été relu en entier et son CRC est bon. */
bool bleu_pack_ou(const char *nom, size_t taille, const void **partition, uint32_t *off);
uint32_t bleu_pack_taille(const char *nom);   /* 0 si absent */
bool bleu_pack_lire(const char *nom, uint32_t off, void *buf, uint32_t n);   /* lecture par morceaux, sans verrou à tenir */
/* L'application tourne depuis la PSRAM : ESP-IDF ne coupe donc pas le cache quand la flash est écrite, et une
 * lecture directe au même moment rendrait des données fausses. Ce verrou est celui des écritures : tant qu'il est
 * tenu, le journal et la NVS attendent. Le tenir quelques ms, et n'appeler aucune fonction flash dedans. */
void bleu_flash_lock(void);
void bleu_flash_unlock(void);
bool bleu_pack_console(const char *line);
