/* bleu_outils.c 24/12 — Muse interroge l'agent local : outils Link « bleu.* ».
 * Tout est lu sur la carte ; rien n'est inventé, rien n'est effacé. Muse peut faire parler la voix locale et choisir le
 * registre ; elle ne peut ni oublier la voix apprise, ni couper Muse, ni toucher au Wi-Fi.
 * Console : >outils (liste, taille annoncée), >outil=NOM [JSON] (direct), >outil.link=NOM [JSON] (par le chemin de Muse). */
#include "bleu_outils.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "bleu_stats.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bleu_culture.h"
#include "bleu_stats.h"
#include "muse_motion.h"
#include "muse_settings.h"
#include "muse_state.h"
#include "muse_voice.h"
#include "voix.h"
#include "savoir.h"   /* 24/12 : repris de la version DeepSeek (spykorbe-jepa d276cdb), 71 cartes */
static const char *TAG = "outils";
extern int bleu_registre(void), bleu_persona_get(void);
extern void bleu_persona_set(int p);
extern const char *bleu_phrase_libre(unsigned reg);
extern void bleu_gout_info(unsigned *dites, unsigned *reactions);
extern void bleu_jepa_read(float *skill, float *surprise, int *ready);
extern void orb_persona_raw(float rates[11], float *face_surp, float *wm_surp, float lat[4]);
extern int orb_monde_lit(float gain[11]);
extern void bleu_ecoute_info(char *dem, size_t cap, unsigned *ex, unsigned *entendues, unsigned *comprises, const char **derniere, unsigned *de_muse);
extern bool bleu_llm_texte(const char *debut, void (*fin)(void *, const char *, int, int), void *ctx);
extern char *bleu_outil_banc(const char *json);
extern const char *bleu_prof_lecon(unsigned *reste);
__attribute__((weak)) int orb_liens(char *o, size_t cap, int max) { (void)max; return snprintf(o, cap, "absent"); }   /* avatar/liens.h */
extern bool bleu_prof_actif(void);
extern void bleu_ecoute_axes(unsigned *dem_ok, unsigned *dem_n, unsigned *prof_appris, unsigned *prof_vus, unsigned *phrases);
extern unsigned bleu_outils_octets(unsigned *n);
extern bool bleu_demande_nouvelle(const char *dit, const char *rep, int *ko);
extern unsigned bleu_demandes_miennes(unsigned *apprises);
extern int bleu_agent_repond(const char *t, char *o, size_t cap, const char **nom);
extern int bleu_exam_phrase(const char *t, char *o, size_t cap);
extern void bleu_exam_score(unsigned *n, unsigned *juste, unsigned *faux, unsigned *refus);
extern bool bleu_exam_raz(void);
__attribute__((weak)) int bleu_latent_texte(char *o, size_t cap) { return snprintf(o, cap, "absent"); }   /* avatar/bleu_jepa.h */
extern unsigned orb_neurons(void);
__attribute__((weak)) int orb_poids(const char *cmd, char *o, size_t cap) { (void)cmd; return snprintf(o, cap, "absent"); }   /* avatar/gov.h */

