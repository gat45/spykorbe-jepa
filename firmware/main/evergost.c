#define EG_SPYKORBE 1
#include "evergost.h"
#include "eg_dialogue.h"
#include "persona.h"
#include "evergost_corpus.h"
#include "culture.h"
#include "cult_jokes.h"
#include "cult_clins.h"
#if __has_include("evergost_personal.h")
#include "evergost_personal.h"
#define EG_PERSONAL_ENABLED 1
#endif
#include <string.h>
#define COUNT(x) (sizeof(x)/sizeof((x)[0]))
static const char personality[] =
    EG_DISPLAY_NAME ", français soutenu, vouvoiement. SpykOrbe vous ramène immédiatement au registre lettré de Jean d’Ormesson. Référence directe avant toute parole, sans annoncer de recherche. "
    "Second degré uniquement après une interpellation ludique directe « le Bleu » dans ce tour. "
    "Une pique puis retour immédiat au vouvoiement soutenu. Jamais sur une simple couleur, "
    "une citation, un réveil technique, un arrêt ou une demande sérieuse. "
    "Pour le jeu, reflexe reçoit le tour entier. Si delivery=verbatim, dites seulement text.";
static const char *const jokes[]={
    "Mon processeur a demandé des vacances. Je lui ai accordé un cycle. Il n'avait pas précisé lequel.",
    "Mon Wi-Fi est philosophe : il cherche du sens, mais il perd souvent le réseau.",
    "J'ai essayé de faire du sport avec mon microcontrôleur. Il a préféré garder la forme d'onde.",
    "J'ai invité un condensateur à dîner. Il était déjà chargé. Il est quand même venu pour se décharger.",
    "Mon programme a demandé une augmentation. Je lui ai donné deux octets. Il s'estime désormais capitaliste.",
    "Pourquoi le robot a refusé la sieste ? Il avait peur de se réveiller en mode avion."
};
/* ASCII case folding and separator normalization; bytes of non-ASCII text
 * are preserved. Explicit aliases handle the user's common spellings. */
