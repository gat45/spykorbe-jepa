/* muse_stats_tile.c 23/12 — page « Mesures » : processeurs, mémoires, apprentissage du JEPA, neurones,
 * modèle de langage, voix, température, batterie, Wi-Fi. Lecture seule. Rien n'est redessiné tant que la
 * page n'est pas à l'écran ; visible, seuls les textes et barres changés le sont, une fois par seconde.
 * Montserrat n'a pas les lettres accentuées : les mots affichés ici n'en ont pas besoin.
 * 24/12 : deux vues, on passe de l'une à l'autre en touchant le titre ou le texte du bas. La 2e, « SAVOIR » : place
 * libre dans les 32 Mo, taille des modèles, part apprise par axe (JEPA, écoute, goûts, leçons de Muse, neurones, LLM),
 * et l'interrupteur du mode prof. */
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
/* 2e vue */
enum { A_FLASH, A_MODELE, A_JEPA, A_ECOUTE, A_MIEN, A_EXAM, A_GOUT, A_PROF, A_SNN, A_LIENS, A_LLM, A_LETTRES, A_SAVOIR, A_N };
static const char *const ANOMS[A_N] = {"Flash", "Modeles", "JEPA", "Ecoute", "Miennes", "Examen", "Gouts", "Prof", "Neurones", "Liens", "LLM", "Lettres", "Savoir"};
/* 24/12 : tes demandes, l'examen de Muse, les liens trouvés, l'état du LLM (main/ecoute.c, avatar/liens.h, main/llm) */
__attribute__((weak)) unsigned bleu_demandes_miennes(unsigned *a) { if (a) *a = 0; return 0; }
__attribute__((weak)) void bleu_exam_score(unsigned *n, unsigned *j, unsigned *f, unsigned *r) { *n = *j = *f = *r = 0; }
__attribute__((weak)) unsigned orb_liens_n(unsigned *e) { if (e) *e = 0; return 0; }
/* 24/12 soir : le modèle par lettres (main/lettres.c), les fiches de savoir, la voix choisie (main/voix.c) */
__attribute__((weak)) bool lettres_info(float *ls, int *ctx, unsigned *ko) { *ls = 0; *ctx = 0; *ko = 0; return false; }
__attribute__((weak)) int savoir_n(void) { return 0; }
__attribute__((weak)) void bleu_timbre(unsigned r, unsigned *e, unsigned *p) { (void)r; *e = 100; *p = 100; }
static lv_obj_t *s_vue[2], *s_titre, *s_abar[A_N], *s_aval[A_N], *s_atxt, *s_prof, *s_prof_lbl;
static int s_vue_n, s_prof_shown = -1;
static int64_t s_flash_us;
static bleu_flash_t s_fl;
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
__attribute__((weak)) void bleu_flash_bilan(bleu_flash_t *f) { memset(f, 0, sizeof *f); }
__attribute__((weak)) void bleu_ecoute_axes(unsigned *a, unsigned *b, unsigned *c, unsigned *d, unsigned *e) { *a = *b = *c = *d = *e = 0; }
__attribute__((weak)) void bleu_gout_axes(unsigned *v, unsigned *n) { *v = *n = 0; }
__attribute__((weak)) bool bleu_prof_actif(void) { return false; }
__attribute__((weak)) void bleu_prof_change(bool on) { (void)on; }
static void vue_cb(lv_event_t *e)
{
    (void)e;
    s_vue_n ^= 1;
    lv_obj_add_flag(s_vue[!s_vue_n], LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(s_vue[s_vue_n], LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_titre, s_vue_n ? "SAVOIR  2/2" : "MESURES  1/2");
    s_next_us = 0; s_flash_us = 0;
}
static void prof_cb(lv_event_t *e) { (void)e; bleu_prof_change(!bleu_prof_actif()); s_next_us = 0; }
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

static lv_obj_t *s_par;   /* où label() et barre() créent */
static lv_obj_t *label(const lv_font_t *f, uint32_t col, int x, int y, int w, lv_text_align_t al)
{
    lv_obj_t *l = lv_label_create(s_par);
    lv_obj_set_style_text_font(l, f, 0);
    muse_theme_set_style_text_color(l, lv_color_hex(col), 0);
    lv_obj_set_style_text_align(l, al, 0);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, "");
    return l;
}

