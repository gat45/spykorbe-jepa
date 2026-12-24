/* SpykOrbe 1.75C. Suggestions sérieuses locales et accueil des appels demandés. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "muse_state.h"
#include "evergost.h"
#include "persona.h"
#include "muse_settings.h"
#include "muse_audio.h"
#include "mg_ble.h"
#include "voix.h"
#include "repertoire.h"
#include "bleu_stats.h"
#include "nvs.h"

extern void orb_set_enabled(int on);
extern void orb_set_wm(int on);
extern int orb_get_enabled(void);
extern int orb_get_wm(void);

extern float orb_world_surprise(void);
extern float orb_face_surprise(void);
/* muse_pixel.c : taux SNN, surprises des faces et du monde, 4 latents GHA. */
extern void orb_persona_raw(float rates[11], float *face_surp, float *wm_surp, float lat[4]);

/* notes.py: réglables en direct (>tune.*) */
extern float bleu_t_world, bleu_t_faces;
extern int bleu_t_first, bleu_t_idle, bleu_t_bored;
#define BLEU_TICK_MS 2000
#define BLEU_FIRST_S bleu_t_first
#define BLEU_IDLE_S bleu_t_idle
#define BLEU_BORED_S bleu_t_bored
#define BLEU_WORLD_SURPRISE bleu_t_world
#define BLEU_FACE_SURPRISE bleu_t_faces

static const char *TAG = "bleu";
/* Ce fichier remplace le bloc de décision de la tâche bleu. Aucune ouverture du micro. */
#include <stdatomic.h>
#include "muse_voice.h"
#include "muse_motion.h"

static atomic_bool s_on = true;
static atomic_bool s_now, accueil_actif;
static atomic_uint s_next_s, s_said, s_last;
static atomic_int s_perso = EG_PERSO_AUTO;   /* deux personnalités, persistées en NVS « bleu/perso » */
/* Réglages du Bleu dans la NVS, espace « bleu » à lui seul (rien d'autre n'est lu ni effacé). */
static atomic_bool persisted=true;
bool bleu_save(const char *key,int v)
{
    nvs_handle_t h;
    bool ok=false;
    if(nvs_open("bleu",NVS_READWRITE,&h)==ESP_OK){
        ok=nvs_set_i8(h,key,(int8_t)v)==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
    }
    atomic_store(&persisted,ok);
    if(!ok) ESP_LOGW(TAG,"réglage en RAM uniquement");
    return ok;
}

