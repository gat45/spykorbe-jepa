/* voix.c 23/12 — le Bleu parle sans Muse : synthèse PicoTTS fr-FR sur la carte, 16 kHz, vers le haut-parleur.
 * Tout est pris à la demande et rendu après la phrase : ~1,1 Mo de PSRAM pour le moteur, 48 Ko pour le tampon ;
 * les 1,2 Mo de ressources sont lus en place dans le pack en flash. Muse reste la voix dès qu'elle est joignable :
 * un appel ou une pression coupe la phrase. Sans Muse il n'y a pas de reconnaissance vocale : il parle, il ne
 * comprend pas.
 * Console : >dis=<texte>  >voix  >voix=on|off  >voix.stop */
#include <math.h>
#include "voix.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bleu_pack.h"
#include "muse_audio.h"
#include "muse_chat.h"
#include "muse_motion.h"
#include "muse_settings.h"
#include "muse_state.h"
#include "muse_voice.h"
#include "picotts.h"
/* 23/12 soir : avec l'Orbe à l'écran, la synthèse n'avait que ~40 % d'un coeur et la phrase se hachait (427 attentes
 * de 10 ms mesurées). Désormais elle a une priorité au-dessus du dessin de l'Orbe, et la phrase est calculée en PSRAM
 * presque entière avant de jouer : 2,5 s d'avance, ou la phrase finie si elle est plus courte. */
#define ANNEAU (16000 * 14)   /* 14 s, 448 Ko de PSRAM pendant la phrase */
#define AVANCE (16000 * 5 / 2)
static const char *TAG = "voix";
extern void bleu_llm_cede(void);
extern bool bleu_save(const char *key, int v);
__attribute__((weak)) void muse_wakeword_set_playback(bool on) { (void)on; }

static atomic_int s_busy;                 /* 0 libre, 1 parle */
static atomic_bool s_on = true, s_coupe, s_muse = true;
static char s_txt[400];
static int16_t *s_ring;
static atomic_uint s_w, s_r;
static atomic_bool s_fin;
static int64_t s_attente_us;
static bool s_pack;   /* lu au démarrage */
/* Dernière phrase, pour >voix */
/* Timbre (23/12, nuit) : PicoTTS fr-FR n'a qu'une voix de femme (~200 Hz). Pour une voix grave sans autre modèle :
 * 1) la phrase est dite plus vite (speed = 100 x E) et plus bas (pitch P, balise PicoTTS) ;
 * 2) la sortie est étirée d'un facteur E (interpolation linéaire) : la durée redevient normale, et la hauteur ET les
 *    formants descendent d'un facteur 1/E, comme un conduit vocal plus long. Coût : quelques opérations par échantillon.
 * Hauteur finale ≈ 200 Hz x P/100 / E ; mesurée après chaque phrase (f0_hz, autocorrélation). */
typedef struct { unsigned e100, pitch; } timbre_t;
static timbre_t s_timbre[3] = { {120, 85}, {122, 80}, {128, 72} };   /* neutre, le Bleu, Spykorbe (narrateur grave) */
static atomic_uint s_reg = 1;
static unsigned s_phase, s_pas;   /* étirement : phase 16.16, pas = 65536 / E */
static int16_t s_prev;
static struct { unsigned n, ech, trous, trous_ms, f0_hz, voise_pc, charge_ms, premier_ms, calcul_ms, psram_min_kb, int_min_kb; const char *fin; } s_d = {.fin = "aucune"};