static unsigned char folded(unsigned char c){
    if(c>='A'&&c<='Z')return (unsigned char)(c+('a'-'A'));
    if(c=='_'||c=='-'||c==' '||c=='\t')return ' ';
    return c;
}
static bool key_equal(const char *a,const char *b){
    while(*a||*b){
        while(folded((unsigned char)*a)==' ')a++;
        while(folded((unsigned char)*b)==' ')b++;
        if(folded((unsigned char)*a)!=folded((unsigned char)*b))return false;
        if(!*a)return true;
        a++;b++;
    }
    return true;
}
static const struct {const char *alias,*group;} group_aliases[]={
    {"Fatal Bazook","fatal_bazooka"},{"Fatal Bazooka","fatal_bazooka"},
    {"Fatal","fatal_bazooka"},{"OSS 117","oss117"},{"OSS 177","oss117"},
    {"OSS177","oss117"},{"Hubert","oss117"},{"Brice","brice_de_nice"},
    {"Brice de Nice","brice_de_nice"},{"les inconnue","les_inconnus"},
    {"les inconnues","les_inconnus"},{"les inconnus","les_inconnus"},
    {"inconnus","les_inconnus"},{"les nuls","les_nuls"},{"Le Splendid","splendid"},
    {"Kaamelott","series_cultes"},{"humour télé","series_cultes"},
    {"musique humour","musique_parodie"}
};
static const char *group_for(const char *key){
    for(size_t i=0;i<COUNT(group_aliases);i++)
        if(key_equal(key,group_aliases[i].alias))return group_aliases[i].group;
    return key;
}
static bool ref_group(size_t i,const char *key){
    if(key_equal(key,eg_refs[i].category))return true;
    if(!strcmp(key,"oss117")&&!strcmp(eg_refs[i].id,"C002"))return true;
    if(!strcmp(key,"brice_de_nice")&&!strcmp(eg_refs[i].id,"C006"))return true;
    if(!strcmp(key,"series_cultes")&&!strcmp(eg_refs[i].id,"C041"))return true;
    if(!strcmp(key,"les_nuls")&&!strcmp(eg_refs[i].id,"C008"))return true;
    if(!strcmp(key,"splendid")&&(!strcmp(eg_refs[i].id,"C007")||!strcmp(eg_refs[i].id,"C010")))return true;
    return false;
}
static bool cult_joke(eg_state_t *s,const char *key,eg_answer_t *out){
    const char *group=group_for(key);
    uint8_t *cursor=&s->cult_cursor;
    for(size_t j=0;j<COUNT(eg_cult_jokes);j++){
        size_t i=(*cursor+j)%COUNT(eg_cult_jokes);
        if(key_equal(group,eg_cult_jokes[i].category)||key_equal(key,eg_cult_jokes[i].id)){
            *out=(eg_answer_t){eg_cult_jokes[i].id,eg_cult_jokes[i].category,eg_cult_jokes[i].context,eg_cult_jokes[i].text};
            *cursor=(unsigned)((i+1)%COUNT(eg_cult_jokes));return true;
        }
    }
    return false;
}
static bool clin(eg_state_t *s,const char *key,eg_answer_t *out){
    const char *group=group_for(key);
    for(size_t j=0;j<COUNT(eg_clins);j++){
        size_t i=(s->clin_cursor+j)%COUNT(eg_clins);
        if(!*key||key_equal(key,eg_clins[i].id)||key_equal(key,eg_clins[i].cue)||
           key_equal(key,eg_clins[i].text)||key_equal(group,eg_clins[i].category)){
            *out=(eg_answer_t){eg_clins[i].id,eg_clins[i].category,eg_clins[i].context,eg_clins[i].text};
            s->clin_cursor=(unsigned)((i+1)%COUNT(eg_clins));return true;
        }
    }
    return false;
}
static bool personal(eg_state_t *s,const char *key,eg_answer_t *out){
#ifdef EG_PERSONAL_ENABLED
    for(size_t j=0;j<COUNT(eg_personal);j++){
        size_t i=(s->personal_cursor+j)%COUNT(eg_personal);
        if(!*key||key_equal(key,eg_personal[i].id)||key_equal(key,eg_personal[i].category)){
            *out=(eg_answer_t){eg_personal[i].id,eg_personal[i].category,eg_personal[i].context,eg_personal[i].text};
            s->personal_cursor=(unsigned)((i+1)%COUNT(eg_personal));return true;
        }
    }
#else
    (void)s;(void)key;(void)out;
#endif
    return false;
}
_Static_assert(COUNT(eg_refs)<=UINT16_MAX && COUNT(eg_examples)<=UINT16_MAX, "index overflow");
_Static_assert(COUNT(eg_clins)<=UINT8_MAX && COUNT(eg_cult_jokes)<=UINT8_MAX &&
               COUNT(jokes)<=UINT8_MAX, "rotation overflow");
size_t eg_clin_count(void){return COUNT(eg_clins);}
size_t eg_cult_joke_count(void){return COUNT(eg_cult_jokes);}
size_t eg_reply_count(void){return COUNT(eg_examples);}
size_t eg_reference_count(void){return COUNT(eg_refs);}
/* Remplacé sur la carte par bleu.c (représentation SNN + world model + latents) ;
 * ce repli nul permet les essais hôte sans le matériel. */
