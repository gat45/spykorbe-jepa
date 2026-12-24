/* muse_stats_tile.c 23/12 — page « Mesures » : processeurs, mémoires, apprentissage du JEPA, neurones,
 * modèle de langage, voix, température, batterie, Wi-Fi. Lecture seule. Rien n'est redessiné tant que la
 * page n'est pas à l'écran ; visible, seuls les textes et barres changés le sont, une fois par seconde.
 * Montserrat n'a pas les lettres accentuées : les mots affichés ici n'en ont pas besoin. */
#include "muse_stats_tile.h"
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "muse_theme_lvgl.h"
#include "muse_ui.h"
#include "bleu_stats.h"

#define COL_TITRE 0x8b84a8
#define COL_TEXTE 0xd8d2ff
#define COL_BARRE 0xa77dff
#define COL_FOND 0x2a2540
#define COL_APPRIS 0x5ad1a0
enum { L_C0, L_C1, L_RAM, L_PSRAM, L_APPRIS, L_N };
static const char *const NOMS[L_N] = {"Coeur 0", "Coeur 1", "RAM", "PSRAM", "Appris"};
static lv_obj_t *s_tile, *s_bar[L_N], *s_val[L_N], *s_chart, *s_txt;
static lv_chart_series_t *s_ser;
static lv_obj_t *s_muse, *s_muse_lbl;
static int s_muse_shown = -1;
static int64_t s_next_us;
static int s_hist_n = -1, s_hist_last;

__attribute__((weak)) void bleu_stats_get(bleu_stats_t *s) { memset(s, 0, sizeof *s); s->cpu[0] = s->cpu[1] = s->temp_c = -1; }
__attribute__((weak)) void bleu_llm_info(float *j, int *e, int *c) { *j = 0; *e = 0; *c = 0; }
__attribute__((weak)) int bleu_voix_info(void) { return 0; }
__attribute__((weak)) bool bleu_muse_active(void) { return true; }
__attribute__((weak)) void bleu_muse_change(bool on) { (void)on; }
__attribute__((weak)) void bleu_muse_par(const char *qui) { (void)qui; }
__attribute__((weak)) bool bleu_duo(void) { return false; }
__attribute__((weak)) void bleu_duo_change(bool on) { (void)on; }
/* Muse -> Muse + Bleu -> Bleu seul -> Muse */
static void muse_cb(lv_event_t *e)
{
    (void)e;
    bleu_muse_par("bouton de la page Mesures");
    if (!bleu_muse_active()) { bleu_duo_change(false); bleu_muse_change(true); }
    else if (!bleu_duo()) bleu_duo_change(true);
    else { bleu_duo_change(false); bleu_muse_change(false); }
    s_next_us = 0;
}

static lv_obj_t *label(const lv_font_t *f, uint32_t col, int x, int y, int w, lv_text_align_t al)
{
    lv_obj_t *l = lv_label_create(s_tile);
    lv_obj_set_style_text_font(l, f, 0);
    muse_theme_set_style_text_color(l, lv_color_hex(col), 0);
    lv_obj_set_style_text_align(l, al, 0);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, "");
    return l;
}