bool bleu_voix_active(void) { return atomic_load(&s_on); }
void bleu_voix_regle(bool on) { atomic_store(&s_on, on); }
void bleu_taire(void) { atomic_store(&s_coupe, true); }
bool bleu_muse_active(void) { return atomic_load(&s_muse); }
void bleu_muse_regle(bool on) { atomic_store(&s_muse, on); }
void bleu_muse_change(bool on)
{
    atomic_store(&s_muse, on);
    bleu_save("muse", on);
    ESP_LOGI(TAG, "Muse %s", on ? "activée" : "coupée : voix locale seulement");
}
bool bleu_muse_coupee(void) { return !atomic_load(&s_muse); }   /* lu par muse_chat_session.cpp et muse_voice.c */
bool bleu_muse_joignable(void)
{
    if (!atomic_load(&s_muse)) return false;
    muse_chat_status_t st; muse_chat_status(&st);
    return st.state == MUSE_CHAT_REACHABLE || st.state == MUSE_CHAT_TESTING;
}
int bleu_voix_info(void)
{
    if (atomic_load(&s_busy)) return 2;
    return s_pack && atomic_load(&s_on);
}
void bleu_voix_depart(void) { s_pack = bleu_pack_a("voix-ta") && bleu_pack_a("voix-sg"); }
static bool interdit(void)
{
    return atomic_load(&s_coupe) || muse_voice_in_call() || muse_voice_in_client_capture() || muse_state_mode(NULL) != MUSE_MODE_IDLE;
}
static void sortie(int16_t *s, unsigned n)   /* tâche PicoTTS, verrou flash rendu */
{
    unsigned w = atomic_load(&s_w);
    for (unsigned i = 0; i < n; i++) {
        int x = s[i];
        while (s_phase < 65536u) {   /* étirement : une ou deux sorties entre s_prev et x */
            if (w - atomic_load(&s_r) >= ANNEAU) {   /* anneau plein : on attend que le haut-parleur lise */
                int64_t t = esp_timer_get_time();
                while (w - atomic_load(&s_r) >= ANNEAU && !atomic_load(&s_coupe)) vTaskDelay(1);
                s_attente_us += esp_timer_get_time() - t;
            }
            if (atomic_load(&s_coupe)) return;
            s_ring[w % ANNEAU] = (int16_t)(s_prev + (((x - s_prev) * (int)(s_phase >> 4)) >> 12));
            atomic_store(&s_w, ++w);
            s_phase += s_pas;
        }
        s_phase -= 65536u;
        s_prev = (int16_t)x;
    }
}
/* Hauteur médiane des trames voisées (autocorrélation normalisée, 60-400 Hz), sur le son réellement joué. */
static void mesure_f0(unsigned n)
{
    enum { T = 640, LMIN = 40, LMAX = 267 };
    static uint16_t f0s[200];
    unsigned nv = 0, nt = 0;
    if (n > ANNEAU) n = ANNEAU;
    for (unsigned o = 0; o + T + LMAX < n && nt < 200; o += 1600, nt++) {
        const int16_t *x = s_ring + o;
        int64_t e0 = 0;
        for (int i = 0; i < T; i++) e0 += (int32_t)x[i] * x[i];
        if (e0 < (int64_t)T * 300 * 300) continue;   /* silence */
        float best = 0; int bl = 0;
        for (int l = LMIN; l <= LMAX; l++) {
            int64_t c = 0, e1 = 0;
            for (int i = 0; i < T; i += 2) { c += (int32_t)x[i] * x[i + l]; e1 += (int32_t)x[i + l] * x[i + l]; }
            float r = (float)c / sqrtf((float)(e0 / 2) * (float)e1 + 1.f);
            if (r > best) { best = r; bl = l; }
        }
        if (best > .6f && bl) f0s[nv++] = (uint16_t)(16000 / bl);
    }
    for (unsigned i = 1; i < nv; i++) for (unsigned j = i; j && f0s[j - 1] > f0s[j]; j--) { uint16_t t = f0s[j]; f0s[j] = f0s[j - 1]; f0s[j - 1] = t; }
    s_d.f0_hz = nv ? f0s[nv / 2] : 0;
    s_d.voise_pc = nt ? 100 * nv / nt : 0;
}
static void fini(void) { if (atomic_load(&s_w)) atomic_store(&s_fin, true); }
static void erreur(void) { atomic_store(&s_coupe, true); }

