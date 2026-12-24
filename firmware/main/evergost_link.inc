/* Included by noise_control.cpp after queue_result; uses existing encrypted
 * Muse Link, not a second web service or new remote hardware privileges. */
extern "C" {
#include "evergost.h"
}
#include <cstdio>
#include "eg_dialogue.h"
#include "persona.h"
extern "C" void orb_persona_rep(eg_rep_t *out);
extern "C" int bleu_persona_get(void);
extern "C" void bleu_persona_set(int p);
static eg_state_t eg_link_state;
/* Synchronise le registre avec la NVS (« perso ») et mémorise l'appellation du tour. */
static void eg_perso_sync(void)
{
    int p=bleu_persona_get();
    if(p>=0 && p<=2 && (uint8_t)p!=eg_link_state.perso) {
        eg_link_state.perso=(uint8_t)p;
        eg_link_state.perso_cursor=0;
    }
}
static bool eg_perso_apply(const char *turn)
{
    if(!turn) return false;
    uint8_t d=eg_perso_detect(turn);
    char norm[129];
    if(!d && eg_fold_turn(norm,turn)) {
        if(!strcmp(norm,"bleu")||!strcmp(norm,"beauf")||!strcmp(norm,"le bleu")) d=EG_PERSO_BLEU;
        else if(!strcmp(norm,"spykorbe")||!strcmp(norm,"soutenu")||!strcmp(norm,"spyk orbe")||!strcmp(norm,"skyorbe")) d=EG_PERSO_SPYKORBE;
    }
    if(!d) return false;
    if(d!=eg_link_state.perso || bleu_persona_get()!=d) {
        eg_link_state.perso=d;
        eg_link_state.perso_cursor=0;
        bleu_persona_set(d);
    }
    return true;
}
static const struct {const char *phrase,*id;} rep_alias[]={
    {"je suis pas chasseur","A01"},
    {"je ne suis pas chasseur","A01"},
    {"j suis pas chasseur","A01"},
    {"jsuis pas chasseur","A01"},
    {"chuis pas chasseur","A01"},
    {"suis pas chasseur","A01"},
    {"j suis pas chasseur mais","A01"},
    {"je suis pas chasseur mais","A01"},
    {"je ne suis pas chasseur mais","A01"},
    {"la cartouche de sebastien patoche","A01"},
    {"je suis pas chasseur patoche","A01"},
    {"je suis pas chasseur la chanson","A01"},
    {"je suis pas chasseur mais je lui mettrais bien","A01"},
    {"je suis pas chasseur mais je lui mettrais bien une cartouche","A01"},
    {"je ne suis pas chasseur mais je lui mettrais bien une cartouche","A01"},
    {"je suis pas chasseur les inconnus","A02"},
    {"je suis pas chasseur le sketch","A02"},
    {"je suis pas chasseur mais un bon chasseur","A02"},
    {"la galinette","A02"},
    {"la galinette cendree","A02"},
    {"galinette cendree","A02"},
    {"le bon et le mauvais chasseur","A02"},
    {"un bon et un mauvais chasseur","A02"},
    {"et le bon chasseur","A02"},
    {"le bon chasseur","A02"},
    {"le mauvais chasseur","A02"},
    {"quelle difference entre un bon et un mauvais chasseur","A02"},
    {"quelle est la difference entre le bon et le mauvais chasseur","A02"},
    {"les chasseurs des inconnus","A02"},
    {"c est pas faux","A03"},
    {"c est pas faux perceval","A03"},
    {"ca farte","A04"},
    {"alors ca farte","A04"},
    {"j aime les panoramas","A05"},
    {"tu bluffes martoni","A06"},
    {"tu bluffes martony","A06"},
    {"prenez un chewing gum emile","A06"},
    {"c est fin c est tres fin","A07"},
    {"c est fin c est tres fin ca se mange sans faim","A07"},
    {"j ai glisse chef","A08"},
    {"le lundi c est ravioli","A09"},
    {"fous ta cagoule","A10"},
    {"fout ta cagoule","A10"},
    {"ca va etre tout noir","A11"},
    {"il va faire tout noir","A11"},
    {"il va faire noir","A11"},
    {"mauvaise foi nocturne","A12"},
};
static const struct {const char *phrase,*id;} rep_sortie[]={
    {"Je vous écoute, Monsieur.","A00"},
    {"Pas chasseur, mais le refrain, tu l’as dans le viseur. Vous songez à La Cartouche, de Sébastien Patoche.","D015"},
    {"La galinette vient de poser sa démission. Vous évoquez Les Chasseurs, des Inconnus.","D016"},
    {"La Cartouche, de Sébastien Patoche.","A01"},
    {"Les Chasseurs, des Inconnus. La fameuse galinette cendrée.","A02"},
    {"Perceval, dans Kaamelott.","A03"},
    {"Brice de Nice.","A04"},
    {"Hubert Bonisseur de La Bath, dans OSS 117.","A05"},
    {"La Cité de la peur, des Nuls.","A06"},
    {"Le Père Noël est une ordure.","A07"},
    {"Mais où est donc passée la septième compagnie ?","A08"},
    {"La vie est un long fleuve tranquille.","A09"},
    {"Fous ta cagoule, de Fatal Bazooka.","A10"},
    {"RRRrrrr !!!, d’Alain Chabat.","A11"},
    {"Mauvaise foi nocturne, de Fatal Bazooka.","A12"},
};
static const struct {const char *phrase,*id;} rep_autre[]={
    {"non l autre",""},
    {"non l autre ref",""},
    {"non l autre reference",""},
    {"l autre",""},
    {"et l autre",""},
    {"non pas celle la",""},
    {"non les inconnus","A02"},
    {"non le sketch","A02"},
    {"non la chanson","A01"},
    {"non patoche","A01"},
    {"non sebastien patoche","A01"},
};
static const char *const rep_noms[]={"spykorbe","spyk orbe","spikorbe","spik orbe","spyke orbe","spike orbe","spike orb","spyk orb"};
/* Un résultat résolu localement, jamais de texte d’attente. Seuls le choix, la session et une échéance survivent au tour. */
struct rep_memo_t { noise_ctrl_session_generation_t session; int64_t until; bool song; };
static rep_memo_t rep_memo{};
static const char *rep_direct(const char *key, bool reflexe, const char *indice,
                              const rep_memo_t &old, noise_ctrl_session_generation_t session,
                              int64_t now, eg_answer_t *out) {
    char norm[129];
    if(!eg_fold_turn(norm,key))return nullptr;
    const char *s=norm,*id=nullptr;
    (void)(eg_prefix(&s,"he") || eg_prefix(&s,"hey") || eg_prefix(&s,"eh"));
    bool formal=false, correction=false;
    for(const char *name:rep_noms) {
        if(!strcmp(s,name)){id="A00";formal=true;break;}
        if(eg_prefix(&s,name)){formal=true;break;}
    }
    const bool bleu=!formal && eg_prefix(&s,"le bleu");
    if(!formal && old.session==session && old.until>now) {
        for(auto &a:rep_autre) if(!strcmp(a.phrase,s)) {
            id=*a.id?a.id:(old.song?"A02":"A01");correction=true;break;
        }
    }
    if(!id)for(auto &a:rep_alias)if(!strcmp(a.phrase,s)){id=a.id;break;}
    if(!id || (reflexe && !strcmp(id,"A11")))return nullptr;
    const size_t n=strlen(s);
    if(!strcmp(id,"A01") && indice && !strcmp(indice,"sketch") && n>=12 && !strcmp(s+n-12,"pas chasseur"))
        id="A02";
    if(!correction && (!strcmp(id,"A01") || !strcmp(id,"A02"))) {
        bool song=!strcmp(id,"A01");
        rep_memo={session,now+15000000LL,song};
        if(bleu)id=song?"D015":"D016";
    }
    for(auto &p:rep_sortie) if(!strcmp(p.id,id)) {
        *out={id,"direct","Dire uniquement text",p.phrase};
        return p.phrase;
    }
    return nullptr;
}
/* Le modèle transmet le tour. Le gadget ne peut pas certifier sa transcription. */
static bool eg_link_select(const char *kind, const char *key, const char *turn,
                            const char *indice, const rep_memo_t &old, noise_ctrl_session_generation_t session,
                            int64_t now, eg_answer_t *out, char *response, size_t cap)
{
    if (!kind || !out || !response || !cap || (key && strlen(key)>128)) return false;
    bool reflexe=!strcmp(kind,"reflexe"), reference=!strcmp(kind,"reference");
    if (indice && (turn || (!reflexe && !reference) || (strcmp(indice,"sketch") && strcmp(indice,"chanson")))) return false;
    if (!strcmp(kind,"persona") || !strcmp(kind,"personnalite")) {
        if (turn && strlen(turn)>128) return false;
        return eg_consult(&eg_link_state,kind,key,out);
    }
    if (!turn && key && (reference || reflexe) && rep_direct(key,reflexe,indice,old,session,now,out)) return true;
    if (indice || (reference && (!key || !*key))) return false;
    if (!strcmp(kind,"reference") || !strcmp(kind,"reflexe"))
        return !turn && eg_consult(&eg_link_state,kind,key,out);
    char normalized[129];
    if (!eg_fold_turn(normalized,turn)) return false;
    const char *s = normalized;
    (void)(eg_prefix(&s,"he") || eg_prefix(&s,"hey") || eg_prefix(&s,"eh"));
    if (!eg_prefix(&s,"le bleu")) return false;
    const bool gag = !strcmp(kind,"blague") &&
        (!strcmp(s,"une blague") || !strcmp(s,"raconte une blague") || !strcmp(s,"fais moi rire"));
    const bool quip = !strcmp(kind,"replique") &&
        (!strcmp(s,"vanne moi") || !strcmp(s,"une replique") || !strcmp(s,"casse moi"));
    const bool wink = !strcmp(kind,"clin_doeil") && !strcmp(s,"un clin d oeil");
    const bool personal = !strcmp(kind,"personnel") && !strcmp(s,"une reference personnelle");
    if (!gag && !quip && !wink && !personal) return false;
    if (!eg_consult(&eg_link_state,kind,key,out) || !out->text || !out->id || out->id[0]=='D') return false;
    int n = snprintf(response,cap,"%s Je vous écoute, Monsieur.",out->text);
    if (n<0 || (size_t)n>=cap) return false;
    out->text=response;
    return true;
}