const bleu_outil_t bleu_outils[] = {
    {"bleu.etat", "État mesuré de l agent local de la carte : neurones, JEPA, LLM, voix, écoute, registre, batterie, température, mémoire. Donner ces chiffres tels quels.", {0}, {0}},
    {"bleu.dis", "Fait parler la carte avec sa voix locale, dès que Muse a fini. Sans texte : une phrase de son répertoire.",
     {"texte", "registre"}, {"Phrase à dire, 300 octets au plus.", "bleu (familier) ou spykorbe (soutenu)."}},
    {"bleu.culture", "Références de comiques et de musique des années 80, 90 et 2000, choisies par l humeur de la carte (neurones, JEPA, goûts). À utiliser pour vanner ou parler musique.",
     {"genre", "decennie", "sujet", "dire"}, {"comique ou musique ; vide = au choix de la carte.", "80, 90 ou 2000 ; vide = au choix.", "Un nom à chercher, ex. Daft Punk.", "on : la carte la dit aussi."}},
    {"bleu.llm", "Demande au petit LLM local (327 k paramètres) la suite d une histoire en français. Naïf, il invente des mots et ne répond pas aux questions. Quelques secondes.",
     {"debut", "dire"}, {"Début de phrase, 100 octets au plus ; vide = au hasard.", "on : la carte dit aussi l histoire."}},
    {"bleu.snn", "Réseau de neurones à impulsions de l Orbe : nombre de neurones, activité des 11 faces, surprise.", {0}, {0}},
    {"bleu.jepa", "Modèle prédictif JEPA : gain contre la meilleure prédiction naïve (négatif = moins bon), surprise, pas appris, évolution.", {0}, {0}},
    {"bleu.monde", "Modèle du matériel : ce que la carte prévoit d elle-même, canal par canal.", {0}, {0}},
    {"bleu.ecoute", "Demandes que la carte comprend sans Muse, avec le nombre d exemples appris de la voix du propriétaire.", {0}, {0}},
    {"bleu.lecon", "Mode prof : lance une leçon d écoute. La carte dit la demande la moins apprise ; le propriétaire la répète deux fois, sa voix devient un exemple. Rend la demande et combien restent. Ne rien apprendre des réponses de Muse.", {0}, {0}},
    {"bleu.liens", "Liens que la carte a trouvés elle-même entre ses signaux (faces du SNN, matériel, surprise, parole) : directs (ce qui annonce quoi une seconde après) et indirects (par un troisième signal). Corrélations mesurées, pas des causes.", {0}, {0}},
    {"bleu.nouvelle_demande", "Apprend une demande de plus, choisie par le propriétaire : quand il dit « dit », la carte répond « reponse » avec sa voix locale, sans Muse. Seulement avec les mots du propriétaire. Ensuite il appuie et la dit deux fois. 32 au plus ; même « dit » : nouvelle réponse.", {"dit", "reponse"}, {"Ce que dit le propriétaire.", "Ce que la carte répond."}},
    {"bleu.discute", "Parler à l agent local : Muse lui envoie un texte, il rend la demande qu il y reconnaît et la réponse qu il donnerait lui-même (sans rien dire tout haut).", {"texte"}, {"La phrase adressée à l agent."}},
    {"bleu.latent", "L espace latent et les poids de la base commune JEPA, en nombres mesurés : les 8 axes latents (valeur, variance, les entrées qui les forment), le gain de prédiction par canal contre la meilleure référence naïve, la taille du réseau de l Orbe et sa précision (INT16/8/4/2).", {0}, {0}},
    {"bleu.examen", "Examen que Muse fait passer. Avec phrase : la carte la fait dire par sa voix de synthèse, l écoute avec ce qu elle a appris et dit ce qu elle a compris : JUSTE, FAUX ou REFUS, score gardé. Sans phrase : le bulletin (score de l examen, demandes apprises, gain JEPA). raz=oui remet le score à zéro.", {"phrase", "raz"}, {"Une demande à faire comprendre, par exemple quelle est ta batterie.", "oui pour remettre le score à zéro."}},
    {"bleu.poids", "Voir et modifier les poids appris. Sans bloc : résumé (taille, norme, min, max de chaque bloc). bloc seul : ses valeurs. bloc + ligne + colonne + valeur : écrit ce poids. valeur=raz : remet le bloc à zéro. Blocs : jepa.E, jepa.Et, jepa.P, jepa.H, orbe.w. Ne modifier que si le propriétaire le demande.", {"bloc", "ligne", "colonne", "valeur"}, {"jepa.E, jepa.Et, jepa.P, jepa.H ou orbe.w", "Numéro de ligne.", "Numéro de colonne.", "Nouvelle valeur, ou raz."}},
    {"bleu.savoir", "Base de connaissances de la carte : philosophie, eloquence, biais cognitifs, paradoxes, raisonnement. Donne definition, exemple et usage.",
     {"sujet", "dire"}, {"Terme ou question (ex. biais de confirmation, paradoxe du menteur, anaphore).", "on : la carte le dit aussi."}},
    {"bleu.registre", "Lit ou choisit la personnalité de la carte.", {"mode"}, {"auto, bleu ou spykorbe ; vide = lire."}},
};
const int bleu_outils_n = sizeof bleu_outils / sizeof *bleu_outils;
bool bleu_outil_connu(const char *nom)
{
    for (int i = 0; nom && i < bleu_outils_n; i++) if (!strcmp(nom, bleu_outils[i].nom)) return true;
    return false;
}