static void bleu_restore(void)
{
    nvs_handle_t h;
    int8_t v;
    if (nvs_open("bleu", NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    if (nvs_get_i8(h, "orb", &v) == ESP_OK && (v==0 || v==1)) orb_set_enabled(v);
    if (nvs_get_i8(h, "wm", &v) == ESP_OK && (v==0 || v==1)) orb_set_wm(v);
    if (nvs_get_i8(h, "on", &v) == ESP_OK && (v==0 || v==1)) s_on = v;
    if (nvs_get_i8(h, "muse", &v) == ESP_OK && (v==0 || v==1)) bleu_muse_regle(v);
    if (nvs_get_i8(h, "duo", &v) == ESP_OK && (v==0 || v==1)) bleu_duo_regle(v);
    if (nvs_get_i8(h, "voix", &v) == ESP_OK && (v==0 || v==1)) bleu_voix_regle(v);
    if (nvs_get_i8(h, "perso", &v) == ESP_OK && v>=0 && v<=2) atomic_store(&s_perso, (int)v);
    nvs_close(h);
    ESP_LOGI(TAG, "réglages : orbe=%d world model=%d bleu=%d perso=%s", orb_get_enabled(), orb_get_wm(), (int)s_on, eg_perso_name((uint8_t)atomic_load(&s_perso)));
}

int bleu_persona_get(void)
{
    return (int)atomic_load(&s_perso);
}

void bleu_persona_set(int p)
{
    if (p < EG_PERSO_AUTO || p > EG_PERSO_SPYKORBE) return;
    int before = (int)atomic_load(&s_perso);
    atomic_store(&s_perso, p);
    if (p != before) {
        bleu_save("perso", p);
        ESP_LOGI(TAG, "personnalité : %s", eg_perso_name((uint8_t)p));
    }
}

/* Représentation des registres pour Ever-Gost : SNN + world model + latents. */
void orb_persona_rep(eg_rep_t *out)
{
    if (!out) return;
    float rates[11] = {0}, fs = 0, ws = 1, lat[4] = {0};
    orb_persona_raw(rates, &fs, &ws, lat);
    eg_rep_eval(out, rates, fs, ws, lat);
}

static const char *const proposals[3][3][3] = {
    {   /* neutre : suggestions historiques */
        {"Souhaitez-vous faire le point sur la carte ?", "Souhaitez-vous tester la liaison avec Muse ?", "Souhaitez-vous contrôler la batterie ?"},
        {"Souhaitez-vous examiner l’activité de l’Orbe ?", "Quelle face souhaitez-vous observer ?", "Souhaitez-vous comparer les deux derniers relevés ?"},
        {"Souhaitez-vous reprendre le fil ?", "Quel point souhaitez-vous trancher ?", "Puis-je vous proposer la prochaine étape ?"}
    },
    {   /* « le bleu » : gouaille et références cultes, sans réciter de dialogue */
        {"Hé le Bleu, on jette un œil à la batterie ou on attend qu’elle nous fasse signe ?", "T’as deux secondes pour la liaison Muse, ou t’es déjà en pause ?", "On vérifie la carte avant que tu me sortes une excuse de niveau Brice ?"},
        {"L’Orbe fait sa star : on regarde quelle face tire la gueule ?", "Tu paries que le SNN s’agite plus que ton réveil du lundi ?", "On compare les relevés ou on commente le match depuis le banc ?"},
        {"Allez, une vanne et on repart : t’as une idée ou je siffle la fin ?", "On tranche quel point ? Et pas celui qui t’arrange, hein.", "Je te propose un pas de plus : après, tu pourras dire que c’est moi qui ai tout fait."}
    },
    {   /* « Spykorbe » : langue soutenue, question ouverte */
        {"Souhaitez-vous que nous examinions l’état de la carte, avec la rigueur qu’exige un bilan ?", "La liaison avec Muse mérite-t-elle un essai, ou préférez-vous en différer l’examen ?", "Puis-je vous présenter la batterie comme une question de mesure plutôt que d’inquiétude ?"},
        {"L’activité de l’Orbe appelle une observation : quelle face souhaiteriez-vous interroger ?", "Le SNN hésite entre deux registres ; vous plairait-il d’en comparer les traces ?", "Deux relevés suffisent parfois à éclairer ce qu’un seul laisse dans l’ombre : les comparons-nous ?"},
        {"Reprenons le fil, voulez-vous ?", "Quelle question souhaitez-vous trancher aujourd’hui ?", "Puis-je vous proposer une étape, que nous ferons nôtre si elle vous convient ?"}
    }
};

/* Appelé uniquement pendant l’admission d’un appel déjà demandé. */
bool bleu_accueil(void)
{
    return atomic_load(&s_on) && atomic_load(&accueil_actif) && !muse_motion_quiet() && muse_settings_speaker_on() && muse_settings_volume() > 0;
}

static const char *bleu_repertoire(unsigned reg);
static const char *bleu_contexte(unsigned reg);
static bool disponible(float *secs)
{
    return atomic_load(&s_on) && !muse_state_asleep() && !muse_voice_in_call()
        && !muse_voice_wifi_busy() && !muse_voice_in_client_capture()
        && !muse_voice_notes_waiting() && !muse_state_own_turn()
        && muse_state_mode(secs) == MUSE_MODE_IDLE && !muse_state_hint_pending();
}

static void gout_tick(void);
static void bleu_tick(uint32_t now)
{
    gout_tick();   /* une réaction à la dernière phrase ? */
    static unsigned cycle[3];
    static unsigned previous = 3;
    float secs = 0;
    bool asked = atomic_exchange(&s_now, false);
    if (!disponible(&secs)) return;
    if (!asked && (secs < BLEU_IDLE_S || now < atomic_load(&s_next_s))) return;
    float ws = orb_get_wm() ? orb_world_surprise() : 0, fs = orb_get_enabled() ? orb_face_surprise() : 0;
    unsigned group = ws > BLEU_WORLD_SURPRISE ? 0u : fs > BLEU_FACE_SURPRISE ? 1u : 2u;
    if (!asked && group == 2 && secs <= BLEU_BORED_S) return;
    /* Une suggestion par période de repos. Le silence ne vaut pas une relance. */
    static uint32_t last_at;
    if (!asked && previous != 3 && now >= last_at && secs >= (float)(now - last_at)) return;
    eg_rep_t rep;
    orb_persona_rep(&rep);
    unsigned reg = (unsigned)atomic_load(&s_perso);
    if (!reg) {
        /* Sans appellation : le SNN, le world model et les latents décident du registre. */
        reg = rep.bleu > rep.spykorbe + .15f ? 1u : rep.spykorbe > rep.bleu + .15f ? 2u : 0u;
    }
    unsigned i = cycle[reg] % 3;
    if (bleu_ecoute_force() || !disponible(&secs)) return;   /* pas d'initiative pendant l'apprentissage */
    /* Sans Muse, il a sa propre voix : une fois sur trois la suggestion qui colle à la surprise, sinon son répertoire. */
    const char *phrase = proposals[reg][group][i];
    static unsigned n_dits;
    bool locale = !bleu_muse_joignable() || bleu_duo();
    if (locale && reg) {
        const char *c = bleu_contexte(reg);   /* l'état réel d'abord, s'il a quelque chose à dire */
        if (c) phrase = c;
        else if (n_dits++ % 3) phrase = bleu_repertoire(reg);
    }
    muse_state_set_hint(phrase);
    bool dit = locale && bleu_dire_reg(reg, phrase);
    muse_state_make_happy();
    cycle[reg]++;
    previous = group;
    last_at = now;
    atomic_store(&s_last, 1 + group * 3 + i);
    atomic_fetch_add(&s_said, 1);
    atomic_store(&s_next_s, now + 300u + esp_random() % 301u);
    ESP_LOGI(TAG,"initiative I%02u, %s (perso=%s bl=%.2f sp=%.2f)",1 + group * 3 + i,dit ? "dite" : "écran uniquement",eg_perso_name((uint8_t)reg),rep.bleu,rep.spykorbe);
}
/* Une mesure réelle de la carte, en mots ; tour à tour. */
static void bleu_mesure(char *o, size_t n)
{
    static unsigned k;
    bleu_stats_t s; bleu_stats_get(&s);
    switch (k++ % 4) {
    case 0: snprintf(o, n, "%u neurones actifs, et %d degrés sur la puce", s.neurones, s.temp_c); break;
    case 1: snprintf(o, n, "une batterie à %d,%d volts", s.batt_mv / 1000, s.batt_mv % 1000 / 100); break;
    case 2: snprintf(o, n, "%d kilo-octets de mémoire vive libre, et %d dans la grande mémoire", s.int_kb, s.psram_kb); break;
    default: snprintf(o, n, "%u pas d'apprentissage depuis toujours", s.pas); break;
    }
    if (s.temp_c < 0 && k % 4 == 1) snprintf(o, n, "%u neurones actifs", s.neurones);
}
/* Pour ecoute.c : une mesure précise (2 batterie, 3 température, 4 neurones, 5 mémoire, autre : générale). */
void bleu_mesure_de(int kind, char *o, size_t n)
{
    bleu_stats_t s; bleu_stats_get(&s);
    switch (kind) {
    case 2: if (s.batt_mv > 0) snprintf(o, n, "une batterie à %d,%d volts", s.batt_mv / 1000, s.batt_mv % 1000 / 100); else snprintf(o, n, "une batterie que je ne sais pas lire"); break;
    case 3: if (s.temp_c >= 0) snprintf(o, n, "%d degrés", s.temp_c); else snprintf(o, n, "une température que je ne sais pas lire"); break;
    case 4: snprintf(o, n, "%u neurones actifs, pour une base de %u", s.neurones, s.base); break;
    case 5: snprintf(o, n, "%d kilo-octets de mémoire vive libre, et %d dans la grande mémoire", s.int_kb, s.psram_kb); break;
    default: bleu_mesure(o, n); break;
    }
}
int bleu_registre(void)
{
    int p = (int)atomic_load(&s_perso);
    if (p) return p;
    eg_rep_t rep; orb_persona_rep(&rep);
    return rep.spykorbe > rep.bleu + .15f ? 2 : 1;
}
void bleu_registre_regle(int reg) { bleu_persona_set(reg); }
const char *bleu_phrase_libre(unsigned reg) { return bleu_repertoire(reg); }
/* Une phrase liée à l'état mesuré de la carte, ou NULL. Chaque situation au plus une fois par heure. */
static const char *bleu_contexte(unsigned reg)
{
    static int64_t dit[CTX_N]; static unsigned crois_vu;
    bleu_stats_t s; bleu_stats_get(&s);
    int64_t t = esp_timer_get_time();
    int c = -1;
    if (s.batt_mv > 2500 && s.batt_mv < 3550) c = CTX_BATT_BASSE;
    else if (s.temp_c >= 48) c = CTX_CHAUD;
    else if (s.croissances > crois_vu) { c = CTX_CROISSANCE; crois_vu = s.croissances; }
    else if (s.surprise > .6f) c = CTX_SURPRISE;
    else if (s.surprise >= 0 && s.surprise < .03f && s.pas > 3000) c = CTX_CALME;
    if (c < 0 || (dit[c] && t - dit[c] < 3600000000LL)) return NULL;
    dit[c] = t;
    return rep_ctx[reg == 2][c];
}
/* Une phrase du répertoire pour le registre reg (1 le Bleu, 2 Spykorbe), sans se répéter avant d'avoir tout dit. */
/* Apprendre quoi dire (23/12 nuit). Chaque phrase spontanée du répertoire compte ses fois dites et ses réactions
 * (une action de l'utilisateur, appui ou toucher, entre 1 et 20 s après la fin de la phrase). 7 fois sur 10 on choisit
 * la phrase de meilleure moyenne a posteriori (réactions + 1) / (dites + 2), parmi 6 tirées au hasard ; 3 fois sur 10 on
 * explore dans l'ordre. Mesure (>bleu.gout) : taux de réaction des choix appris contre celui des choix explorés.
 * Gardé en NVS (« bleu/gout1 », « bleu/gout2 », 2 octets par phrase). */
#define GOUT_MAX 160
typedef struct { uint8_t dit, reac; } gout_t;
static gout_t s_gout[3][GOUT_MAX];
static struct { unsigned dit_appris, reac_appris, dit_explo, reac_explo, sauve; } s_gs;
static struct { int reg, i; bool appris; int64_t fin_us; int ref; } s_attente = {.i = -1, .ref = -1};   /* ref : référence des années 80-2000, au lieu d'une phrase */
#include "refs_annees.h"
#include "bleu_culture.h"
extern void orb_faces_lentes(float o[11]);
extern void bleu_jepa_read(float *skill, float *surprise, int *ready);
static aig_gout_t s_af[AIG_F], s_ah[AIG_H];
static void gout_charge(void);
static SemaphoreHandle_t s_aig_mx;
static struct { bool force; aig_etat_t e; } s_banc;   /* >culture.etat= : essai seulement */
static bool aig_maintenant(aig_etat_t *e, float pf[AIG_F], float ph[AIG_H])
{
    if (s_banc.force) *e = s_banc.e;
    else {
        float r[11], lat[4], sk; int pret; memset(e, 0, sizeof *e);
        orb_persona_raw(r, &e->faces, &e->monde, lat);
        bleu_jepa_read(&sk, &e->jepa, &pret); if (!pret) e->jepa = 0;
        orb_faces_lentes(e->face);
        for (int f = 0; f < 11; f++) e->snn += e->face[f] / 11;
        extern int bleu_interlocuteur(int *age_s); int age; int q = bleu_interlocuteur(&age);
        e->appel = q > 0 && age >= 0 && age < 60 ? 1 - age / 60.f : 0;   /* ecoute.c : le Bleu ou Spykorbe vient d'être nommé */
    }
    return aig_probas(e, s_af, s_ah, pf, ph);
}
static bool contient(const char *t, const char *m)   /* sans casse, lettres accentuées telles quelles */
{
    size_t n = strlen(m);
    for (; *t; t++) if (!strncasecmp(t, m, n)) return true;
    return false;
}
/* Choisit une référence : genre 0 comique, 1 musique, -1 au choix ; dec 80, 90, 0 (2000), -1 au choix ; sujet : un mot, ou NULL. */
bool bleu_culture(unsigned reg, int genre, int dec, const char *sujet, bool gout, char *o, size_t cap, bleu_ref_t *r)
{
    static uint8_t vu[REFS_N]; static uint8_t tour;   /* tour de la dernière fois : pas de répétition avant 24 autres */
    gout_charge();
    static float w[REFS_N];   /* sous le verrou : hors de la pile (la console n'a que ~3 Kio) */
    aig_etat_t e; float pf[AIG_F], ph[AIG_H], t = 0;
    if (!s_aig_mx || xSemaphoreTake(s_aig_mx, pdMS_TO_TICKS(500)) != pdTRUE) return false;
    bool actif = aig_maintenant(&e, pf, ph); int c = -1;
    for (int passe = 0; passe < 2 && t <= 0; passe++)
        for (int i = 0; i < REFS_N; i++) {
            const ref_t *x = &REFS[i]; w[i] = 0;
            if ((genre >= 0 && x->genre != genre) || (dec >= 0 && x->dec != dec)) continue;
            if (sujet && *sujet && !contient(x->fait, sujet) && !contient(x->vanne, sujet)) continue;
            if (!passe && vu[i] && (uint8_t)(tour - vu[i]) < 24) continue;
            t += w[i] = pf[ref_famille(x)] * ph[x->humeur];
        }
    if (t > 0) {
        float u = (esp_random() >> 8) / 16777216.f * t;
        for (int i = 0; i < REFS_N; i++) if (w[i] > 0) { c = i; if ((u -= w[i]) < 0) break; }
        if (!++tour) tour = 1;
        vu[c] = tour;
    }
    xSemaphoreGive(s_aig_mx);
    if (c < 0) return false;
    const ref_t *x = &REFS[c]; int fam = ref_famille(x);
    snprintf(o, cap, "%s %s", x->fait, reg == 2 ? REF_SOUTENU[x->humeur] : x->vanne);
    if (gout) { s_attente.i = -1; s_attente.fin_us = 0; s_attente.appris = false; s_attente.ref = c; }
    *r = (bleu_ref_t){.famille = AIG_FAMILLE[fam], .humeur = AIG_HUMEUR[x->humeur], .p_famille = pf[fam], .p_humeur = ph[x->humeur], .jepa = e.jepa, .faces = e.faces, .monde = e.monde, .snn = e.snn, .snn_vote = actif};
    ESP_LOGI(TAG, "aiguilleur : %s (%.2f, SNN %s), %s (%.2f ; jepa %.2f faces %.2f monde %.2f) -> n° %d", r->famille, r->p_famille, actif ? "vote" : "au repos", r->humeur, r->p_humeur, e.jepa, e.faces, e.monde, c);
    return true;
}
static bool culture_console(const char *line)
{
    if (strncmp(line, "culture", 7)) return false;
    aig_etat_t e; float pf[AIG_F], ph[AIG_H], f = 0; int face = -1, n;
    gout_charge();
    if (!strcmp(line, "culture.etat=reel")) s_banc.force = false;
    else if ((n = sscanf(line, "culture.etat=%f,%f,%f,%d,%f", &s_banc.e.jepa, &s_banc.e.faces, &s_banc.e.monde, &face, &f)) >= 3) {   /* jepa,faces,monde[,face active,taux] */
        memset(s_banc.e.face, 0, sizeof s_banc.e.face); s_banc.e.snn = 0;
        if (n == 5 && face >= 0 && face < 11) { s_banc.e.face[face] = f; s_banc.e.snn = f / 11; }
        s_banc.force = true;
    } else if (!strcmp(line, "culture.dis")) {
        static char t[300]; bleu_ref_t r; int g = bleu_registre();
        bool ok = bleu_culture((unsigned)g, -1, -1, NULL, false, t, sizeof t, &r);
        printf("@culture dis %s : %s\n", ok && bleu_dire_reg((unsigned)g, t) ? "ok" : "refus", ok ? t : "-"); return true;
    } else if (strcmp(line, "culture")) return false;
    bool a = aig_maintenant(&e, pf, ph);
    printf("@culture refs=%d %s snn=%s jepa=%.3f faces=%.3f monde=%.3f activite=%.5f |", REFS_N, s_banc.force ? "ETAT FORCE" : "etat reel", a ? "vote" : "repos", e.jepa, e.faces, e.monde, e.snn);
    for (int i = 0; i < AIG_F; i++) printf(" %s=%.2f(%u/%u)", AIG_FAMILLE[i], pf[i], s_af[i].reac, s_af[i].dit);
    printf(" |"); for (int i = 0; i < AIG_H; i++) printf(" %s=%.2f(%u/%u)", AIG_HUMEUR[i], ph[i], s_ah[i].reac, s_ah[i].dit);
    printf("\n"); return true;
}
static void gout_charge(void)
{
    static bool fait; if (fait) return; fait = true;
    nvs_handle_t h;
    if (nvs_open("bleu", NVS_READONLY, &h) != ESP_OK) return;
    for (int r = 1; r <= 2; r++) { size_t n = sizeof s_gout[r]; nvs_get_blob(h, r == 1 ? "gout1" : "gout2", s_gout[r], &n); }
    { size_t n = sizeof s_af; nvs_get_blob(h, "aig_f", s_af, &n); n = sizeof s_ah; nvs_get_blob(h, "aig_h", s_ah, &n); }
    nvs_close(h);
}
static void gout_ecrit(void *a)   /* pile interne : la tâche « bleu » a la sienne en PSRAM et ne doit pas écrire la flash */
{
    (void)a;
    nvs_handle_t h;
    if (nvs_open("bleu", NVS_READWRITE, &h) != ESP_OK) vTaskDelete(NULL);
    nvs_set_blob(h, "aig_f", s_af, sizeof s_af); nvs_set_blob(h, "aig_h", s_ah, sizeof s_ah);
    nvs_set_blob(h, "gout1", s_gout[1], sizeof s_gout[1]); nvs_set_blob(h, "gout2", s_gout[2], sizeof s_gout[2]);
    nvs_commit(h); nvs_close(h); s_gs.sauve++;
    vTaskDelete(NULL);
}
static void gout_sauve(void) { (void)xTaskCreatePinnedToCore(gout_ecrit, "gout", 3072, NULL, 2, NULL, 0); }
static void aig_compte(aig_gout_t *g, bool reac)
{
    g->dit++; g->reac += reac;
    if (g->dit == 255) { g->dit /= 2; g->reac /= 2; }
}
/* Appelé à chaque tick : une réaction arrivée pendant la fenêtre de la dernière phrase lui est comptée. */
static void gout_tick(void)
{
    if ((s_attente.i < 0 && s_attente.ref < 0) || !s_attente.fin_us) return;
    int64_t t = esp_timer_get_time(), depuis = t - s_attente.fin_us;
    float idle = muse_state_idle_secs();
    bool reac = depuis > 1000000 && idle * 1e6f < (float)(depuis - 1000000) && depuis < 21000000;
    if (!reac && depuis < 21000000) return;
    if (s_attente.ref >= 0) {   /* référence : la famille et l'humeur apprennent */
        const ref_t *x = &REFS[s_attente.ref]; static unsigned n;
        aig_compte(&s_af[ref_famille(x)], reac); aig_compte(&s_ah[x->humeur], reac);
        ESP_LOGI(TAG, "goût : %s, %s, %s", AIG_FAMILLE[ref_famille(x)], AIG_HUMEUR[x->humeur], reac ? "réaction" : "sans réaction");
        s_attente.ref = -1;
        if (reac || ++n % 10 == 0) gout_sauve();
        return;
    }
    gout_t *g = &s_gout[s_attente.reg][s_attente.i];
    if (reac) { if (g->reac < 255) g->reac++; if (s_attente.appris) s_gs.reac_appris++; else s_gs.reac_explo++; }
    ESP_LOGI(TAG, "goût : phrase %d du registre %d, %s (%s)", s_attente.i, s_attente.reg, reac ? "réaction" : "sans réaction", s_attente.appris ? "choix appris" : "exploration");
    s_attente.i = -1;
    if (reac && (s_gs.reac_appris + s_gs.reac_explo) % 5 == 0) gout_sauve();
}
void bleu_parole_finie(void) { if ((s_attente.i >= 0 || s_attente.ref >= 0) && !s_attente.fin_us) s_attente.fin_us = esp_timer_get_time(); }   /* voix.c */
static const char *bleu_repertoire(unsigned reg)
{
    static char t[300], m[120];
    static unsigned tour[3], pas[3];
    gout_charge();
    if (esp_random() & 1) { bleu_ref_t r; if (bleu_culture(reg, -1, -1, NULL, true, t, sizeof t, &r)) return t; }   /* une fois sur deux : une référence */
    const bool sp = reg == 2;
    const unsigned n_rep = sp ? REP_N(rep_soutenu) : REP_N(rep_bleu);
    const unsigned n_per = sp ? REP_N(eg_perso_spykorbe) : REP_N(eg_perso_bleu);
    const unsigned total = n_rep + n_per + 4;   /* + 4 phrases avec mesure */
    if (!pas[reg]) pas[reg] = 7 + esp_random() % 10;   /* pas premier avec total : on visite tout */
    while (total % pas[reg] == 0 || pas[reg] % total == 0) pas[reg]++;
    unsigned i = (tour[reg] += pas[reg]) % total;
    bool appris = reg <= 2 && total <= GOUT_MAX && esp_random() % 10 < 7;
    if (appris) {
        float best = -1; unsigned bi = i;
        for (int k = 0; k < 6; k++) {
            unsigned c = esp_random() % total; const gout_t *g = &s_gout[reg][c];
            float v = (g->reac + 1.f) / (g->dit + 2.f) + (esp_random() % 1000) * 1e-6f;
            if (v > best) { best = v; bi = c; }
        }
        i = bi;
    }
    if (reg <= 2 && i < GOUT_MAX) {
        if (s_gout[reg][i].dit < 255) s_gout[reg][i].dit++;
        if (s_gout[reg][i].dit == 255 || s_gout[reg][i].reac == 255) for (unsigned k = 0; k < GOUT_MAX; k++) { s_gout[reg][k].dit /= 2; s_gout[reg][k].reac /= 2; }
        if (appris) s_gs.dit_appris++; else s_gs.dit_explo++;
        s_attente.reg = (int)reg; s_attente.i = (int)i; s_attente.appris = appris; s_attente.fin_us = 0; s_attente.ref = -1;
    }
    if (i < n_rep) return sp ? rep_soutenu[i] : rep_bleu[i];
    i -= n_rep;
    if (i < n_per) return (sp ? eg_perso_spykorbe : eg_perso_bleu)[i].text;
    bleu_mesure(m, sizeof m);
    const char *f = sp ? rep_soutenu_mesure[i % REP_N(rep_soutenu_mesure)] : rep_bleu_mesure[i % REP_N(rep_bleu_mesure)];
    snprintf(t, sizeof t, f, m);
    return t;
}

/* Appel demandé (bouton, mot d'éveil) alors que Muse n'est pas joignable : au lieu d'un simple « No Wi-Fi », le Bleu
 * répond avec sa voix et ses vraies mesures. Appelé par muse_voice.c ; rend false s'il ne peut pas parler. */
bool bleu_hors_ligne(void)
{
    static unsigned tour;
    static char t[320];
    if (!atomic_load(&s_on) || bleu_muse_joignable() || !bleu_voix_active()) return false;
    bleu_stats_t s; bleu_stats_get(&s);
    eg_rep_t rep; orb_persona_rep(&rep);
    int reg = (int)atomic_load(&s_perso);
    if (!reg) reg = rep.spykorbe > rep.bleu + .15f ? 2 : 1;
    char etat[120];
    (void)s; bleu_mesure(etat, sizeof etat);
    static const char *const ouv_b[] = {"Hé, Muse n'est pas là.", "Muse est coupée, mon grand.", "Pas de Muse aujourd'hui, c'est moi qui cause."};
    static const char *const ouv_s[] = {"Muse demeure hors de portée.", "Muse est en congé, et je la remplace de mon mieux.", "En l'absence de Muse, je réponds seul."};
    bool coupee = !bleu_muse_active();
    unsigned o = tour++ % 3;
    if (reg == 2) snprintf(t, sizeof t, "%s Je puis parler, mais non vous comprendre sans elle. Je constate toutefois %s.", coupee && o == 0 ? ouv_s[1] : ouv_s[o], etat);
    else snprintf(t, sizeof t, "%s Je cause tout seul, mais sans elle je te comprends pas. En attendant, j'ai %s.", coupee && o == 0 ? ouv_b[1] : ouv_b[o], etat);
    if (!bleu_dire_reg((unsigned)reg, t)) return false;
    muse_state_set_hint(bleu_muse_active() ? "Muse absente : voix locale" : "Muse coupée : voix locale");
    return true;
}
static void bleu_task(void *arg)
{
    (void)arg;
    atomic_store(&s_next_s, BLEU_FIRST_S);
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(BLEU_TICK_MS));
        bleu_tick((uint32_t)(esp_timer_get_time() / 1000000));
        { extern void bleu_voix_arene_gere(void); static int64_t t; int64_t m = esp_timer_get_time(); if (m - t >= 1000000) { t = m; bleu_voix_arene_gere(); } }
    }
}

