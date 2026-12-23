/* Essai hôte des deux personnalités de SpykOrbe (Ever-Gost).
 * Compile avec main/evergost.c ; n'utilise ni IDF ni carte. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "evergost.h"
#include "persona.h"

static int g_checks;
#define CHECK(x) do { if (!(x)) { printf("ECHEC ligne %d: %s\n", __LINE__, #x); return 1; } g_checks++; } while (0)

int main(void)
{
    /* 1. Détection des appellations */
    CHECK(eg_perso_detect("Hé le Bleu, tu dors ?") == EG_PERSO_BLEU);
    CHECK(eg_perso_detect("le bleu") == EG_PERSO_BLEU);
    CHECK(eg_perso_detect("Alors, le bleu, au rapport !") == EG_PERSO_BLEU);
    CHECK(eg_perso_detect("Spykorbe, éclairez-moi sur le temps.") == EG_PERSO_SPYKORBE);
    CHECK(eg_perso_detect("bonjour SpykOrbe") == EG_PERSO_SPYKORBE);
    CHECK(eg_perso_detect("spyk orbe") == EG_PERSO_SPYKORBE);
    CHECK(eg_perso_detect("parle-moi de la couleur bleue") == EG_PERSO_AUTO);
    CHECK(eg_perso_detect("une histoire sans appellation") == EG_PERSO_AUTO);
    CHECK(eg_perso_detect("le bleu de tes yeux") == EG_PERSO_BLEU); /* appellation explicite « le bleu » */
    CHECK(eg_perso_detect("") == EG_PERSO_AUTO);
    char longturn[200];
    memset(longturn, 'a', 150); longturn[150] = 0;
    CHECK(eg_perso_detect(longturn) == EG_PERSO_AUTO);
    CHECK(eg_perso_observe(EG_PERSO_AUTO, "salut") == EG_PERSO_AUTO);
    CHECK(eg_perso_observe(EG_PERSO_BLEU, "salut") == EG_PERSO_BLEU);
    CHECK(eg_perso_observe(EG_PERSO_BLEU, "Spykorbe au rapport") == EG_PERSO_SPYKORBE);
    CHECK(eg_perso_count(EG_PERSO_BLEU) == 16);
    CHECK(eg_perso_count(EG_PERSO_SPYKORBE) == 12);

    /* 2. Non-régression des corpus Ever-Gost existants */
    eg_state_t s;
    memset(&s, 0, sizeof s);
    eg_answer_t a, b;
    CHECK(eg_reply_count() == 120);
    CHECK(eg_reference_count() == 201);
    CHECK(eg_clin_count() == 12);
    CHECK(eg_cult_joke_count() == 32);
    CHECK(eg_consult(&s, "reflexe", "le bleu tu dors", &a));
    CHECK(!strcmp(a.id, "D010"));
    CHECK(eg_consult(&s, "replique", NULL, &a));
    CHECK(a.id[0] == 'R');
    CHECK(eg_consult(&s, "reference", "OSS 117", &a));
    CHECK(a.id[0] == 'C');
    CHECK(eg_consult(&s, "blague", NULL, &a));
    CHECK(!strcmp(a.id, "joke"));
    CHECK(eg_consult(&s, "clin_doeil", NULL, &a));
    CHECK(a.id[0] == 'Q');
    CHECK(eg_consult(&s, "personnel", NULL, &b) == false); /* pas de fichier perso sur l'hôte */

    /* 3. Registre neutre : persona historique, puis personnalite = soutenu par défaut */
    eg_state_t n;
    memset(&n, 0, sizeof n);
    CHECK(eg_consult(&n, "persona", NULL, &a));
    CHECK(!strcmp(a.id, "persona"));
    CHECK(strstr(a.text, "Ormesson") != NULL);
    CHECK(eg_consult(&n, "personnalite", NULL, &a));
    CHECK(!strcmp(a.id, "S001"));
    CHECK(eg_consult(&n, "personnalite", NULL, &a));
    CHECK(!strcmp(a.id, "S002"));

    /* 4. « le bleu » active le registre beauf, persiste et tourne */
    CHECK(eg_consult(&n, "persona", "le bleu", &a));
    CHECK(!strcmp(a.id, "persona_bleu"));
    CHECK(!strcmp(a.category, "beauf"));
    CHECK(n.perso == EG_PERSO_BLEU);
    CHECK(strstr(a.text, "Brice de Nice") && strstr(a.text, "Fatal Bazooka") &&
          strstr(a.text, "OSS 117") && strstr(a.text, "Les Inconnus") &&
          strstr(a.text, "Les Nuls") && strstr(a.text, "Kaamelott"));
    CHECK(strstr(a.text, "ne récite pas") != NULL);
    CHECK(eg_consult(&n, "persona", NULL, &b));
    CHECK(!strcmp(b.id, "persona_bleu"));
    CHECK(eg_consult(&n, "personnalite", NULL, &a));
    CHECK(!strcmp(a.id, "B001"));
    CHECK(!strcmp(a.category, "beauf"));
    CHECK(eg_consult(&n, "personnalite", NULL, &a));
    CHECK(!strcmp(a.id, "B002"));
    for (int i = 0; i < 14; i++) { CHECK(eg_consult(&n, "personnalite", NULL, &a)); CHECK(a.id[0] == 'B' && a.text && *a.text); }
    CHECK(eg_consult(&n, "personnalite", NULL, &a));
    CHECK(!strcmp(a.id, "B001")); /* 16 lignes, retour au début */
    CHECK(eg_consult(&n, "personnalite", "B005", &a) && !strcmp(a.id, "B005"));
    CHECK(eg_consult(&n, "personnalite", "S001", &a) == false);

    /* 5. « Spykorbe » bascule vers le registre soutenu et remet la rotation */
    CHECK(eg_consult(&n, "persona", "Spykorbe", &a));
    CHECK(!strcmp(a.id, "persona_spykorbe"));
    CHECK(!strcmp(a.category, "soutenu"));
    CHECK(n.perso == EG_PERSO_SPYKORBE);
    CHECK(strstr(a.text, "vouvoiement") && strstr(a.text, "philosophiques"));
    CHECK(eg_consult(&n, "persona", NULL, &b));
    CHECK(!strcmp(b.id, "persona_spykorbe"));
    CHECK(eg_consult(&n, "personnalite", NULL, &a));
    CHECK(!strcmp(a.id, "S001"));
    for (int i = 0; i < 11; i++) { CHECK(eg_consult(&n, "personnalite", NULL, &a)); CHECK(a.id[0] == 'S' && a.text && *a.text); }
    CHECK(!strcmp(a.id, "S012"));
    CHECK(eg_consult(&n, "personnalite", "soutenu", &a) && a.id[0] == 'S');

    /* 6. Représentation SNN + world model + latents */
    eg_rep_t r1, r2;
    float calm[11], vif[11], lat[4] = { .8f, -.4f, .3f, .1f };
    for (int f = 0; f < 11; f++) { calm[f] = .10f; vif[f] = (f % 2) ? .95f : .05f; }
    eg_rep_eval(&r1, vif, 1.2f, 2.0f, lat);
    eg_rep_eval(&r2, calm, 0.f, .15f, lat);
    CHECK(isfinite(r1.bleu) && r1.bleu >= 0.f && r1.bleu <= 1.f);
    CHECK(isfinite(r1.spykorbe) && r1.spykorbe >= 0.f && r1.spykorbe <= 1.f);
    CHECK(isfinite(r1.vigueur) && isfinite(r1.ouverture));
    CHECK(r1.bleu > r2.bleu);
    CHECK(r2.spykorbe > r1.spykorbe);
    eg_rep_t c1 = r1, c2;
    eg_rep_eval(&c2, vif, 1.2f, 2.0f, lat);
    CHECK(!memcmp(&c1, &c2, sizeof c1));
    float bad[11]; for (int f = 0; f < 11; f++) bad[f] = NAN;
    float blat[4] = { INFINITY, -INFINITY, NAN, 1e30f };
    eg_rep_eval(&c2, bad, NAN, INFINITY, blat);
    CHECK(isfinite(c2.bleu) && c2.bleu >= 0.f && c2.bleu <= 1.f);
    CHECK(isfinite(c2.spykorbe) && c2.spykorbe >= 0.f && c2.spykorbe <= 1.f);
    eg_rep_t z;
    memset(&z, 0, sizeof z);
    eg_rep_eval(&z, calm, 0.f, .15f, lat);
    printf("représentation calme  : bleu=%.3f spykorbe=%.3f vigueur=%.3f ouverture=%.3f\n", r2.bleu, r2.spykorbe, r2.vigueur, r2.ouverture);
    printf("représentation vive   : bleu=%.3f spykorbe=%.3f vigueur=%.3f ouverture=%.3f\n", r1.bleu, r1.spykorbe, r1.vigueur, r1.ouverture);
    printf("persona_bleu: %.70s...\n", eg_style_bleu);
    printf("persona_spykorbe: %.70s...\n", eg_style_spykorbe);

    printf("OK %d vérifications, 0 échec\n", g_checks);
    return 0;
}
