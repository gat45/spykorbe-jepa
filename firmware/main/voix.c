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
#include "nvs.h"
/* 23/12 soir : avec l'Orbe à l'écran, la synthèse n'avait que ~40 % d'un coeur et la phrase se hachait (427 attentes
 * de 10 ms mesurées). Désormais elle a une priorité au-dessus du dessin de l'Orbe, et la phrase est calculée en PSRAM
 * presque entière avant de jouer : 2,5 s d'avance, ou la phrase finie si elle est plus courte. */
#define ANNEAU_MAX (16000 * 14)   /* synthèse muette : la phrase entière, 448 Ko */
#define ANNEAU_MUET (16000 * 4)   /* 24/12 : examen, essai, injecte : l'écoute ne garde que 2,56 s ; 448 Ko privaient PicoTTS de son bloc de 1,1 Mo */
#define ANNEAU_PICO (16000 * 3)   /* PicoTTS joué au fil de l'eau : 96 Ko (Muse connectée, il reste ~950 Ko de PSRAM) */
static unsigned s_cap = ANNEAU_MAX;   /* taille de l'anneau de la phrase en cours ; une phrase enregistrée prend sa durée */
#define ANNEAU s_cap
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
/* Voix enregistrée (outils/voix/fabrique_voix.py, Gilles CC0) : index trié par empreinte FNV-1a du texte. */
typedef struct { uint32_t h, off, n; uint8_t reg, r[3]; } vidx_t;
_Static_assert(sizeof(vidx_t) == 16, "index voix");
static vidx_t *s_vidx; static unsigned s_vn;
static volatile bool s_muet; static int16_t *volatile s_muet_buf; static unsigned s_muet_n;
static const vidx_t *s_ev;   /* phrase demandée, si elle est enregistrée */
static const vidx_t *cherche(const char *t);
/* Dernière phrase, pour >voix */
/* Timbre (23/12, nuit) : PicoTTS fr-FR n'a qu'une voix de femme (~200 Hz). Pour une voix grave sans autre modèle :
 * 1) la phrase est dite plus vite (speed = 100 x E) et plus bas (pitch P, balise PicoTTS) ;
 * 2) la sortie est étirée d'un facteur E (interpolation linéaire) : la durée redevient normale, et la hauteur ET les
 *    formants descendent d'un facteur 1/E, comme un conduit vocal plus long. Coût : quelques opérations par échantillon.
 * Hauteur finale ≈ 200 Hz x P/100 / E ; mesurée après chaque phrase (f0_hz, autocorrélation). */