extern "C" size_t notes_text(const char *name, char *out, size_t cap);
extern "C" size_t notes_find(const char *q, char *out, size_t cap);
extern "C" bool bleu_api_on(void);
extern "C" void bleu_jepa_read(float *skill, float *surprise, int *ready);   /* bleu_jepa.h */
extern "C" bool notes_append(const char *name, const char *txt);   /* refs.py */
extern "C" void bleu_api_set(bool on);
/* 23/12 : la base commune SNN/monde (bleu_jepa.h) colore la consigne que Muse suit. */
static bool eg_add_jepa(cJSON *payload, cJSON *rr){
    float sk=0,su=0; int ok=0; bleu_jepa_read(&sk,&su,&ok);
    if(!ok) return true;
    const char *elan = su>.5f ? "vif : le Bleu est remué, phrases courtes et réactives"
                     : su>.2f ? "attentif : ton normal, une relance possible"
                              : "posé : calme, réponse brève";
    return cJSON_AddNumberToObject(rr,"jepa_surprise",su) && cJSON_AddNumberToObject(rr,"jepa_skill",sk)
        && cJSON_AddStringToObject(payload,"elan",elan);
}
#include "bleu_outils.h"
struct bo_link_t { noise_ctrl_session_generation_t session; char *id; };
static void bo_rend(void *ctx, cJSON *result){   /* tâche du LLM : la réponse part par la file de Link */
    bo_link_t *l=static_cast<bo_link_t *>(ctx);
    if(result)queue_result(l->session,l->id,result);
    free(l->id);free(l);
}
static void evergost_register(cJSON *commands){
    if(muse_bootguard_mode()==MUSE_BOOT_SAFE)return;
    for(int i=0;i<bleu_outils_n;i++){
        const bleu_outil_t &o=bleu_outils[i];
        cJSON *opt=nullptr;
        for(int k=0;k<4;k++)if(o.param[k]){if(!opt)opt=cJSON_CreateObject();if(opt)cJSON_AddItemToObject(opt,o.param[k],string_param(o.aide[k]));}
        add_command(commands,o.nom,o.desc,nullptr,opt);
    }
    {   /* notes.py */
        cJSON *opt=cJSON_CreateObject();
        if(opt){cJSON_AddItemToObject(opt,"nom",string_param("Nom d une note, vide = toutes."));
            cJSON_AddItemToObject(opt,"cherche",string_param("Un mot : renvoie seulement les lignes qui le contiennent (ex. une réplique dans references.md)."));
            add_command(commands,"bleu.notes","Notes .md du propriétaire sur la carte (goûts, références, souvenirs). Lire avant une réponse personnelle. Avec cherche, trouve une référence enregistrée.",nullptr,opt);}
        cJSON *req=cJSON_CreateObject();
        if(req){cJSON_AddItemToObject(req,"etat",string_param("on ou off"));
            cJSON *ref=cJSON_CreateObject();   /* refs.py */
            if(ref){cJSON_AddItemToObject(ref,"cle",string_param("La réplique ou le sujet cherché."));
                cJSON_AddItemToObject(ref,"texte",string_param("Ce que tu as trouvé sur le net : œuvre, auteur, année, réplique exacte."));
                add_command(commands,"bleu.ref_add","Ajoute une référence trouvée sur le net à la base du Bleu (references.md), après un evergost.consult sans résultat.",ref,nullptr);}
            add_command(commands,"bleu.api","Active ou coupe l API locale du PC (llm local) quand le propriétaire le demande.",req,nullptr);}
    }
    cJSON *required=cJSON_CreateObject(),*optional=cJSON_CreateObject();
    if(!required||!optional){cJSON_Delete(required);cJSON_Delete(optional);return;}
    cJSON_AddItemToObject(required,"kind",string_param("reflexe, persona, personnalite, replique, blague, reference, clin_doeil, personnel"));
    cJSON_AddItemToObject(optional,"key",string_param("Tour entier pour reflexe/reference/persona, ou bleu/spykorbe, sinon ID."));
    cJSON_AddItemToObject(optional,"tour",string_param("Tour entier : appellation le bleu ou Spykorbe, humour ou personnel."));
    cJSON_AddItemToObject(optional,"indice",string_param("Contexte explicite sketch ou chanson."));
    add_command(commands,"evergost.consult","Deux registres de SpykOrbe. Appellation « le bleu » : beauf, vannes et références cultes 1990-2000. Appellation « Spykorbe » : langue soutenue, éloquence, concepts philosophiques. kind=persona renvoie les consignes du registre actif (ou key=bleu/spykorbe) ; kind=personnalite renvoie une réplique originale du registre, avec sa représentation SNN/world model/latents. Avant de répondre sur un tour qui contient l'appellation, appelle persona avec tour. La sortie text est à dire mot pour mot si delivery=verbatim, sinon à suivre comme registre. Jeu sur le Bleu seulement.",required,optional);
}
static cJSON *eg_error(const char *code,const char *msg){
    cJSON *result=cJSON_CreateObject();if(!result)return nullptr;
    cJSON *err=cJSON_AddObjectToObject(result,"error");
    if(!err||!cJSON_AddBoolToObject(result,"ok",false)||!cJSON_AddStringToObject(err,"code",code)||!cJSON_AddStringToObject(err,"message",msg)){cJSON_Delete(result);return nullptr;}
    return result;
}
static bool evergost_invoke(const char *command,cJSON *params,
                           noise_ctrl_session_generation_t session,const char *request_id){
    if(bleu_outil_connu(command)){   /* bleu_outils.c */
        cJSON *result=nullptr;
        if(!strcmp(command,"bleu.llm")){
            bo_link_t *l=static_cast<bo_link_t *>(calloc(1,sizeof(bo_link_t)));
            if(l)l->id=strdup(request_id);
            if(s_cr_capture_task==(void *)xTaskGetCurrentTaskHandle())result=eg_error("busy","Indisponible pendant un appel.");
            else if(l&&l->id){l->session=session;if(bleu_outil_llm(params,bo_rend,l,&result))return true;}
            else result=eg_error("memory","Not enough memory.");
            if(l){free(l->id);free(l);}
        }else result=bleu_outil(command,params);
        if(!result)result=eg_error("memory","Not enough memory.");
        if(result)queue_result(session,request_id,result);
        return true;
    }
    if(!strcmp(command,"bleu.notes")||!strcmp(command,"bleu.api")){   /* notes.py */
        cJSON *result=cJSON_CreateObject(),*payload=result?cJSON_AddObjectToObject(result,"payload"):nullptr;
        if(payload&&!strcmp(command,"bleu.notes")){
            cJSON *n=cJSON_IsObject(params)?cJSON_GetObjectItem(params,"nom"):nullptr;
            static char *t=(char*)heap_caps_malloc(3072,MALLOC_CAP_SPIRAM);   /* PSRAM */
            cJSON *q=cJSON_IsObject(params)?cJSON_GetObjectItem(params,"cherche"):nullptr;   /* 23/12 */
            if(t){ if(cJSON_IsString(q)&&q->valuestring[0]) notes_find(q->valuestring,t,3072);
                   else notes_text(cJSON_IsString(n)?n->valuestring:"",t,3072); }
            cJSON_AddBoolToObject(result,"ok",true);cJSON_AddStringToObject(payload,"text",t&&t[0]?t:"(aucune note)");
        }else if(payload){
            cJSON *e=cJSON_IsObject(params)?cJSON_GetObjectItem(params,"etat"):nullptr;
            bool ok=cJSON_IsString(e)&&(!strcmp(e->valuestring,"on")||!strcmp(e->valuestring,"off"));
            if(ok)bleu_api_set(!strcmp(e->valuestring,"on"));
            cJSON_AddBoolToObject(result,"ok",ok);cJSON_AddStringToObject(payload,"api",bleu_api_on()?"on":"off");
        }
        ESP_LOGI("evergost","%s",command);
        if(result)queue_result(session,request_id,result);
        return true;
    }
    if(!strcmp(command,"bleu.ref_add")){   /* refs.py */
        cJSON *result=cJSON_CreateObject(),*payload=result?cJSON_AddObjectToObject(result,"payload"):nullptr;
        cJSON *c=cJSON_IsObject(params)?cJSON_GetObjectItem(params,"cle"):nullptr,*x=cJSON_IsObject(params)?cJSON_GetObjectItem(params,"texte"):nullptr;
        bool ok=false;
        if(payload&&cJSON_IsString(c)&&cJSON_IsString(x)&&c->valuestring[0]&&x->valuestring[0]&&strlen(c->valuestring)<200&&strlen(x->valuestring)<1000){
            char *line=(char*)heap_caps_malloc(1300,MALLOC_CAP_SPIRAM);
            if(line){snprintf(line,1300,"- %s : %s\n",c->valuestring,x->valuestring);ok=notes_append("references.md",line);free(line);}
        }
        if(payload){cJSON_AddBoolToObject(result,"ok",ok);cJSON_AddStringToObject(payload,"text",ok?"Référence ajoutée à references.md.":"Échec de l ajout.");}
        ESP_LOGI("evergost","bleu.ref_add %s",ok?"ok":"refus");
        if(result)queue_result(session,request_id,result);
        return true;
    }
    if(strcmp(command,"evergost.consult"))return false;
    eg_perso_sync();
    const auto prior=rep_memo;
    rep_memo={};
    const int64_t started=esp_timer_get_time();
    eg_rep_t rep;
    orb_persona_rep(&rep);
    cJSON *result=nullptr;
    auto bad=[&](const char *code,const char *message){result=eg_error(code,message);};
    if(muse_bootguard_mode()==MUSE_BOOT_SAFE){bad("safe_mode","Unavailable in recovery mode.");}
    else if(!cJSON_IsObject(params)){bad("bad_params","Expected kind and optional key.");}
    else {
        const cJSON *kind=nullptr,*key=nullptr,*tour=nullptr,*indice=nullptr;bool valid=true;
        const cJSON *item=nullptr;
        cJSON_ArrayForEach(item,params){
            if(!item->string||!cJSON_IsString(item)||!item->valuestring){valid=false;break;}
            if(!strcmp(item->string,"kind")&&!kind)kind=item;
            else if(!strcmp(item->string,"key")&&!key)key=item;
            else if(!strcmp(item->string,"tour")&&!tour)tour=item;
            else if(!strcmp(item->string,"indice")&&!indice)indice=item;
            else {valid=false;break;}
        }
        eg_answer_t a; char line[640];
        if(valid) {
            const char *kd=kind?kind->valuestring:nullptr;
            if(tour) eg_perso_apply(tour->valuestring);
            else if(key && kd && (!strcmp(kd,"persona")||!strcmp(kd,"reflexe")||!strcmp(kd,"personnalite"))) eg_perso_apply(key->valuestring);
        }
        if(!valid||!kind||!eg_link_select(kind->valuestring,key?key->valuestring:nullptr,tour?tour->valuestring:nullptr,indice?indice->valuestring:nullptr,prior,session,started,&a,line,sizeof line)){
            result=cJSON_CreateObject();   /* refs.py : pas de référence -> vanne, recherche, ajout */
            cJSON *payload=result?cJSON_AddObjectToObject(result,"payload"):nullptr;
            const char *msg=eg_link_state.perso==EG_PERSO_SPYKORBE
                ? "Pas de référence en base. Poursuivez dans le ton soutenu de Spykorbe, cherchez la référence sur le net, répondez avec, puis enregistrez-la avec bleu.ref_add (cle, texte)."
                : "Pas de référence en base. Meuble tout de suite avec une vanne courte dans le ton du Bleu, cherche la référence sur le net, réponds avec, puis enregistre-la avec bleu.ref_add (cle, texte).";
            if(!payload||!cJSON_AddBoolToObject(result,"ok",true)||!cJSON_AddBoolToObject(payload,"found",false)||
               !cJSON_AddStringToObject(payload,"text",msg)||
               !cJSON_AddStringToObject(payload,"perso",eg_perso_name(eg_link_state.perso))){
                cJSON_Delete(result);result=nullptr;bad("not_found","Invalid kind/key or no matching cultural entry.");
            }
        }else{
            result=cJSON_CreateObject();
            cJSON *payload=result?cJSON_AddObjectToObject(result,"payload"):nullptr;
            cJSON *rr=payload?cJSON_AddObjectToObject(payload,"representation"):nullptr;
            const bool sayline=a.id[0]=='D'||a.id[0]=='A'||((tour!=nullptr)&&(a.id[0]=='B'||a.id[0]=='S'));
            if(!payload||!rr||!cJSON_AddBoolToObject(result,"ok",true)||
               !cJSON_AddStringToObject(payload,"id",a.id)||
               !cJSON_AddStringToObject(payload,"category",a.category)||
               !cJSON_AddStringToObject(payload,"context",a.context)||
               !cJSON_AddStringToObject(payload,"text",a.text)||
               !cJSON_AddStringToObject(payload,"perso",eg_perso_name(eg_link_state.perso))||
               !cJSON_AddNumberToObject(rr,"bleu",rep.bleu)||
               !cJSON_AddNumberToObject(rr,"spykorbe",rep.spykorbe)||
               !cJSON_AddNumberToObject(rr,"vigueur",rep.vigueur)||
               !cJSON_AddNumberToObject(rr,"ouverture",rep.ouverture)||
               !cJSON_AddNumberToObject(rr,"lat0",rep.lat[0])||
               !cJSON_AddNumberToObject(rr,"lat1",rep.lat[1])||
               !cJSON_AddNumberToObject(rr,"lat2",rep.lat[2])||
               !cJSON_AddNumberToObject(rr,"lat3",rep.lat[3])||
               !eg_add_jepa(payload,rr)||
               (sayline&&!cJSON_AddStringToObject(payload,"delivery","verbatim"))){
                cJSON_Delete(result);bad("memory","Not enough memory.");
            }
        }
    }
    if(result) {
        const cJSON *p=cJSON_GetObjectItemCaseSensitive(result,"payload");
        const cJSON *id=p?cJSON_GetObjectItemCaseSensitive(p,"id"):nullptr;
        const char *consult=!p?"refus":(id && cJSON_IsString(id) && !strcmp(id->valuestring,"persona"))?"persona":(id && cJSON_IsString(id) && id->valuestring[0]=='A')?"reference":cJSON_GetObjectItemCaseSensitive(p,"delivery")?"jeu":"reference";
        // Aucun texte, identifiant de session ou extrait privé.
        printf("@ref debut_us=%lld pret_us=%lld consult=%s perso=%s bl=%.2f sp=%.2f lat=%.2f,%.2f,%.2f,%.2f\n",(long long)started,(long long)esp_timer_get_time(),consult,eg_perso_name(eg_link_state.perso),rep.bleu,rep.spykorbe,rep.lat[0],rep.lat[1],rep.lat[2],rep.lat[3]);
        queue_result(session,request_id,result);
    }
    return true;
}

/* Banc : la même entrée que Muse (link.invoke en JSON), la réponse rendue au lieu de partir. À libérer. */
static void handle_invoke_request(const char *data, size_t len, noise_ctrl_session_generation_t session_generation);
extern "C" char *bleu_outil_banc(const char *json){
    if(s_cr_capture_task)return nullptr;
    s_cr_out=nullptr;s_cr_capture_task=(void *)xTaskGetCurrentTaskHandle();
    handle_invoke_request(json,strlen(json),1);
    s_cr_capture_task=nullptr;
    char *o=s_cr_out;s_cr_out=nullptr;return o;
}
/* Taille des outils annoncés, sans toucher à l'enregistrement en cours. */
extern "C" unsigned bleu_outils_octets(unsigned *n){
    cJSON *c=cJSON_CreateObject();if(!c)return 0;
    evergost_register(c);*n=(unsigned)cJSON_GetArraySize(c);
    char *t=cJSON_PrintUnformatted(c);unsigned k=t?(unsigned)strlen(t):0;
    cJSON_free(t);cJSON_Delete(c);return k;
}