static lv_obj_t *barre(int y, uint32_t col)
{
    lv_obj_t *b = lv_bar_create(s_par);
    lv_obj_set_size(b, 92, 10);
    lv_obj_set_pos(b, 162, y + 8);
    lv_bar_set_range(b, 0, 100);
    muse_theme_set_style_bg_color(b, lv_color_hex(COL_FOND), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    muse_theme_set_style_bg_color(b, lv_color_hex(col), LV_PART_INDICATOR);
    return b;
}
static lv_obj_t *vue(void)   /* calque plein écran, transparent, qui ne prend ni les touches ni le défilement */
{
    lv_obj_t *v = lv_obj_create(s_tile);
    lv_obj_remove_style_all(v);
    lv_obj_set_size(v, LV_PCT(100), LV_PCT(100));
    lv_obj_remove_flag(v, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return v;
}
static lv_obj_t *bouton(int y, lv_event_cb_t cb, lv_obj_t **lbl)
{
    lv_obj_t *b = lv_button_create(s_par);
    lv_obj_set_size(b, 170, 34);
    lv_obj_set_pos(b, 148, y);
    lv_obj_set_style_radius(b, 17, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    *lbl = lv_label_create(b);
    lv_obj_set_style_text_font(*lbl, &lv_font_montserrat_16, 0);
    lv_obj_center(*lbl);
    return b;
}
static void touchable(lv_obj_t *o) { lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); lv_obj_set_ext_click_area(o, 12); lv_obj_add_event_cb(o, vue_cb, LV_EVENT_CLICKED, NULL); }

void muse_stats_tile_build(lv_obj_t *tv, int col)
{
    s_tile = lv_tileview_add_tile(tv, col, 0, LV_DIR_HOR);
    muse_theme_set_style_bg_color(s_tile, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_tile, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(s_tile, LV_SCROLLBAR_MODE_OFF);
    /* Écran rond de 466 : colonne de 320 px centrée, dans le cercle de y = 70 à y = 400. */
    s_par = s_tile;
    s_titre = label(&lv_font_unscii_16, COL_TITRE, 73, 42, 320, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(s_titre, "MESURES  1/2");
    touchable(s_titre);
    s_vue[0] = s_par = vue();
    for (int i = 0; i < L_N; i++) {
        int y = 72 + i * 28;
        lv_label_set_text(label(&lv_font_montserrat_20, COL_TEXTE, 73, y, 84, LV_TEXT_ALIGN_LEFT), NOMS[i]);
        s_bar[i] = barre(y, i == L_APPRIS ? COL_APPRIS : COL_BARRE);
        s_val[i] = label(&lv_font_montserrat_16, COL_TEXTE, 262, y + 2, 138, LV_TEXT_ALIGN_LEFT);
    }
    s_chart = lv_chart_create(s_par);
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
    touchable(s_txt);
    /* Interrupteur Muse : coupée, le Bleu répond seul, avec sa voix locale (main/voix.c). */
    s_muse = bouton(376, muse_cb, &s_muse_lbl);
    /* 2e vue : SAVOIR */
    s_vue[1] = s_par = vue();
    lv_obj_add_flag(s_vue[1], LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < A_N; i++) {
        int y = 64 + i * 19;   /* 13 lignes */
        lv_label_set_text(label(&lv_font_montserrat_16, COL_TEXTE, 73, y + 2, 88, LV_TEXT_ALIGN_LEFT), ANOMS[i]);
        s_abar[i] = barre(y, i < A_JEPA ? COL_BARRE : COL_APPRIS);
        s_aval[i] = label(&lv_font_montserrat_16, COL_TEXTE, 262, y + 2, 138, LV_TEXT_ALIGN_LEFT);
    }
    s_atxt = label(&lv_font_montserrat_16, COL_TEXTE, 73, 318, 320, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_style_text_line_space(s_atxt, 2, 0);
    touchable(s_atxt);
    s_prof = bouton(376, prof_cb, &s_prof_lbl);
}

lv_obj_t *muse_stats_tile(void) { return s_tile; }

static void put(lv_obj_t *l, const char *s) { if (strcmp(lv_label_get_text(l), s)) lv_label_set_text(l, s); }
static int borne(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

static void mo(char *o, size_t n, uint32_t oct) { unsigned d = (unsigned)((oct * 10ull + 524288) >> 20); snprintf(o, n, "%u.%u", d / 10, d % 10); }
static void ligne(int i, int pct, const char *v) { lv_bar_set_value(s_abar[i], borne(pct), LV_ANIM_OFF); put(s_aval[i], v); }
static void savoir(const bleu_stats_t *s, int64_t now)
{
    char b[200], x[12], y[12], z[12];
    if (now >= s_flash_us) { bleu_flash_bilan(&s_fl); s_flash_us = now + 10000000; }   /* relu toutes les 10 s */
    const bleu_flash_t *f = &s_fl;
    mo(x, sizeof x, f->puce - f->occupe);
    snprintf(b, sizeof b, "%s Mo libres", x); ligne(A_FLASH, f->puce ? (int)(100ull * f->occupe / f->puce) : 0, b);
    mo(x, sizeof x, f->llm); mo(y, sizeof y, f->voix);
    snprintf(b, sizeof b, "%s + %s Mo", x, y); ligne(A_MODELE, f->packs_place ? (int)(100ull * f->packs / f->packs_place) : 0, b);
    if (s->jepa) snprintf(b, sizeof b, "%+d %%", s->gain_pm / 10); else snprintf(b, sizeof b, "coupe");
    ligne(A_JEPA, s->jepa ? s->gain_pm / 10 : 0, b);
    unsigned dok, dn, pa, pv, ph, gv, gn; bleu_ecoute_axes(&dok, &dn, &pa, &pv, &ph); bleu_gout_axes(&gv, &gn);
    snprintf(b, sizeof b, "%u / %u", dok, dn); ligne(A_ECOUTE, dn ? (int)(100 * dok / dn) : 0, b);
    snprintf(b, sizeof b, "%u / %u", gv, gn); ligne(A_GOUT, gn ? (int)(100 * gv / gn) : 0, b);
    bool pr = bleu_prof_actif();
    if (pr) snprintf(b, sizeof b, "%u / %u", pa, pv); else snprintf(b, sizeof b, "coupe");
    ligne(A_PROF, pr && pv ? (int)(100 * pa / pv) : 0, b);
    int g = s->plafond > s->base ? (int)(100 * ((int)s->neurones - (int)s->base) / (int)(s->plafond - s->base)) : 0;
    snprintf(b, sizeof b, "%u", s->neurones); ligne(A_SNN, g, b);
    unsigned ma, mn = bleu_demandes_miennes(&ma);
    snprintf(b, sizeof b, "%u / %u (32)", ma, mn); ligne(A_MIEN, mn ? (int)(100 * ma / mn) : 0, b);
    unsigned en, ej, ef, er; bleu_exam_score(&en, &ej, &ef, &er);
    if (en) snprintf(b, sizeof b, "%u / %u justes", ej, en); else snprintf(b, sizeof b, "pas passe");
    ligne(A_EXAM, en ? (int)(100 * ej / en) : 0, b);
    unsigned le, ln = orb_liens_n(&le);
    snprintf(b, sizeof b, "%u nets / %u s", ln, le); ligne(A_LIENS, le >= 600 ? 100 : (int)(le / 6), b);
    float js; int eg, ch; bleu_llm_info(&js, &eg, &ch);
    if (!ch) snprintf(b, sizeof b, "pas charge");
    else if (js > 0) snprintf(b, sizeof b, "%.0f jet/s%s", js, eg ? " +Engram" : "");
    else snprintf(b, sizeof b, "pret%s", eg ? " +Engram" : "");
    ligne(A_LLM, ch ? 100 : 0, b);
    float ls; int lc; unsigned lk;
    if (lettres_info(&ls, &lc, &lk)) {
        if (ls > 0) snprintf(b, sizeof b, "%.1f l/s, ctx %d", ls, lc); else snprintf(b, sizeof b, "pret, 3.0 Mo");
        ligne(A_LETTRES, ls > 0 ? (int)(ls * 5) : 100, b);
    } else ligne(A_LETTRES, 0, "absent");
    int sn = savoir_n(); snprintf(b, sizeof b, "%d fiches", sn); ligne(A_SAVOIR, sn ? 100 : 0, b);
    mo(x, sizeof x, f->app); mo(y, sizeof y, f->packs_place - f->packs); mo(z, sizeof z, f->fichiers);
    unsigned te, tp; bleu_timbre(1, &te, &tp);
    snprintf(b, sizeof b, "Appli %s Mo  modeles libres %s Mo\nNVS %u %%  voix du Bleu %u Hz",
             x, y, f->nvs_total ? (unsigned)(100ull * f->nvs / f->nvs_total) : 0u, 200 * tp / te); (void)z; (void)ph;
    put(s_atxt, b);
    if (pr != s_prof_shown) {
        s_prof_shown = pr;
        lv_label_set_text(s_prof_lbl, pr ? "Prof Muse : oui" : "Prof Muse : non");
        muse_theme_set_style_bg_color(s_prof, lv_color_hex(pr ? COL_APPRIS : 0x3a3550), 0);
    }
}

void muse_stats_tile_tick(bool visible)
{
    int64_t now = esp_timer_get_time();
    if (!s_tile || !visible) { s_next_us = 0; return; }
    if (now < s_next_us) return;
    s_next_us = now + 1000000;
    bleu_stats_t s;
    bleu_stats_get(&s);
    char b[256];
    if (s_vue_n) { savoir(&s, now); return; }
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