static const char *parle(void)
{
    int64_t t0 = esp_timer_get_time();
    uint32_t hta = 0, hsg = 0;
    const char *res = "ok";
    bleu_llm_cede();
    const void *ta = bleu_pack_map("voix-ta", &hta), *sg = bleu_pack_map("voix-sg", &hsg);
    s_ring = heap_caps_malloc(ANNEAU * sizeof *s_ring, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    atomic_store(&s_w, 0); atomic_store(&s_r, 0); atomic_store(&s_fin, false); s_attente_us = 0;
    unsigned reg = atomic_load(&s_reg); if (reg > 2) reg = 0;
    timbre_t tb = s_timbre[reg];
    s_pas = (unsigned)(6553600u / (tb.e100 ? tb.e100 : 100)); s_phase = 0; s_prev = 0;
    static char balise[480];
    snprintf(balise, sizeof balise, "<speed level=\"%u\"><pitch level=\"%u\">%s</pitch></speed>", tb.e100, tb.pitch, s_txt);
    bool moteur = false;
    if (!ta || !sg) res = "pack absent";
    else if (!s_ring) res = "memoire";
    else {
        picotts_set_resources(ta, sg, bleu_flash_lock, bleu_flash_unlock);
        picotts_set_idle_notify(fini);
        picotts_set_error_notify(erreur);
        moteur = picotts_init(4, sortie, 1);   /* au-dessus de swdraw (3), sous orbr (4 : partage) et lvgl (5) */
        if (!moteur) res = "moteur";
    }
    if (moteur) {
        s_d.charge_ms = (esp_timer_get_time() - t0) / 1000;
        s_d.psram_min_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
        s_d.int_min_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024;
        int64_t t1 = esp_timer_get_time(), vu = t1;
        picotts_add(balise, strlen(balise) + 1);   /* le NUL lance la phrase */
        while (atomic_load(&s_w) < AVANCE && !atomic_load(&s_fin) && !interdit() && esp_timer_get_time() - t1 < 8000000) vTaskDelay(1);
        s_d.premier_ms = (esp_timer_get_time() - t1) / 1000;
        bool repos = muse_voice_resting();
        if (repos) muse_audio_power(true);
        muse_wakeword_set_playback(true);   /* le mot d'éveil ne réagit pas à sa propre voix */
        static int16_t buf[MUSE_AUDIO_CHUNK];
        bool en_trou = false;
        for (;;) {
            if (interdit()) { res = "coupee"; break; }
            unsigned r = atomic_load(&s_r), k = atomic_load(&s_w) - r;
            bool f = atomic_load(&s_fin);
            if (!k && f) break;
            if (k < MUSE_AUDIO_CHUNK && !f) {
                if (k == 0 && esp_timer_get_time() - vu > 6000000) { res = r ? "ok" : "muette"; break; }
                if (r) { if (!en_trou) s_d.trous++; en_trou = true; s_d.trous_ms += 10; }   /* une coupure audible, et sa durée */
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            en_trou = false;
            if (k > MUSE_AUDIO_CHUNK) k = MUSE_AUDIO_CHUNK;
            for (unsigned i = 0; i < k; i++) buf[i] = s_ring[(r + i) % ANNEAU];
            atomic_store(&s_r, r + k);
            if (muse_audio_write(buf, k) != ESP_OK) { res = "haut-parleur"; break; }
            vu = esp_timer_get_time();
        }
        bool nette = !strcmp(res, "ok");
        if (nette) { muse_audio_write_end(); memset(buf, 0, sizeof buf); for (int i = 0; i < 3; i++) muse_audio_write(buf, MUSE_AUDIO_CHUNK); }
        else muse_audio_write_drop();
        s_d.calcul_ms = (esp_timer_get_time() - t1 - s_attente_us) / 1000;
        atomic_store(&s_coupe, true);   /* débloque la synthèse si elle attend de la place */
        picotts_shutdown();
        muse_wakeword_set_playback(false);
        if (repos && muse_voice_resting()) muse_audio_power(false);
        s_d.ech = atomic_load(&s_w);
        if (s_ring) mesure_f0(s_d.ech);
    }
    heap_caps_free(s_ring); s_ring = NULL;
    if (ta) bleu_pack_unmap(hta);
    if (sg) bleu_pack_unmap(hsg);
    return res;
}
static void tache(void *a)
{
    (void)a;
    s_d.trous = s_d.trous_ms = s_d.ech = 0;
    s_d.fin = parle();
    s_d.n++;
    ESP_LOGI(TAG, "phrase %u : %s, %u ms de son, moteur pret en %u ms, premier son %u ms, coupures=%u (%u ms), registre %u, hauteur %u Hz (%u %% voise)", s_d.n, s_d.fin,
             s_d.ech / 16, s_d.charge_ms, s_d.premier_ms, s_d.trous, s_d.trous_ms, (unsigned)atomic_load(&s_reg), s_d.f0_hz, s_d.voise_pc);
    atomic_store(&s_busy, 0);
    vTaskDelete(NULL);
}
bool bleu_dire(const char *texte);
bool bleu_dire_reg(unsigned reg, const char *texte)
{
    if (atomic_load(&s_busy)) return false;
    atomic_store(&s_reg, reg <= 2 ? reg : 0);
    return bleu_dire(texte);
}
bool bleu_dire(const char *texte)
{
    if (!s_pack || !texte || !*texte || !atomic_load(&s_on) || muse_motion_quiet() || !muse_settings_speaker_on() || muse_settings_volume() <= 0) return false;
    if (muse_voice_in_call() || muse_state_mode(NULL) != MUSE_MODE_IDLE) return false;
    int z = 0;
    if (!atomic_compare_exchange_strong(&s_busy, &z, 1)) return false;
    /* PicoTTS ne connaît pas l'apostrophe ni les tirets typographiques */
    size_t o = 0;
    for (const char *p = texte; *p && o < sizeof s_txt - 2; ) {
        if (!strncmp(p, "\xe2\x80\x99", 3)) { s_txt[o++] = '\''; p += 3; }
        else if (!strncmp(p, "\xe2\x80", 2) && p[2]) { s_txt[o++] = ' '; p += 3; }
        else s_txt[o++] = *p++;
    }
    while (o && ((unsigned char)s_txt[o - 1] & 0xC0) == 0x80 && texte[strlen(texte) - 1] != s_txt[o - 1]) o--;   /* pas de lettre coupée en deux */
    s_txt[o] = 0;
    atomic_store(&s_coupe, false);
    /* pile interne : cette tâche lit la flash */
    if (xTaskCreatePinnedToCore(tache, "voix", 5120, NULL, 5, NULL, 0) != pdPASS) { atomic_store(&s_busy, 0); return false; }
    return true;
}
bool bleu_voix_console(const char *line)
{
    if (!strncmp(line, "dis=", 4)) { printf("@voix %s\n", bleu_dire_reg(0, line + 4) ? "je parle" : "refus (occupe, son coupe ou appel)"); return true; }
    if (!strcmp(line, "muse=on") || !strcmp(line, "muse=off")) { bleu_muse_change(line[6] == 'n'); printf("@muse %s\n", bleu_muse_active() ? "on" : "off"); return true; }
    if (!strcmp(line, "muse?")) { printf("@muse %s joignable=%d\n", bleu_muse_active() ? "on" : "off", (int)bleu_muse_joignable()); return true; }
    if (!strncmp(line, "voix.timbre=", 12)) {   /* voix.timbre=REG,E100,PITCH  (E100=100 et PITCH=100 : voix d'origine) */
        unsigned r, e, p;
        if (sscanf(line + 12, "%u,%u,%u", &r, &e, &p) == 3 && r <= 2 && e >= 100 && e <= 160 && p >= 50 && p <= 200) {
            s_timbre[r] = (timbre_t){e, p};
            printf("@voix timbre %u : etirement %u %%, hauteur %u %%\n", r, e, p);
        } else printf("@voix timbre=REG(0-2),ETIREMENT(100-160),HAUTEUR(50-200)\n");
        return true;
    }
    if (!strncmp(line, "dis", 3) && line[3] >= '0' && line[3] <= '2' && line[4] == '=') {   /* dis1=…, dis2=… */
        printf("@voix %s\n", bleu_dire_reg((unsigned)(line[3] - '0'), line + 5) ? "je parle" : "refus");
        return true;
    }
    if (!strcmp(line, "voix.stop")) { bleu_taire(); printf("@voix stop\n"); return true; }
    if (!strcmp(line, "voix=on") || !strcmp(line, "voix=off")) { bleu_voix_regle(line[6] == 'n'); bleu_save("voix", line[6] == 'n'); }
    else if (strcmp(line, "voix")) return false;
    unsigned son = s_d.ech / 16;
    printf("@voix on=%d etat=%d muse_joignable=%d phrases=%u derniere=%s son_ms=%u charge_ms=%u premier_son_ms=%u calcul_ms=%u coupures=%u coupures_ms=%u f0_hz=%u voise_pc=%u psram_libre_kb=%u interne_libre_kb=%u\n",
           (int)atomic_load(&s_on), bleu_voix_info(), (int)bleu_muse_joignable(), s_d.n, s_d.fin, son, s_d.charge_ms, s_d.premier_ms,
           s_d.calcul_ms, s_d.trous, s_d.trous_ms, s_d.f0_hz, s_d.voise_pc, s_d.psram_min_kb, s_d.int_min_kb);
    return true;
}