void muse_stats_tile_build(lv_obj_t *tv, int col)
{
    s_tile = lv_tileview_add_tile(tv, col, 0, LV_DIR_HOR);
    muse_theme_set_style_bg_color(s_tile, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_tile, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(s_tile, LV_SCROLLBAR_MODE_OFF);
    /* Écran rond de 466 : colonne de 320 px centrée, dans le cercle de y = 70 à y = 400. */
    lv_obj_t *t = label(&lv_font_unscii_16, COL_TITRE, 73, 42, 320, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(t, "MESURES");
    for (int i = 0; i < L_N; i++) {
        int y = 72 + i * 28;
        lv_label_set_text(label(&lv_font_montserrat_20, COL_TEXTE, 73, y, 84, LV_TEXT_ALIGN_LEFT), NOMS[i]);
        s_bar[i] = lv_bar_create(s_tile);
        lv_obj_set_size(s_bar[i], 92, 10);
        lv_obj_set_pos(s_bar[i], 162, y + 8);
        lv_bar_set_range(s_bar[i], 0, 100);
        muse_theme_set_style_bg_color(s_bar[i], lv_color_hex(COL_FOND), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_bar[i], LV_OPA_COVER, LV_PART_MAIN);
        muse_theme_set_style_bg_color(s_bar[i], lv_color_hex(i == L_APPRIS ? COL_APPRIS : COL_BARRE), LV_PART_INDICATOR);
        s_val[i] = label(&lv_font_montserrat_16, COL_TEXTE, 262, y + 2, 138, LV_TEXT_ALIGN_LEFT);
    }
    s_chart = lv_chart_create(s_tile);
    lv_obj_remove_style_all(s_chart);
    lv_obj_set_size(s_chart, 320, 50);
    lv_obj_set_pos(s_chart, 73, 216);
    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, BLEU_HIST);
    lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, -20, 100);
    lv_chart_set_div_line_count(s_chart, 0, 0);
    muse_theme_set_style_bg_color(s_chart, lv_color_hex(0x14111f), 0);
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_chart, 6, 0);
    lv_obj_set_style_pad_all(s_chart, 4, 0);
    lv_obj_set_style_line_width(s_chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_size(s_chart, 0, 0, LV_PART_INDICATOR);
    lv_obj_remove_flag(s_chart, LV_OBJ_FLAG_CLICKABLE);
    s_ser = lv_chart_add_series(s_chart, lv_color_hex(COL_APPRIS), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_value(s_chart, s_ser, LV_CHART_POINT_NONE);
    s_txt = label(&lv_font_montserrat_16, COL_TEXTE, 73, 272, 320, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_style_text_line_space(s_txt, 2, 0);
    /* Interrupteur Muse : coupée, le Bleu répond seul, avec sa voix locale (main/voix.c). */
    s_muse = lv_button_create(s_tile);
    lv_obj_set_size(s_muse, 170, 34);
    lv_obj_set_pos(s_muse, 148, 376);
    lv_obj_set_style_radius(s_muse, 17, 0);
    lv_obj_set_style_shadow_width(s_muse, 0, 0);
    lv_obj_add_event_cb(s_muse, muse_cb, LV_EVENT_CLICKED, NULL);
    s_muse_lbl = lv_label_create(s_muse);
    lv_obj_set_style_text_font(s_muse_lbl, &lv_font_montserrat_16, 0);
    lv_obj_center(s_muse_lbl);
}

lv_obj_t *muse_stats_tile(void) { return s_tile; }

static void put(lv_obj_t *l, const char *s) { if (strcmp(lv_label_get_text(l), s)) lv_label_set_text(l, s); }
static int borne(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

void muse_stats_tile_tick(bool visible)
{
    int64_t now = esp_timer_get_time();
    if (!s_tile || !visible) { s_next_us = 0; return; }
    if (now < s_next_us) return;
    s_next_us = now + 1000000;
    bleu_stats_t s;
    bleu_stats_get(&s);
    char b[256];
    for (int c = 0; c < 2; c++) {   /* cette page arrête l'Orbe : sa charge à lui est rappelée à côté */
        lv_bar_set_value(s_bar[L_C0 + c], borne(s.cpu[c]), LV_ANIM_OFF);
        if (s.cpu[c] < 0) snprintf(b, sizeof b, "--");
        else if (s.cpu_orbe[c] < 0) snprintf(b, sizeof b, "%d %%", s.cpu[c]);
        else snprintf(b, sizeof b, "%d %%  orbe %d", s.cpu[c], s.cpu_orbe[c]);
        put(s_val[L_C0 + c], b);
    }
    int up = s.int_total_kb ? 100 - 100 * s.int_kb / s.int_total_kb : 0;
    lv_bar_set_value(s_bar[L_RAM], borne(up), LV_ANIM_OFF);
    snprintf(b, sizeof b, "%d %%  %d Ko", up, s.int_kb); put(s_val[L_RAM], b);
    up = s.psram_total_kb ? 100 - 100 * s.psram_kb / s.psram_total_kb : 0;
    lv_bar_set_value(s_bar[L_PSRAM], borne(up), LV_ANIM_OFF);
    snprintf(b, sizeof b, "%d %%  %d Ko", up, s.psram_kb); put(s_val[L_PSRAM], b);
    lv_bar_set_value(s_bar[L_APPRIS], s.jepa ? borne(s.gain_pm / 10) : 0, LV_ANIM_OFF);
    if (s.jepa) snprintf(b, sizeof b, "%+d %%", s.gain_pm / 10); else snprintf(b, sizeof b, "coupe");
    put(s_val[L_APPRIS], b);
    int last = s.n_hist ? s.hist[s.n_hist - 1] : 0;
    if (s.n_hist != s_hist_n || last != s_hist_last) {
        s_hist_n = s.n_hist; s_hist_last = last;
        for (int i = 0; i < BLEU_HIST; i++) {
            int k = i - (BLEU_HIST - s.n_hist);
            lv_chart_set_value_by_id(s_chart, s_ser, i, k < 0 ? LV_CHART_POINT_NONE : s.hist[k] / 10 < -20 ? -20 : s.hist[k] / 10);
        }
        lv_chart_refresh(s_chart);
    }
    float js; int eng, charge; bleu_llm_info(&js, &eng, &charge);
    int v = bleu_voix_info();
    unsigned up_s = (unsigned)(now / 1000000);
    char t[16] = "--", ba[16] = "--", wi[20] = "non", ll[24];
    if (s.temp_c >= 0) snprintf(t, sizeof t, "%d\u00b0C", s.temp_c);
    if (s.batt_mv) snprintf(ba, sizeof ba, "%d.%02d V", s.batt_mv / 1000, s.batt_mv % 1000 / 10);
    if (s.rssi) snprintf(wi, sizeof wi, "%d dBm", s.rssi);
    if (js > 0) snprintf(ll, sizeof ll, "%d.%d jetons/s", (int)js, (int)(js * 10) % 10); else snprintf(ll, sizeof ll, "%s", charge ? "pret" : "absent");
    snprintf(b, sizeof b, "%u neurones (base %u)  %u pas\nLLM %s  Engram %s\nVoix %s  Wi-Fi %s\n%s  %s  actif %u h %02u",
             s.neurones, s.base, s.pas, ll, eng ? "oui" : "non", v == 2 ? "parle" : v ? "locale" : "absente", wi, t, ba,
             up_s / 3600, up_s / 60 % 60);
    put(s_txt, b);
    int on = !bleu_muse_active() ? 0 : bleu_duo() ? 2 : 1;
    if (on != s_muse_shown) {
        s_muse_shown = on;
        lv_label_set_text(s_muse_lbl, on == 2 ? "Muse + Bleu" : on ? "Muse" : "Bleu seul");
        muse_theme_set_style_bg_color(s_muse, lv_color_hex(on ? COL_BARRE : 0x3a3550), 0);
    }
}
