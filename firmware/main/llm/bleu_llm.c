/* bleu_llm.c 23/12 — modèle de langage français de la P4 (Transformer V1024 d96 L3 ctx64, Q8,
 * 327 k paramètres) + Engram (n-gram 3, 411 k paramètres, Q8), porté sur la 1.75C.
 * Poids dans le pack en flash (bleu_pack.h), hors de l'application : le Transformer est copié en PSRAM (~330 Kio) avec l'état
 * KV (~150 Kio), la table Engram reste en flash (24/12 : avec Muse connectée il ne reste que ~740 Kio), au premier usage, rendus par llm.free ou quand la voix a besoin de la place.
 * Console : >llm.check (vecteurs de référence Python, sans Engram), >llm.bench, >llm.gen=<texte>,
 * >llm.engram=on|off, >llm.free. 
 * >llm.dis ou la demande « raconte » : une histoire courte, dite par la voix locale (llm_conte.h). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdatomic.h>
#include "transformer_step.h"
#include "orbe_bpe.h"
#include "orbe_text.h"
#include "transformer_vectors.h"
#include "llm_poids.h"
#include "bleu_pack.h"
#include "llm_conte.h"
#include "../voix.h"
#include "esp_log.h"
#include "esp_random.h"
#include "muse_state.h"
extern int transformer_engram_on;
#include "esp_partition.h"
#include "orbe_engram.h"
void transformer_bind(const tr_poids_t *p);
static float s_js;   /* derniers jetons/s mesurés */
static const void *s_ep; static uint32_t s_eo;
static bool ligne_flash(unsigned i, int8_t o[96]) { return esp_partition_read(s_ep, s_eo + ENG_TABLE_OFF + i * 96u, o, 96) == ESP_OK; }
static bool llm_charge(void) {
    if (!tr_p) transformer_bind(bleu_pack_load("transformer", sizeof(tr_poids_t)));
    if (tr_p && !eng_r && bleu_pack_ou("engram", sizeof(eng_poids_t), &s_ep, &s_eo)) {
        eng_reste_t *r = heap_caps_malloc(sizeof *r, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (r && esp_partition_read(s_ep, s_eo, r, 16) == ESP_OK && esp_partition_read(s_ep, s_eo + ENG_SUITE_OFF, r->gw, sizeof *r - 16) == ESP_OK) { eng_r = r; eng_ligne = ligne_flash; }
        else heap_caps_free(r);
    }
    return tr_p && eng_r && !transformer_init();
}
static void llm_libere(void) {
    transformer_deinit();
    heap_caps_free((void *)eng_r); eng_r = NULL;
    const void *p = tr_p; transformer_bind(NULL); heap_caps_free((void *)p);
}
void bleu_llm_info(float *j, int *e, int *c) { *j = s_js; *e = transformer_engram_on; *c = tr_p != NULL || s_js > 0; }

static int argmax(const float *l, unsigned n) { unsigned b = 0; for (unsigned i = 1; i < n; i++) if (l[i] > l[b]) b = i; return (int)b; }

static void llm_check(void) {
    int e = transformer_engram_on; transformer_engram_on = 0;
    if (!llm_charge()) { printf("@llm check erreur=init\n"); transformer_engram_on = e; return; }
    transformer_reset();
    int ok = 0; float maxd = 0; int64_t t0 = esp_timer_get_time();
    for (int i = 0; i < TR_NIN; i++) {
        if (transformer_step(TR_TEST_INPUT[i])) { printf("@llm check erreur=step%d\n", i); transformer_engram_on = e; return; }
        ok += argmax(transformer_logits(), transformer_vocab_size()) == TR_TEST_EXPECTED[i];
    }
    const float *l = transformer_logits();
    for (unsigned i = 0; i < 1024; i++) { float d = fabsf(l[i] - TR_TEST_LOGITS[i]); if (d > maxd) maxd = d; }
    int64_t dt = esp_timer_get_time() - t0;
    printf("@llm check jetons_ok=%d/%d ecart_max_logits=%.2e us_par_jeton=%lld\n", ok, TR_NIN, maxd, (long long)(dt / TR_NIN));
    transformer_engram_on = e; transformer_reset();
}
static void llm_gen(const char *txt, int n_out) {
    if (!llm_charge()) { printf("@llm gen erreur=init\n"); return; }
    transformer_reset();
    static int ids[64]; size_t n = orbe_encode(txt, strlen(txt), ids, 32);
    if (!n) { printf("@llm gen erreur=encodage\n"); return; }
    int64_t t0 = esp_timer_get_time();
    for (size_t i = 0; i < n; i++) if (transformer_step(ids[i])) { printf("@llm gen erreur=step\n"); return; }
    int64_t t1 = esp_timer_get_time(); int m = 0;
    while (m < n_out && n + m < transformer_capacity()) {
        int t = argmax(transformer_logits(), transformer_vocab_size()); ids[n + m++] = t;
        if (transformer_step(t)) break;
    }
    int64_t t2 = esp_timer_get_time();
    if (m) s_js = m * 1e6f / (float)(t2 - t1);
    static char out[512]; orbe_detokenize(ids, (int)(n + m), out, sizeof out);
    for (char *c = out; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    printf("@llm gen engram=%d jetons_entree=%u jetons_sortie=%d us_entree=%lld jetons_par_s=%.1f texte=%s\n",
           transformer_engram_on, (unsigned)n, m, (long long)(t1 - t0), m ? m * 1e6 / (double)(t2 - t1) : 0, out);
}
/* Le modèle parle : histoire, puis mémoire rendue (PicoTTS en a besoin), puis voix. Un appui sur la touche l'interrompt. */
static volatile int s_dis_reg = 1;
static float c_alea(void) { return (esp_random() >> 8) / 16777216.f; }
static bool c_stop(void) { return muse_state_mode(NULL) != MUSE_MODE_IDLE || !bleu_voix_active() || bleu_ecoute_force(); }
extern const char *bleu_phrase_libre(unsigned reg);
static void llm_dis(void) {
    static char o[340]; int j = 0;
    int64_t t0 = esp_timer_get_time();
    bool pret = llm_charge(), ok = pret && conte(CONTE_DEBUT[esp_random() % CONTE_N], c_alea, c_stop, o, sizeof o, &j);
    int64_t dt = esp_timer_get_time() - t0;
    if (j) s_js = j * 1e6f / (float)dt;
    llm_libere();
    if (c_stop()) { ESP_LOGI("llm", "histoire interrompue"); return; }
    for (int i = 0; i < 800 && bleu_voix_occupee(); i++) vTaskDelay(pdMS_TO_TICKS(10));
    bool dit = bleu_dire_reg((unsigned)s_dis_reg, ok ? o : bleu_phrase_libre((unsigned)s_dis_reg));
    ESP_LOGI("llm", "%s, %d jetons en %lld ms, voix %s : %s", ok ? "histoire" : pret ? "histoire ratee, phrase du repertoire" : "memoire insuffisante, phrase du repertoire",
             j, (long long)(dt / 1000), dit ? "ok" : "refusee", ok ? o : "-");
}
/* Pour Muse (bleu_outils.c) : écrit la suite d'un début, sans parler. Muse est justement en train de travailler : on ne s'arrête qu'au bout de 20 s. */
static int64_t s_fin_us;
static bool c_trop(void) { return esp_timer_get_time() > s_fin_us; }
static void (*s_dem_fin)(void *ctx, const char *txt, int jetons, int ms); static void *s_dem_ctx; static char s_dem_debut[128];
static void llm_demande(void) {
    static char o[400]; int j = 0;
    int64_t t0 = esp_timer_get_time(); s_fin_us = t0 + 20000000;
    bool pret = llm_charge(), ok = pret && conte(s_dem_debut[0] ? s_dem_debut : CONTE_DEBUT[esp_random() % CONTE_N], c_alea, c_trop, o, sizeof o, &j);
    int ms = (int)((esp_timer_get_time() - t0) / 1000);
    if (ok && ms) s_js = j * 1000.f / ms;
    ESP_LOGI("llm", "demande de Muse : %s, %d jetons en %d ms, psram libre %u Kio", ok ? "ok" : pret ? "rien de dicible" : "memoire insuffisante", j, ms, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    llm_libere();
    s_dem_fin(s_dem_ctx, ok ? o : NULL, j, pret ? ms : -1);
}
static bool llm_run(const char *line) {
    if (!strcmp(line, "llm.demande")) { if (s_dem_fin) { llm_demande(); s_dem_fin = NULL; } return true; }
    if (!strcmp(line, "llm.dis")) { llm_dis(); return true; }
    if (!strcmp(line, "llm.check")) { llm_check(); return true; }
    if (!strcmp(line, "llm.bench")) {
        for (int e = 0; e < 2; e++) { transformer_engram_on = e; llm_gen("Le petit chat", 40); }
        transformer_engram_on = 1; return true;
    }
    if (!strncmp(line, "llm.gen=", 8)) { llm_gen(line + 8, 40); return true; }
    if (!strcmp(line, "llm.engram=on") || !strcmp(line, "llm.engram=off")) { transformer_engram_on = line[12] == 'n'; printf("@llm engram=%d\n", transformer_engram_on); return true; }
    if (!strcmp(line, "llm.free")) { llm_libere(); printf("@llm libre psram_kb=%u\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024)); return true; }
    return false;
}

/* Le pas du Transformer met ~4 Kio sur la pile : tâche dédiée de 12 Kio, créée à la demande, priorité basse,
   coeur 1, détruite à la fin. Une seule à la fois. */
static atomic_int s_busy;
static char s_line[160];
static void llm_task(void *a) { (void)a; llm_run(s_line); atomic_store(&s_busy, 0); vTaskDelete(NULL); }
bool bleu_llm_console(const char *line) {
    if (strncmp(line, "llm.", 4)) return false;
    int z = 0;
    if (!atomic_compare_exchange_strong(&s_busy, &z, 1)) { printf("@llm occupe\n"); return true; }
    strlcpy(s_line, line, sizeof s_line);
    if (xTaskCreatePinnedToCore(llm_task, "llm", 12288, NULL, 2, NULL, 1) != pdPASS) { atomic_store(&s_busy, 0); printf("@llm erreur=tache\n"); }
    return true;
}
/* fin() est appelé depuis la tâche du modèle ; txt NULL : raté (ms < 0 : mémoire). Faux : occupé ou tâche refusée, fin() n'est pas appelé. */
bool bleu_llm_texte(const char *debut, void (*fin)(void *, const char *, int, int), void *ctx) {
    int z = 0;
    if (!atomic_compare_exchange_strong(&s_busy, &z, 1)) return false;
    strlcpy(s_dem_debut, debut ? debut : "", sizeof s_dem_debut);
    s_dem_fin = fin; s_dem_ctx = ctx; strlcpy(s_line, "llm.demande", sizeof s_line);
    if (xTaskCreatePinnedToCore(llm_task, "llm", 12288, NULL, 2, NULL, 1) == pdPASS) return true;
    s_dem_fin = NULL; atomic_store(&s_busy, 0);
    return false;
}
/* Demande « raconte » : le modèle travaille pendant que la voix annonce. */
bool bleu_llm_raconte(int reg) { int z = atomic_load(&s_busy); s_dis_reg = reg == 2 ? 2 : 1; if (z) return false; bleu_llm_console("llm.dis"); return true; }
/* La voix a besoin de ~1,1 Mio d'un seul bloc : rend la mémoire du modèle s'il ne travaille pas. */
void bleu_llm_cede(void) {
    int z = 0;
    if (atomic_compare_exchange_strong(&s_busy, &z, 1)) { llm_libere(); atomic_store(&s_busy, 0); }
}