static cJSON *erreur(const char *code, const char *msg)
{
    cJSON *r = cJSON_CreateObject(), *e = r ? cJSON_AddObjectToObject(r, "error") : NULL;
    if (!e) { cJSON_Delete(r); return NULL; }
    cJSON_AddBoolToObject(r, "ok", false); cJSON_AddStringToObject(e, "code", code); cJSON_AddStringToObject(e, "message", msg);
    return r;
}
static cJSON *reussite(cJSON **p)
{
    cJSON *r = cJSON_CreateObject();
    *p = r ? cJSON_AddObjectToObject(r, "payload") : NULL;
    if (!*p) { cJSON_Delete(r); return NULL; }
    cJSON_AddBoolToObject(r, "ok", true);
    return r;
}
static const char *texte(const cJSON *params, const char *k)
{
    const cJSON *j = cJSON_IsObject(params) ? cJSON_GetObjectItemCaseSensitive(params, k) : NULL;
    return cJSON_IsString(j) && j->valuestring ? j->valuestring : "";
}
static const char *champ(const cJSON *params, const char *k, char *b, size_t n)   /* texte ou nombre */
{
    const cJSON *j = cJSON_IsObject(params) ? cJSON_GetObjectItemCaseSensitive(params, k) : NULL;
    if (cJSON_IsNumber(j)) { snprintf(b, n, "%g", j->valuedouble); return b; }
    return texte(params, k);
}
static void nombre(cJSON *o, const char *k, float v, float pas)   /* arrondi, et null si la mesure n'existe pas */
{
    if (isfinite(v)) cJSON_AddNumberToObject(o, k, round((double)v * round(1 / pas)) / round(1 / pas)); else cJSON_AddNullToObject(o, k);
}

/* ---- la voix : attend que Muse ait fini, puis parle ---- */
static atomic_int s_att;
static char s_att_txt[304]; static unsigned s_att_reg;
static void attend_et_dit(void *a)
{
    (void)a; int calme = 0; bool ok = false; int64_t t0 = esp_timer_get_time();
    while (!ok && esp_timer_get_time() - t0 < 60000000) {
        vTaskDelay(pdMS_TO_TICKS(200));
        calme = muse_state_mode(NULL) == MUSE_MODE_IDLE && !muse_voice_in_call() && !bleu_voix_occupee() ? calme + 1 : 0;
        if (calme >= 4) { ok = bleu_dire_reg(s_att_reg, s_att_txt); if (!ok) calme = 0; }   /* 0,8 s de calme : pas entre l'outil et la réponse de Muse */
    }
    ESP_LOGI(TAG, "bleu.dis : %s apres %d ms", ok ? "dit" : "abandonne", (int)((esp_timer_get_time() - t0) / 1000));
    atomic_store(&s_att, 0);
    vTaskDelete(NULL);
}
static const char *muet(void)   /* pourquoi la carte ne pourrait pas parler ; NULL : elle peut */
{
    if (!bleu_voix_active()) return "La voix locale est coupée (>voix=on ou la page Mesures).";
    if (!bleu_voix_info()) return "La voix locale n'est pas installée.";
    if (!muse_settings_speaker_on() || muse_settings_volume() <= 0) return "Le haut-parleur est coupé.";
    if (muse_motion_quiet()) return "La carte est posée face contre table : silence.";
    return NULL;
}
static bool prevoit(unsigned reg, const char *t)
{
    int z = 0;
    if (!atomic_compare_exchange_strong(&s_att, &z, 1)) return false;
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)t; *p && o < sizeof s_att_txt - 1; p++) s_att_txt[o++] = *p < 0x20 ? ' ' : (char)*p;
    s_att_txt[o] = 0; s_att_reg = reg;
    if (xTaskCreatePinnedToCore(attend_et_dit, "outil_dis", 3072, NULL, 3, NULL, 0) == pdPASS) return true;
    atomic_store(&s_att, 0);
    return false;
}
static cJSON *o_dis(const cJSON *params)
{
    const char *t = texte(params, "texte"), *r = texte(params, "registre"), *m = muet();
    if (m) return erreur("muet", m);
    if (*r && strcmp(r, "bleu") && strcmp(r, "spykorbe")) return erreur("bad_params", "registre : bleu ou spykorbe.");
    if (strlen(t) > 300) return erreur("bad_params", "Texte trop long : 300 octets au plus.");
    unsigned reg = *r ? (*r == 's' ? 2 : 1) : (unsigned)bleu_registre();
    if (atomic_load(&s_att)) return erreur("busy", "Une phrase attend déjà.");
    if (!t[strspn(t, " \t\r\n")]) t = bleu_phrase_libre(reg);
    if (!prevoit(reg, t)) return erreur("memory", "Pas assez de mémoire pour parler.");
    cJSON *p, *res = reussite(&p); if (!res) return NULL;
    cJSON_AddStringToObject(p, "texte", s_att_txt); cJSON_AddStringToObject(p, "registre", reg == 2 ? "spykorbe" : "bleu");
    cJSON_AddStringToObject(p, "statut", "prévu : la carte le dira dès le silence");
    return res;
}