typedef struct { unsigned e100, pitch; } timbre_t;
static timbre_t s_timbre[3] = { {142, 75}, {142, 75}, {142, 75} };   /* 24/12 soir : une seule voix (« conteur ») pour les trois registres */
static timbre_t s_muet_tb;   /* bleu_synth_muet_tb */
/* 24/12 soir : timbres gardés en NVS (bleu/timbre) et styles nommés, pour changer de voix sans reflasher. */
static const struct { const char *nom; timbre_t t; } STYLES[] = {
    {"origine", {100, 100}}, {"douce", {108, 96}}, {"posee", {122, 80}}, {"grave", {135, 74}},
    {"tres_grave", {150, 70}}, {"conteur", {142, 75}}, {"claire", {112, 118}}, {"enfant", {100, 140}}, {"robot", {160, 100}},
};
void bleu_timbre(unsigned r, unsigned *e, unsigned *p) { if (r > 2) r = 1; *e = s_timbre[r].e100; *p = s_timbre[r].pitch; }   /* tuile SAVOIR */
static void timbre_sauve(void)
{
    nvs_handle_t h; if (nvs_open("bleu", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "timbre", s_timbre, sizeof s_timbre); nvs_commit(h); nvs_close(h);
}
static void timbre_charge(void)
{
    nvs_handle_t h; timbre_t t[3]; size_t n = sizeof t;
    if (nvs_open("bleu", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "timbre", t, &n) == ESP_OK && n == sizeof t)
        for (int i = 0; i < 3; i++) if (t[i].e100 >= 100 && t[i].e100 <= 160 && t[i].pitch >= 50 && t[i].pitch <= 200) s_timbre[i] = t[i];
    nvs_close(h);
}
static atomic_uint s_reg = 1;
static unsigned s_phase, s_pas;   /* étirement : phase 16.16, pas = 65536 / E */
static int16_t s_prev;
static struct { const char *source; unsigned n, ech, trous, trous_ms, f0_hz, voise_pc, charge_ms, premier_ms, calcul_ms, psram_min_kb, int_min_kb; const char *fin; } s_d = {.fin = "aucune", .source = "-"};

bool bleu_voix_active(void) { return atomic_load(&s_on); }
void bleu_voix_regle(bool on) { atomic_store(&s_on, on); }
void bleu_taire(void) { atomic_store(&s_coupe, true); }
bool bleu_voix_occupee(void) { return atomic_load(&s_busy) != 0; }
bool bleu_muse_active(void) { return atomic_load(&s_muse); }
void bleu_muse_regle(bool on) { atomic_store(&s_muse, on); }
static const char *s_muse_par = "console";
void bleu_muse_par(const char *qui) { s_muse_par = qui; }   /* d'où vient le prochain changement (journal) */
void bleu_muse_change(bool on)
{
    atomic_store(&s_muse, on);
    bool ok = bleu_save("muse", on);
    ESP_LOGI(TAG, "Muse %s (par %s, %s)", on ? "activée" : "coupée : voix locale seulement", s_muse_par, ok ? "gardé" : "NVS refusée");
    s_muse_par = "console";
}
bool bleu_muse_coupee(void) { return !atomic_load(&s_muse); }   /* lu par muse_chat_session.cpp et muse_voice.c */
static atomic_bool s_duo;
bool bleu_duo(void) { return atomic_load(&s_duo) && atomic_load(&s_muse) && atomic_load(&s_on); }
void bleu_duo_regle(bool on) { atomic_store(&s_duo, on); }
void bleu_duo_change(bool on)
{
    atomic_store(&s_duo, on);
    ESP_LOGI(TAG, "Muse + voix locale %s (%s)", on ? "ensemble" : "séparées", bleu_save("duo", on) ? "gardé" : "NVS refusée");
}
/* 24/12 soir : mémoire auto-gérée, mesurée sur la carte. 1,1 Mo d'un tenant n'existe qu'au démarrage (ensuite Muse
 * garde ~1 Mo même coupé : 820 Ko libres, plus grand bloc 786 Ko). Donc : réservée au démarrage ; Muse activé ET
 * joignable -> rendue (sinon « connect failed: Out of memory ») ; Muse désactivé -> gardée : une seule voix, locale. */
void bleu_voix_arene_gere(void)
{
    if (bleu_muse_active() && bleu_muse_joignable() && picotts_arene_tenue()) picotts_arene_libere();
}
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
void bleu_voix_depart(void)
{
    timbre_charge();
    picotts_reserve();   /* au démarrage seulement il y a 1,1 Mo d'un tenant ; rendue à Muse dès qu'il est joignable */
    s_pack = bleu_pack_a("voix-ta") && bleu_pack_a("voix-sg");
    uint32_t t = bleu_pack_taille("voix-index");
    if (t && t % sizeof(vidx_t) == 0 && bleu_pack_a("voix-gilles")) {
        s_vidx = bleu_pack_load("voix-index", t);
        if (s_vidx) s_vn = t / sizeof(vidx_t);
    }
    ESP_LOGI(TAG, "voix : PicoTTS %s, %u phrases enregistrées (Gilles)", s_pack ? "prêt" : "absent", s_vn);
}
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

static unsigned s_n_enreg, s_n_pico;
static uint32_t fnv(const char *t) { uint32_t h = 0x811c9dc5u; for (; *t; t++) h = (h ^ (uint8_t)*t) * 0x01000193u; return h; }
static const vidx_t *cherche(const char *t)
{
    if (!s_vidx) return NULL;
    uint32_t h = fnv(t); unsigned a = 0, b = s_vn;
    while (a < b) { unsigned m = (a + b) / 2; if (s_vidx[m].h < h) a = m + 1; else b = m; }
    return a < s_vn && s_vidx[a].h == h ? &s_vidx[a] : NULL;
}
static const int16_t PAS_ADPCM[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,
    118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
    1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
    12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int8_t IDX_ADPCM[8] = {-1,-1,-1,-1,2,4,6,8};
/* Décode la phrase enregistrée dans l'anneau (9,5 s au plus ; l'anneau en tient 14). */
static bool decode_enreg(const vidx_t *e)
{
    if (!e->n || e->n > ANNEAU) return false;
    static uint8_t b[2048];
    uint32_t o = e->off, reste = e->n / 2;   /* (n - 1) échantillons de 4 bits, arrondi au-dessus */
    if (!bleu_pack_lire("voix-gilles", o, b, 4)) return false;
    int pred = (int16_t)(b[0] | b[1] << 8), ix = b[2] > 88 ? 88 : b[2];
    unsigned w = 0;
    s_ring[w++] = (int16_t)pred;
    o += 4;
    while (reste && w < e->n) {
        uint32_t k = reste < sizeof b ? reste : sizeof b;
        if (!bleu_pack_lire("voix-gilles", o, b, k)) return false;
        for (uint32_t i = 0; i < 2 * k && w < e->n; i++) {
            int c = i & 1 ? b[i >> 1] >> 4 : b[i >> 1] & 15, st = PAS_ADPCM[ix], dq = st >> 3;
            if (c & 4) dq += st;
            if (c & 2) dq += st >> 1;
            if (c & 1) dq += st >> 2;
            pred += c & 8 ? -dq : dq;
            pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
            ix += IDX_ADPCM[c & 7];
            ix = ix < 0 ? 0 : ix > 88 ? 88 : ix;
            s_ring[w++] = (int16_t)pred;
        }
        o += k; reste -= k;
    }
    atomic_store(&s_w, w);
    return w == e->n;
}

static const char *parle(void)
{
    int64_t t0 = esp_timer_get_time();
    uint32_t hta = 0, hsg = 0;
    const char *res = "ok";
    const vidx_t *ev = s_ev;
    const void *ta = NULL, *sg = NULL;
    s_cap = ev && ev->n && ev->n <= ANNEAU_MAX ? ev->n : s_muet ? ANNEAU_MUET : ANNEAU_PICO;
    s_ring = heap_caps_malloc(ANNEAU * sizeof *s_ring, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    atomic_store(&s_w, 0); atomic_store(&s_r, 0); atomic_store(&s_fin, false); s_attente_us = 0;
    unsigned reg = atomic_load(&s_reg); if (reg > 2) reg = 0;
    timbre_t tb = s_timbre[reg];
    if (s_muet && s_muet_tb.e100) tb = s_muet_tb;   /* bleu_synth_muet_tb : timbre imposé (essais d'écoute) */
    s_pas = (unsigned)(6553600u / (tb.e100 ? tb.e100 : 100)); s_phase = 0; s_prev = 0;
    static char balise[480];
    snprintf(balise, sizeof balise, "<speed level=\"%u\"><pitch level=\"%u\">%s</pitch></speed>", tb.e100, tb.pitch, s_txt);
    bool moteur = false, pret = false;
    s_d.source = "picotts";
    if (!s_ring) res = "memoire";
    else if (ev && decode_enreg(ev)) { pret = true; atomic_store(&s_fin, true); s_d.source = "gilles"; s_n_enreg++; }
    else {
        bleu_llm_cede();
        ta = bleu_pack_map("voix-ta", &hta); sg = bleu_pack_map("voix-sg", &hsg);
        if (!ta || !sg) res = "pack absent";
        else {
            picotts_set_resources(ta, sg, bleu_flash_lock, bleu_flash_unlock);
            picotts_set_idle_notify(fini);
            picotts_set_error_notify(erreur);
            moteur = picotts_init(4, sortie, 1);   /* au-dessus de swdraw (3), sous orbr (4 : partage) et lvgl (5) */
            if (!moteur) res = "moteur"; else { pret = true; s_n_pico++; }
        }
    }
    if (pret && s_muet) {   /* synthèse sans jouer : la phrase entière, puis rendue à bleu_synth_muet */
        int64_t t1 = esp_timer_get_time();
        if (moteur) {
            picotts_add(balise, strlen(balise) + 1);
            while (!atomic_load(&s_fin) && esp_timer_get_time() - t1 < 12000000) vTaskDelay(pdMS_TO_TICKS(5));
        }
        unsigned n = atomic_load(&s_w); if (n > ANNEAU) n = ANNEAU;
        s_muet_buf = heap_caps_malloc(n * sizeof(int16_t) + 2, MALLOC_CAP_SPIRAM);
        if (s_muet_buf) { memcpy(s_muet_buf, s_ring, n * sizeof(int16_t)); s_muet_n = n; }
        atomic_store(&s_coupe, true);
        if (moteur) picotts_shutdown();
        pret = false;
    }
    if (pret) {
        s_d.charge_ms = (esp_timer_get_time() - t0) / 1000;
        s_d.psram_min_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
        s_d.int_min_kb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024;
        int64_t t1 = esp_timer_get_time(), vu = t1;
        if (moteur) {
            picotts_add(balise, strlen(balise) + 1);   /* le NUL lance la phrase */
            while (atomic_load(&s_w) < AVANCE && !atomic_load(&s_fin) && !interdit() && esp_timer_get_time() - t1 < 8000000) vTaskDelay(1);
        }
        s_d.premier_ms = (esp_timer_get_time() - t0) / 1000;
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
        if (moteur) picotts_shutdown();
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
__attribute__((weak)) void bleu_parole_finie(void) {}
static void tache(void *a)
{
    (void)a;
    s_d.trous = s_d.trous_ms = s_d.ech = 0;
    s_d.fin = parle();
    if (!s_muet) bleu_parole_finie();   /* bleu.c : la fenêtre de réaction commence */
    s_d.n++;
    ESP_LOGI(TAG, "phrase %u : %s, %u ms de son, moteur pret en %u ms, premier son %u ms, coupures=%u (%u ms), registre %u, hauteur %u Hz (%u %% voise), %s", s_d.n, s_d.fin,
             s_d.ech / 16, s_d.charge_ms, s_d.premier_ms, s_d.trous, s_d.trous_ms, (unsigned)atomic_load(&s_reg), s_d.f0_hz, s_d.voise_pc, s_d.source);
    atomic_store(&s_busy, 0);
    vTaskDelete(NULL);
}
bool bleu_dire(const char *texte);
static bool s_force_pico = true;   /* 24/12 soir : une seule voix -> toujours PicoTTS, plus les phrases enregistrées de Gilles (>voix.pico=0 pour les réentendre) */
bool bleu_synth_muet(const char *texte, int16_t **pcm, unsigned *n)
{
    *pcm = NULL; *n = 0;
    if (atomic_load(&s_busy) || !texte) return false;
    s_muet = true; s_muet_buf = NULL; s_muet_n = 0;
    atomic_store(&s_reg, 0); s_ev = NULL;
    if (!bleu_dire(texte)) {
        s_muet = false;
        ESP_LOGW(TAG, "synthèse muette refusée : pack=%d on=%d appel=%d interne_libre=%u", (int)(s_pack != 0), (int)atomic_load(&s_on), (int)muse_voice_in_call(),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        return false;
    }
    for (int i = 0; i < 1500 && atomic_load(&s_busy); i++) vTaskDelay(pdMS_TO_TICKS(10));
    s_muet = false;
    *pcm = s_muet_buf; *n = s_muet_n; s_muet_buf = NULL;
    if (!*pcm) ESP_LOGW(TAG, "synthèse muette : aucun son rendu (%s)", atomic_load(&s_busy) ? "toujours en cours après 15 s" : "tampon vide");
    return *pcm != NULL;
}
bool bleu_synth_muet_tb(const char *texte, unsigned e100, unsigned pitch, int16_t **pcm, unsigned *n)
{
    s_muet_tb = (timbre_t){e100, pitch};
    bool r = bleu_synth_muet(texte, pcm, n);
    s_muet_tb = (timbre_t){0, 0};
    return r;
}
bool bleu_dire_reg(unsigned reg, const char *texte)
{
    if (atomic_load(&s_busy) || !texte) return false;
    atomic_store(&s_reg, reg <= 2 ? reg : 0);
    s_ev = s_force_pico ? NULL : cherche(texte);
    return bleu_dire(texte);
}
bool bleu_dire(const char *texte)
{
    if (!s_pack || !texte || !*texte || !atomic_load(&s_on)) return false;
    /* 24/12 : en muet (examen, essai, injecte) rien n'est joué : carte retournée, haut-parleur coupé ou volume 0 n'empêchent pas */
    if (!s_muet && (muse_motion_quiet() || !muse_settings_speaker_on() || muse_settings_volume() <= 0)) return false;
    if (muse_voice_in_call() || (!s_muet && muse_state_mode(NULL) != MUSE_MODE_IDLE)) return false;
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
    if (!strcmp(line, "duo=on") || !strcmp(line, "duo=off")) { bool d = line[5] == 'n'; bleu_duo_change(d); if (d && !bleu_muse_active()) bleu_muse_change(true); printf("@duo %s\n", bleu_duo() ? "on" : "off"); return true; }
    if (!strcmp(line, "duo?")) { printf("@duo %s\n", bleu_duo() ? "on" : "off"); return true; }
    if (!strcmp(line, "muse?")) { printf("@muse %s joignable=%d\n", bleu_muse_active() ? "on" : "off", (int)bleu_muse_joignable()); return true; }
    if (!strncmp(line, "voix.timbre=", 12)) {   /* voix.timbre=REG,E100,PITCH  (E100=100 et PITCH=100 : voix d'origine) */
        unsigned r, e, p;
        if (sscanf(line + 12, "%u,%u,%u", &r, &e, &p) == 3 && r <= 2 && e >= 100 && e <= 160 && p >= 50 && p <= 200) {
            s_timbre[r] = (timbre_t){e, p}; timbre_sauve();
            printf("@voix timbre %u : etirement %u %%, hauteur %u %%\n", r, e, p);
        } else printf("@voix timbre=REG(0-2),ETIREMENT(100-160),HAUTEUR(50-200)\n");
        return true;
    }
    if (!strncmp(line, "voix.style", 10)) {   /* voix.style  |  voix.style=NOM  |  voix.style=REG,NOM ; REG 1 = le Bleu par défaut */
        const char *q = line[10] == '=' ? line + 11 : NULL; unsigned r = 1;
        if (q && q[0] >= '0' && q[0] <= '2' && q[1] == ',') { r = q[0] - '0'; q += 2; }
        for (unsigned i = 0; q && i < sizeof STYLES / sizeof STYLES[0]; i++)
            if (!strcmp(q, STYLES[i].nom)) {   /* une seule voix : sans REG explicite, les trois registres changent ensemble */
                if (q == line + 11) s_timbre[0] = s_timbre[1] = s_timbre[2] = STYLES[i].t; else s_timbre[r] = STYLES[i].t;
                timbre_sauve();
                printf("@voix style %u = %s (etirement %u %%, hauteur %u %%, environ %u Hz)\n", r, q, STYLES[i].t.e100, STYLES[i].t.pitch, 200 * STYLES[i].t.pitch / STYLES[i].t.e100);
                return true;
            }
        printf("@voix styles :"); for (unsigned i = 0; i < sizeof STYLES / sizeof STYLES[0]; i++) printf(" %s", STYLES[i].nom);
        printf(" ; actuels : neutre %u/%u, Bleu %u/%u, Spykorbe %u/%u\n", s_timbre[0].e100, s_timbre[0].pitch, s_timbre[1].e100, s_timbre[1].pitch, s_timbre[2].e100, s_timbre[2].pitch);
        return true;
    }
    if (!strncmp(line, "dis", 3) && line[3] >= '0' && line[3] <= '2' && line[4] == '=') {   /* dis1=…, dis2=… */
        printf("@voix %s\n", bleu_dire_reg((unsigned)(line[3] - '0'), line + 5) ? "je parle" : "refus");
        return true;
    }
    if (!strcmp(line, "voix.pico=1") || !strcmp(line, "voix.pico=0")) { s_force_pico = line[10] == '1'; printf("@voix pico_force=%d\n", (int)s_force_pico); return true; }
    if (!strcmp(line, "voix.stop")) { bleu_taire(); printf("@voix stop\n"); return true; }
    if (!strcmp(line, "voix=on") || !strcmp(line, "voix=off")) { bleu_voix_regle(line[6] == 'n'); bleu_save("voix", line[6] == 'n'); }
    else if (strcmp(line, "voix")) return false;
    unsigned son = s_d.ech / 16;
    printf("@voix on=%d etat=%d muse_joignable=%d phrases=%u derniere=%s son_ms=%u charge_ms=%u premier_son_ms=%u source=%s enregistrees=%u dites_gilles=%u dites_pico=%u calcul_ms=%u coupures=%u coupures_ms=%u f0_hz=%u voise_pc=%u psram_libre_kb=%u interne_libre_kb=%u\n",
           (int)atomic_load(&s_on), bleu_voix_info(), (int)bleu_muse_joignable(), s_d.n, s_d.fin, son, s_d.charge_ms, s_d.premier_ms,
           s_d.source, s_vn, s_n_enreg, s_n_pico, s_d.calcul_ms, s_d.trous, s_d.trous_ms, s_d.f0_hz, s_d.voise_pc, s_d.psram_min_kb, s_d.int_min_kb);
    return true;
}