__attribute__((weak)) void orb_persona_rep(eg_rep_t *out){if(out)eg_rep_eval(out,0,0,1,0);}
bool eg_consult(eg_state_t *s,const char *kind,const char *key,eg_answer_t *out){
    if(!s||!kind||!out||strlen(kind)>16||(key&&strlen(key)>128))return false;
    if(!key)key="";
    uint8_t kp=EG_PERSO_AUTO;
    if(!strcmp(kind,"persona")||!strcmp(kind,"personnalite")){
        kp=eg_perso_detect(key);
        if(!kp&&key_equal(key,"bleu"))kp=EG_PERSO_BLEU;
        if(!kp&&key_equal(key,"beauf"))kp=EG_PERSO_BLEU;
        if(!kp&&key_equal(key,"spykorbe"))kp=EG_PERSO_SPYKORBE;
        if(!kp&&key_equal(key,"soutenu"))kp=EG_PERSO_SPYKORBE;
    }
    if(!strcmp(kind,"persona")){
        uint8_t before=s->perso;
        if(kp)s->perso=kp;
        if(s->perso!=before)s->perso_cursor=0;
        if(s->perso==EG_PERSO_BLEU){*out=(eg_answer_t){"persona_bleu","beauf","Consignes de style « le bleu »",eg_style_bleu};return true;}
        if(s->perso==EG_PERSO_SPYKORBE){*out=(eg_answer_t){"persona_spykorbe","soutenu","Consignes de style « Spykorbe »",eg_style_spykorbe};return true;}
        if(!*key){*out=(eg_answer_t){"persona","persona","Règles de style",personality};return true;}
        return false;
    }
    if(!strcmp(kind,"personnalite")){
        uint8_t p=kp?kp:s->perso;
        if(p!=EG_PERSO_BLEU&&p!=EG_PERSO_SPYKORBE)p=EG_PERSO_SPYKORBE;
        const eg_perso_line_t *t=p==EG_PERSO_BLEU?eg_perso_bleu:eg_perso_spykorbe;
        size_t n=eg_perso_count(p),j=0;
        const char *lk=kp?"":key;   /* bleu/beauf/spykorbe/soutenu choisit le registre, pas une ligne */
        if(*lk){bool hit=false;for(j=0;j<n;j++)if(key_equal(lk,t[j].id)||key_equal(lk,t[j].context)){hit=true;break;}if(!hit)return false;}
        else j=s->perso_cursor%n;
        *out=(eg_answer_t){t[j].id,t[j].category,t[j].context,t[j].text};
        s->perso_cursor=(uint8_t)((j+1)%n);
        return true;
    }
    bool direct=!strcmp(kind,"reflexe");
    if(direct||!strcmp(kind,"replique")||!strcmp(kind,"clin_doeil")){
        const eg_line_t *line=eg_dialogue(key,&s->blue_cursor);
        if(line){
            *out=(eg_answer_t){line->id,line->category,"Réplique seule",line->text};
            return true;
        }
        if(direct)return false;
    }
    if(!strcmp(kind,"clin_doeil"))return clin(s,key,out);
    if(!strcmp(kind,"personnel"))return personal(s,key,out);
    if(!strcmp(kind,"blague")&&!*key){unsigned i=s->joke_cursor%COUNT(jokes);s->joke_cursor=(uint8_t)((i+1)%COUNT(jokes));*out=(eg_answer_t){"joke","blague","Blague originale",jokes[i]};return true;}
    if(!strcmp(kind,"blague")&&*key)return cult_joke(s,key,out);
    if(!strcmp(kind,"replique")){
        if(eg_orbe_greeting(key))key="R071";
        for(size_t j=0;j<COUNT(eg_examples);j++){
            size_t i=(s->reply_cursor+j)%COUNT(eg_examples);
            if(!*key||!strcmp(key,eg_examples[i].id)||!strcmp(key,eg_examples[i].category)||!strcmp(key,eg_examples[i].situation)){
                *out=(eg_answer_t){eg_examples[i].id,eg_examples[i].category,eg_examples[i].situation,eg_examples[i].reply};
                s->reply_cursor=(unsigned)((i+1)%COUNT(eg_examples));return true;
            }
        }
    }
    if(!strcmp(kind,"replique")&&*key)return cult_joke(s,key,out);
    if(!strcmp(kind,"reference")){
        if(key_equal(key,"il va faire tout noir")||key_equal(key,"il va faire noir"))key="Ça va être tout noir !";
        const char *group=group_for(key);
        /* Preserve exact ID/title lookups before rotating by family. */
        for(size_t i=0;*key&&i<COUNT(eg_refs);i++){
            if(!strcmp(key,eg_refs[i].id)||!strcmp(key,eg_refs[i].title)){
                *out=(eg_answer_t){eg_refs[i].id,eg_refs[i].category,eg_refs[i].title,eg_refs[i].angle};
                s->ref_cursor=(unsigned)((i+1)%COUNT(eg_refs));return true;
            }
        }
        for(size_t j=0;j<COUNT(eg_refs);j++){
            size_t i=(s->ref_cursor+j)%COUNT(eg_refs);
            if(!*key||key_equal(key,eg_refs[i].id)||ref_group(i,group)||key_equal(key,eg_refs[i].title)){
                *out=(eg_answer_t){eg_refs[i].id,eg_refs[i].category,eg_refs[i].title,eg_refs[i].angle};
                s->ref_cursor=(unsigned)((i+1)%COUNT(eg_refs));return true;
            }
        }
    }
    return false;
}