/* ---- le petit LLM ---- */
static struct { void (*fin)(void *, cJSON *); void *ctx; bool dire; } s_llm;   /* une demande à la fois : bleu_llm.c le garantit */
static void llm_fini(void *a, const char *t, int jetons, int ms)
{
    (void)a; cJSON *r;
    if (!t) r = ms < 0 ? erreur("memory", "Pas assez de mémoire libre pour le LLM.") : erreur("vide", "Le LLM n'a rien écrit de lisible.");
    else {
        cJSON *p; r = reussite(&p);
        if (r) {
            cJSON_AddStringToObject(p, "texte", t); cJSON_AddNumberToObject(p, "jetons", jetons); cJSON_AddNumberToObject(p, "ms", ms);
            const char *m = s_llm.dire ? muet() : NULL;
            if (s_llm.dire) cJSON_AddStringToObject(p, "voix", m ? m : prevoit((unsigned)bleu_registre(), t) ? "prévue" : "occupée");
        }
    }
    s_llm.fin(s_llm.ctx, r);
}
bool bleu_outil_llm(const cJSON *params, void (*fin)(void *, cJSON *), void *ctx, cJSON **err)
{
    static atomic_int s_prend;
    const char *d = texte(params, "debut");
    *err = NULL;
    if (strlen(d) > 100) { *err = erreur("bad_params", "Début trop long : 100 octets au plus."); return false; }
    int z = 0; bool ok = false;
    if (atomic_compare_exchange_strong(&s_prend, &z, 1)) {
        typeof(s_llm) avant = s_llm;
        s_llm.fin = fin; s_llm.ctx = ctx; s_llm.dire = !strcmp(texte(params, "dire"), "on");
        ok = bleu_llm_texte(d, llm_fini, NULL);
        if (!ok) s_llm = avant;
        atomic_store(&s_prend, 0);
    }
    if (!ok) *err = erreur("busy", "Le LLM travaille déjà ou la mémoire interne manque ; réessayer.");
    return ok;
}