/* Page Mesures : familles et humeurs dont la carte a déjà vu l'effet au moins 3 fois. */
void bleu_gout_axes(unsigned *vus, unsigned *n)
{
    gout_charge(); unsigned k = 0;
    for (int i = 0; i < AIG_F; i++) k += s_af[i].dit >= 3;
    for (int i = 0; i < AIG_H; i++) k += s_ah[i].dit >= 3;
    *vus = k; *n = AIG_F + AIG_H;
}
void bleu_gout_info(unsigned *dites, unsigned *reactions) { *dites = s_gs.dit_appris + s_gs.dit_explo; *reactions = s_gs.reac_appris + s_gs.reac_explo; }
bool bleu_console(const char *line)
{
    if (culture_console(line)) return true;
    { extern bool bleu_outils_console(const char *); if (bleu_outils_console(line)) return true; }   /* bleu_outils.c */
    { extern void conscience_external(void); conscience_external(); }   /* conscience.h : >bleu.now n'est pas une initiative */
    { extern bool journal_console(const char *); if (journal_console(line)) return true; }   /* journal.py */
    { extern bool notes_console(const char *); if (notes_console(line)) return true; }   /* notes.py */
    if (!strcmp(line, "bleu.on")) {
        s_on = true;
        bleu_save("on", 1);
    } else if (!strcmp(line, "bleu.off")) {
        s_on = false;
        bleu_save("on", 0);
        s_now = false;
    } else if (!strcmp(line, "bleu.accueil=on")) {
        accueil_actif=true;
    } else if (!strcmp(line, "bleu.accueil=off")) {
        accueil_actif=false;
    } else if (!strcmp(line, "bleu.gout")) {
        gout_charge();
        unsigned r1 = 0, d1 = 0, r2 = 0, d2 = 0;
        for (int k = 0; k < GOUT_MAX; k++) { d1 += s_gout[1][k].dit; r1 += s_gout[1][k].reac; d2 += s_gout[2][k].dit; r2 += s_gout[2][k].reac; }
        printf("@bleu.gout appris: %u dites, %u reactions (%.0f %%) | exploration: %u dites, %u reactions (%.0f %%) | memoire NVS bleu: %u/%u, spykorbe: %u/%u, sauvegardes=%u\n",
               s_gs.dit_appris, s_gs.reac_appris, s_gs.dit_appris ? 100.f * s_gs.reac_appris / s_gs.dit_appris : 0.f,
               s_gs.dit_explo, s_gs.reac_explo, s_gs.dit_explo ? 100.f * s_gs.reac_explo / s_gs.dit_explo : 0.f, r1, d1, r2, d2, s_gs.sauve);
        return true;
    } else if (!strcmp(line, "bleu.dis")) {   /* une phrase du répertoire, tout de suite */
        int reg = (int)atomic_load(&s_perso);
        const char *p = bleu_repertoire(reg ? (unsigned)reg : 1u);
        s_attente.i = s_attente.ref = -1;   /* une phrase demandée à la console ne mesure pas le goût */
        printf("@bleu dis %s : %s\n", bleu_dire_reg((unsigned)(reg ? reg : 1), p) ? "ok" : "refus", p);
        return true;
    } else if (!strcmp(line, "bleu.now")) {
        if (atomic_load(&s_on)) s_now = true;
    } else if (!strncmp(line, "bleu.persona=", 13)) {
        const char *p = line + 13;
        if (!strcmp(p, "bleu") || !strcmp(p, "le bleu") || !strcmp(p, "beauf")) bleu_persona_set(EG_PERSO_BLEU);
        else if (!strcmp(p, "spykorbe") || !strcmp(p, "soutenu")) bleu_persona_set(EG_PERSO_SPYKORBE);
        else if (!strcmp(p, "auto") || !strcmp(p, "neutre")) bleu_persona_set(EG_PERSO_AUTO);
        else return false;
    } else if (!strncmp(line, "spk.", 4) || !strcmp(line, "audio.stats")) {   /* haut-parleur : volume enregistré (0..100) et réglage */
        if (!strncmp(line,"spk.vol=",8)) {
            const char *p=line+8;
            size_t digits=strlen(p);
            if (!digits || digits>3 || strspn(p,"0123456789")!=digits) return false;
            int v=0;
            while (*p) v=10*v+(*p++-'0');
            if (v>100) return false;
            muse_settings_set_volume(v);
        } else if (!strcmp(line, "spk.stats") || !strcmp(line, "audio.stats")) {
            muse_audio_stats_t st; muse_audio_get_stats(&st);
            printf("@spk stats frames=%u writes=%u errors=%u gaps=%u drops=%u peak_dbfs=%.1f rms_dbfs=%.1f\n",
                   st.frames, st.writes, st.errors, st.gaps, st.drops, st.peak_dbfs, st.rms_dbfs);
#if CONFIG_MUSE_GADGET_BLE_AUDIO
            if (!strcmp(line, "audio.stats")) {
                mg_ble_call_stats_t cs; memset(&cs, 0, sizeof cs); mg_ble_call_stats(&cs);
                printf("@audio play=%d stream=%u underruns=%u depth_ms=%u silence_ms=%u link=%d itvl=%u mode=%s\n",
                       (int)cs.play, (unsigned)cs.stream, (unsigned)cs.underruns, (unsigned)cs.depth_ms,
                       (unsigned)cs.silence_ms, (int)cs.link, (unsigned)cs.itvl, cs.mode ? cs.mode : "?");
            }
#endif
            return true;
        } else if (!strcmp(line, "spk.status")) {
            /* handled below */
        } else return false;
        printf("@spk volume=%d saved=%d ram=%d speaker=%d quiet=%d\n", muse_settings_volume(), muse_settings_saved_speaker_volume(),
               (int)muse_settings_volume_is_ram(), (int)muse_settings_speaker_on(), (int)muse_motion_quiet());
        return true;
    } else if (strcmp(line, "bleu.status")) {
        return false;
    }
    int64_t wait = (int64_t)atomic_load(&s_next_s) - esp_timer_get_time() / 1000000;
    eg_rep_t rep;
    orb_persona_rep(&rep);
    printf("@bleu orb=%d wm=%d saved_ok=%d on=%d said=%u last=I%02u next_in_s=%lld world=%.2f faces=%.2f accueil=%d perso=%s bl=%.2f sp=%.2f lat=%.2f,%.2f,%.2f,%.2f\n",
           orb_get_enabled(), orb_get_wm(), (int)atomic_load(&persisted), (int)atomic_load(&s_on), atomic_load(&s_said), atomic_load(&s_last),
           (long long)(wait > 0 ? wait : 0), orb_world_surprise(), orb_face_surprise(), (int)bleu_accueil(),
           eg_perso_name((uint8_t)atomic_load(&s_perso)), rep.bleu, rep.spykorbe,
           rep.lat[0], rep.lat[1], rep.lat[2], rep.lat[3]);
    return true;
}

void bleu_start(void)
{
    muse_settings_set_text_size_default(MUSE_TEXT_XLARGE);   /* grandes lettres par défaut (réglable dans Réglages) */
}
void bleu_ready(void)
{
    s_aig_mx = xSemaphoreCreateMutex();
    bleu_restore();
    bleu_voix_depart();
    bleu_ecoute_depart();
    { extern void bleu_prof_charge(void); bleu_prof_charge(); }
    /* Petite pile en PSRAM : la tâche ne touche ni flash ni cache désactivé (texte constant, bandeau). */
    if (xTaskCreatePinnedToCoreWithCaps(bleu_task, "bleu", 4096, NULL, 2, NULL, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGW(TAG, "tâche non créée : le Bleu reste muet");
    }
}
