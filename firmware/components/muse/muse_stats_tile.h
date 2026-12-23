/* muse_stats_tile.h 23/12 — page « Mesures » du Bleu (1.75C), entre le visage et les Réglages. */
#pragma once
#include <stdbool.h>
#include "lvgl.h"
/* Tâche LVGL seulement. */
void muse_stats_tile_build(lv_obj_t *tileview, int col);
lv_obj_t *muse_stats_tile(void);
void muse_stats_tile_tick(bool visible);   /* à chaque image ; relit les mesures une fois par seconde */