/* ---- lectures ---- */
static void snn(cJSON *p, bool tout)
{
    bleu_stats_t s; bleu_stats_get(&s);
    float r[11], fs, ws, lat[4]; orb_persona_raw(r, &fs, &ws, lat);
    cJSON_AddNumberToObject(p, "neurones", s.neurones); cJSON_AddNumberToObject(p, "base", s.base); cJSON_AddNumberToObject(p, "croissances", s.croissances);
    nombre(p, "surprise_faces", fs, .001f);
    if (!tout) return;
    cJSON *a = cJSON_AddArrayToObject(p, "activite_faces"); int m = 0;
    for (int f = 0; f < 11; f++) { cJSON_AddItemToArray(a, cJSON_CreateNumber(round(r[f] * 1000.) / 1000.)); if (r[f] > r[m]) m = f; }
    cJSON_AddNumberToObject(p, "face_la_plus_active", m);
}
static void jepa(cJSON *p, bool tout)
{
    bleu_stats_t s; bleu_stats_get(&s);
    float sk = 0, su = 0; int pret = 0; bleu_jepa_read(&sk, &su, &pret);
    cJSON_AddBoolToObject(p, "actif", s.jepa); cJSON_AddBoolToObject(p, "mesure_etablie", pret != 0);
    nombre(p, "gain_pourcent", sk * 100, .1f); nombre(p, "surprise", su, .001f); cJSON_AddNumberToObject(p, "pas_appris", s.pas);
    if (!tout || !s.n_hist) return;
    cJSON *a = cJSON_AddArrayToObject(p, "gain_pourcent_par_minute");
    for (int i = s.n_hist > 60 ? s.n_hist - 60 : 0; i < s.n_hist; i += 6) cJSON_AddItemToArray(a, cJSON_CreateNumber(s.hist[i] / 10.));
}
static void ecoute(cJSON *p, bool tout)
{
    char d[420]; unsigned ex, n, ok, mu; const char *der;
    bleu_ecoute_info(d, sizeof d, &ex, &n, &ok, &der, &mu);
    cJSON_AddNumberToObject(p, "exemples", ex); cJSON_AddNumberToObject(p, "entendues", n); cJSON_AddNumberToObject(p, "comprises", ok);
    cJSON_AddStringToObject(p, "derniere", der); cJSON_AddNumberToObject(p, "exemples_appris_de_muse", mu);
    { unsigned a, b, c, e, ph; bleu_ecoute_axes(&a, &b, &c, &e, &ph); cJSON_AddBoolToObject(p, "mode_prof", bleu_prof_actif());
      cJSON_AddNumberToObject(p, "demandes_apprises", a); cJSON_AddNumberToObject(p, "nb_demandes", b); cJSON_AddNumberToObject(p, "phrases_gardees", ph); }
    if (tout) cJSON_AddStringToObject(p, "demandes", d);
}
static cJSON *o_monde(void)
{
    static const char *const nom[11] = {"temps_de_calcul", "memoire_interne", "plus_grand_bloc", "psram", "signal_wifi", "recu", "envoye", "retard", "temperature", "batterie", "mouvement"};
    float g[11], fs, ws, lat[4], r[11]; int n = orb_monde_lit(g);
    if (!n) return erreur("arret", "Le modèle du matériel ne tourne pas.");
    cJSON *p, *res = reussite(&p); if (!res) return NULL;
    orb_persona_raw(r, &fs, &ws, lat); nombre(p, "surprise", ws, .001f);
    cJSON *o = cJSON_AddObjectToObject(p, "gain_pourcent");
    for (int j = 0; o && j < n; j++) nombre(o, nom[j], g[j] * 100, .1f);
    cJSON_AddStringToObject(p, "lecture", "Contre la meilleure prédiction naïve : positif = utile, négatif = moins bon, null = ce canal ne bouge pas.");
    return res;
}
static cJSON *o_etat(void)
{
    cJSON *p, *res = reussite(&p); if (!res) return NULL;
    bleu_stats_t s; bleu_stats_get(&s);
    cJSON *c = cJSON_AddObjectToObject(p, "snn"); if (c) snn(c, false);
    c = cJSON_AddObjectToObject(p, "jepa"); if (c) jepa(c, false);
    c = cJSON_AddObjectToObject(p, "ecoute"); if (c) ecoute(c, false);
    float js; int eng, ch; bleu_llm_info(&js, &eng, &ch);
    c = cJSON_AddObjectToObject(p, "llm");
    if (c) { cJSON_AddNumberToObject(c, "parametres_transformer", 327000); cJSON_AddBoolToObject(c, "engram", eng != 0); if (js > 0) nombre(c, "jetons_par_seconde", js, .1f); else cJSON_AddNullToObject(c, "jetons_par_seconde"); }
    const char *m = muet();
    cJSON_AddStringToObject(p, "voix", m ? m : bleu_voix_info() == 2 ? "parle" : "prête");
    static const char *const per[3] = {"auto", "bleu", "spykorbe"};
    int k = bleu_persona_get(); cJSON_AddStringToObject(p, "registre", per[k >= 0 && k < 3 ? k : 0]);
    { extern int bleu_interlocuteur(int *); int age, q = bleu_interlocuteur(&age);
      cJSON_AddStringToObject(p, "dernier_nomme", q == 0 ? "muse" : q == 1 ? "bleu" : q == 2 ? "spykorbe" : "personne"); if (q >= 0) cJSON_AddNumberToObject(p, "nomme_il_y_a_s", age); }
    cJSON_AddBoolToObject(p, "muse_et_voix_locale", bleu_duo());
    unsigned d, r; bleu_gout_info(&d, &r); cJSON_AddNumberToObject(p, "phrases_dites", d); cJSON_AddNumberToObject(p, "reactions", r);
    if (s.batt_mv > 0) cJSON_AddNumberToObject(p, "batterie_mv", s.batt_mv);
    if (s.temp_c >= 0) cJSON_AddNumberToObject(p, "temperature_puce_c", s.temp_c);
    if (s.cpu[0] >= 0) { cJSON *a = cJSON_AddArrayToObject(p, "charge_coeurs_pourcent"); for (int i = 0; i < 2; i++) cJSON_AddItemToArray(a, cJSON_CreateNumber(s.cpu[i])); }
    cJSON_AddNumberToObject(p, "memoire_interne_libre_ko", s.int_kb); cJSON_AddNumberToObject(p, "psram_libre_ko", s.psram_kb);
    cJSON_AddNumberToObject(p, "allumee_depuis_s", (double)(esp_timer_get_time() / 1000000));
    { bleu_flash_t f; bleu_flash_bilan(&f); cJSON *fl = cJSON_AddObjectToObject(p, "flash_ko");   /* issue 14 : l'occupation réelle */
      if (fl) { cJSON_AddNumberToObject(fl, "puce", f.puce / 1024); cJSON_AddNumberToObject(fl, "occupe", f.occupe / 1024); cJSON_AddNumberToObject(fl, "libre_dont_2e_appli", (f.puce - f.occupe) / 1024);
                cJSON_AddNumberToObject(fl, "appli", f.app / 1024); cJSON_AddNumberToObject(fl, "nvs", f.nvs / 1024); cJSON_AddNumberToObject(fl, "nvs_total", f.nvs_total / 1024);
                cJSON_AddNumberToObject(fl, "packs", f.packs / 1024); cJSON_AddNumberToObject(fl, "packs_place", f.packs_place / 1024);
                cJSON_AddNumberToObject(fl, "llm_et_engram", f.llm / 1024); cJSON_AddNumberToObject(fl, "voix", f.voix / 1024); } }
    return res;
}
static cJSON *o_registre(const cJSON *params)
{
    static const char *const per[3] = {"auto", "bleu", "spykorbe"};
    const char *m = texte(params, "mode"); int k = -1;
    for (int i = 0; i < 3; i++) if (!strcmp(m, per[i])) k = i;
    if (*m && k < 0) return erreur("bad_params", "mode : auto, bleu ou spykorbe.");
    if (k >= 0) bleu_persona_set(k);
    cJSON *p, *res = reussite(&p); if (!res) return NULL;
    k = bleu_persona_get();
    cJSON_AddStringToObject(p, "choisi", per[k >= 0 && k < 3 ? k : 0]); cJSON_AddStringToObject(p, "en_cours", bleu_registre() == 2 ? "spykorbe" : "bleu");
    return res;
}
static cJSON *o_culture(const cJSON *params)
{
    const char *g = texte(params, "genre"), *d = texte(params, "decennie"), *s = texte(params, "sujet"), *q = texte(params, "dire");
    int genre = !*g ? -1 : !strncmp(g, "comi", 4) ? 0 : !strncmp(g, "musi", 4) ? 1 : -2;
    int dec = !*d ? -1 : strstr(d, "80") ? 80 : strstr(d, "90") ? 90 : strstr(d, "00") ? 0 : -2;
    if (genre == -2 || dec == -2) return erreur("bad_params", "genre : comique ou musique ; decennie : 80, 90 ou 2000.");
    char *t = heap_caps_malloc(300, MALLOC_CAP_SPIRAM); bleu_ref_t r; unsigned reg = (unsigned)bleu_registre();   /* pas sur la pile de l'appelant */
    if (!t) return erreur("out_of_memory", "Pas de place.");
    if (!bleu_culture(reg, genre, dec, s, false, t, 300, &r)) { heap_caps_free(t); return erreur("not_found", "Rien là-dessus dans la base de la carte."); }
    cJSON *p, *res = reussite(&p); if (!res) { heap_caps_free(t); return NULL; }
    cJSON_AddStringToObject(p, "texte", t); cJSON_AddStringToObject(p, "famille", r.famille); cJSON_AddStringToObject(p, "humeur", r.humeur);
    cJSON *a = cJSON_AddObjectToObject(p, "choix");
    if (a) { cJSON_AddBoolToObject(a, "snn_a_vote", r.snn_vote); nombre(a, "chance_famille", r.p_famille, .01f); nombre(a, "chance_humeur", r.p_humeur, .01f); nombre(a, "surprise_jepa", r.jepa, .001f); }
    if (!strcmp(q, "on")) { const char *m = muet(); cJSON_AddStringToObject(p, "voix", m ? m : prevoit(reg, t) ? "prévue" : "occupée"); }
    heap_caps_free(t);
    return res;
}
static cJSON *o_savoir(const cJSON *params)   /* repris de la version DeepSeek */
{
    const char *q = texte(params, "sujet"); if (!*q) q = texte(params, "terme");
    char *t = heap_caps_malloc(1400, MALLOC_CAP_SPIRAM);
    if (!t) return erreur("out_of_memory", "Pas de place.");
    if (!savoir_texte(q, t, 1400)) { heap_caps_free(t); return erreur("not_found", "Rien la-dessus dans la base de la carte."); }
    cJSON *p, *res = reussite(&p); if (!res) { heap_caps_free(t); return NULL; }
    cJSON_AddStringToObject(p, "texte", t);
    if (!strcmp(texte(params, "dire"), "on")) { const char *m = muet(); cJSON_AddStringToObject(p, "voix", m ? m : prevoit((unsigned)bleu_registre(), t) ? "prevu" : "occupe"); }
    heap_caps_free(t);
    return res;
}
cJSON *bleu_outil(const char *nom, const cJSON *params)
{
    ESP_LOGI(TAG, "%s", nom);
    if (!strcmp(nom, "bleu.etat")) return o_etat();
    if (!strcmp(nom, "bleu.dis")) return o_dis(params);
    if (!strcmp(nom, "bleu.monde")) return o_monde();
    if (!strcmp(nom, "bleu.culture")) return o_culture(params);
    if (!strcmp(nom, "bleu.registre")) return o_registre(params);
    if (!strcmp(nom, "bleu.savoir")) return o_savoir(params);
    if (!strcmp(nom, "bleu.nouvelle_demande")) {
        const char *d = texte(params, "dit"), *rp = texte(params, "reponse"); int k;
        if (!*d || !*rp || strlen(rp) > 127) return erreur("bad_params", "dit et reponse (127 octets au plus) sont requis.");
        if (!bleu_demande_nouvelle(d, rp, &k)) return erreur(k == -2 ? "plein" : "refus", k == -2 ? "32 demandes à toi déjà." : "Refusé.");
        unsigned a, n = bleu_demandes_miennes(&a);
        cJSON *p, *res = reussite(&p);
        if (res) { cJSON_AddNumberToObject(p, "numero", k); cJSON_AddNumberToObject(p, "demandes_a_toi", n); cJSON_AddNumberToObject(p, "apprises", a);
                   cJSON_AddStringToObject(p, "suite", "Le propriétaire appuie et dit la phrase, deux fois."); }
        return res;
    }
    if (!strcmp(nom, "bleu.poids")) {
        char b1[24], b2[24], b3[24]; const char *b = texte(params, "bloc"), *li = champ(params, "ligne", b1, sizeof b1), *co = champ(params, "colonne", b2, sizeof b2), *v = champ(params, "valeur", b3, sizeof b3);
        char c[64];
        if (!*b) c[0] = 0; else if (!strcmp(v, "raz")) snprintf(c, sizeof c, "%s,raz", b);
        else if (*v) snprintf(c, sizeof c, "%s,%s,%s,%s", b, li, co, v); else snprintf(c, sizeof c, "%s", b);
        char *t = heap_caps_malloc(3000, MALLOC_CAP_SPIRAM); if (!t) return erreur("out_of_memory", "Pas de place.");
        orb_poids(c, t, 3000); cJSON *p, *res = reussite(&p); if (res) cJSON_AddStringToObject(p, "poids", t);
        heap_caps_free(t); return res;
    }
    if (!strcmp(nom, "bleu.discute")) {
        const char *t = texte(params, "texte"); if (!*t || strlen(t) > 300) return erreur("bad_params", "texte requis, 300 octets au plus.");
        char o[300]; const char *dn; int c = bleu_agent_repond(t, o, sizeof o, &dn);
        cJSON *p, *res = reussite(&p);
        if (res) { cJSON_AddStringToObject(p, "demande", c >= 0 ? dn : "aucune"); cJSON_AddStringToObject(p, "reponse_de_l_agent", o); }
        return res;
    }
    if (!strcmp(nom, "bleu.latent")) {
        char *t = heap_caps_malloc(1800, MALLOC_CAP_SPIRAM); if (!t) return erreur("out_of_memory", "Pas de place.");
        bleu_latent_texte(t, 1800); bleu_stats_t st; bleu_stats_get(&st);
        cJSON *p, *res = reussite(&p);
        if (res) { cJSON_AddStringToObject(p, "jepa", t); cJSON_AddNumberToObject(p, "neurones", orb_neurons()); cJSON_AddNumberToObject(p, "plafond_materiel", st.plafond); }
        heap_caps_free(t); return res;
    }
    if (!strcmp(nom, "bleu.examen")) {
        const char *ph = texte(params, "phrase"), *rz = texte(params, "raz");
        if (!strcmp(rz, "oui")) bleu_exam_raz();
        cJSON *p, *res;
        if (*ph) {
            if (strlen(ph) > 200) return erreur("bad_params", "phrase : 200 octets au plus.");
            char o[300]; int r = bleu_exam_phrase(ph, o, sizeof o);
            res = reussite(&p); if (res) { cJSON_AddStringToObject(p, "resultat", o); cJSON_AddBoolToObject(p, "note", r != -2); }
            return res;
        }
        unsigned n, j, f, rf, dok, dn, pa, pv, phr, ma, mn = bleu_demandes_miennes(&ma); bleu_exam_score(&n, &j, &f, &rf);
        bleu_ecoute_axes(&dok, &dn, &pa, &pv, &phr); float sk, su; int rd; bleu_jepa_read(&sk, &su, &rd);
        res = reussite(&p);
        if (res) {
            cJSON_AddNumberToObject(p, "questions", n); cJSON_AddNumberToObject(p, "justes", j); cJSON_AddNumberToObject(p, "fausses", f); cJSON_AddNumberToObject(p, "refusees", rf);
            cJSON_AddNumberToObject(p, "score_pct", n ? 100.0 * j / n : 0);
            cJSON_AddNumberToObject(p, "demandes_apprises", dok); cJSON_AddNumberToObject(p, "demandes_fixes", dn);
            cJSON_AddNumberToObject(p, "demandes_a_toi", mn); cJSON_AddNumberToObject(p, "demandes_a_toi_apprises", ma);
            cJSON_AddNumberToObject(p, "gain_jepa", sk); cJSON_AddBoolToObject(p, "jepa_pret", rd);
        }
        return res;
    }
    if (!strcmp(nom, "bleu.liens")) {
        char *t = heap_caps_malloc(1400, MALLOC_CAP_SPIRAM); if (!t) return erreur("out_of_memory", "Pas de place.");
        orb_liens(t, 1400, 6); cJSON *p, *res = reussite(&p); if (res) cJSON_AddStringToObject(p, "liens", t);
        heap_caps_free(t); return res;
    }
    if (!strcmp(nom, "bleu.lecon")) {
        unsigned reste; const char *d = bleu_prof_lecon(&reste);
        if (!bleu_prof_actif()) return erreur("prof_coupe", "Le mode prof est coupé (page Mesures, vue SAVOIR).");
        cJSON *p, *res = reussite(&p); if (!res) return NULL;
        cJSON_AddStringToObject(p, "dire", d ? d : "rien"); cJSON_AddNumberToObject(p, "demandes_a_apprendre", reste);
        return res;
    }
    void (*f)(cJSON *, bool) = !strcmp(nom, "bleu.snn") ? snn : !strcmp(nom, "bleu.jepa") ? jepa : !strcmp(nom, "bleu.ecoute") ? ecoute : NULL;
    if (!f) return erreur("unsupported", "Outil inconnu.");
    cJSON *p, *res = reussite(&p); if (res) f(p, true);
    return res;
}

/* ---- console ---- */
static void ecrit(void *ctx, cJSON *r)
{
    (void)ctx; char *t = r ? cJSON_PrintUnformatted(r) : NULL;
    printf("@outil %s\n", t ? t : "(memoire)"); cJSON_free(t); cJSON_Delete(r);
}
bool bleu_outils_console(const char *line)
{
    if (savoir_console(line)) return true;
    extern bool sound_play_banc(const char *);   /* sound_play.c */
    if (sound_play_banc(line)) return true;
    if (!strcmp(line, "outils")) {
        unsigned n = 0, k = bleu_outils_octets(&n);
        printf("@outils annonces=%u octets=%u :", n, k);
        for (int i = 0; i < bleu_outils_n; i++) printf(" %s", bleu_outils[i].nom);
        printf("\n"); return true;
    }
    bool link = !strncmp(line, "outil.link=", 11);
    if (!link && strncmp(line, "outil=", 6)) return false;
    char nom[24]; const char *q = line + (link ? 11 : 6), *b = strchr(q, ' '); size_t l = b ? (size_t)(b - q) : strlen(q);
    if (l >= sizeof nom) { printf("@outil nom trop long\n"); return true; }
    memcpy(nom, q, l); nom[l] = 0;
    if (link) {
        char *j = heap_caps_malloc(strlen(line) + 96, MALLOC_CAP_SPIRAM), *o = NULL;
        if (j) { sprintf(j, "{\"type\":\"req\",\"id\":\"banc\",\"method\":\"link.invoke\",\"command\":\"%s\",\"params\":%s}", nom, b ? b + 1 : "{}"); o = bleu_outil_banc(j); }
        printf("@outil.link %s\n", o ? o : "(aucune reponse)"); cJSON_free(o); heap_caps_free(j); return true;
    }
    cJSON *p = b ? cJSON_Parse(b + 1) : NULL, *r = NULL;
    if (b && !p) { printf("@outil JSON illisible\n"); return true; }
    if (!bleu_outil_connu(nom)) printf("@outil inconnu\n");
    else if (strcmp(nom, "bleu.llm")) ecrit(NULL, bleu_outil(nom, p));
    else if (!bleu_outil_llm(p, ecrit, NULL, &r)) ecrit(NULL, r);
    cJSON_Delete(p);
    return true;
}
