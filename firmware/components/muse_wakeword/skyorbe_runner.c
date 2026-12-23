/* Replacement runner for the pinned SDK, opt-in. Three local voice templates,
 * in RAM only; no wake until explicit sky.arm after enrollment. */
#include "ww_runner.h"
#include "ww_frontend.h"
#include "skyorbe_match.h"
#include "esp_heap_caps.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum {REQ_NONE,REQ_ENROLL,REQ_ARM,REQ_CLEAR,REQ_DISARM};
static atomic_int request;
static atomic_uint count_snap;
static atomic_bool armed_snap,ready_snap;
struct ww_runner {
    ww_frontend_t *front;
    sky_bank_t bank;
    int8_t frames[SKY_FRAMES_MAX+24][SKY_BANDS];
    unsigned n,tail,waiting,elapsed,cooldown;
    bool listen,suppress,enroll,armed,overflow,skip_until_quiet;
    ww_sensitivity_t sensitivity;
    void (*score)(void*,float);void *ctx;
};
static void publish(ww_runner_t *r){atomic_store(&count_snap,r->bank.count);atomic_store(&armed_snap,r->armed);}
static void reset_capture(ww_runner_t *r){
    r->n=r->tail=0;r->overflow=false;r->elapsed=0;
    ww_frontend_reset(r->front);
}
ww_runner_t *ww_runner_create(const ww_config_t *c){
    if(c&&(c->sample_rate_hz!=16000||c->model||c->vad!=WW_VAD_ENERGY))return NULL;
    ww_runner_t *r=heap_caps_calloc(1,sizeof *r,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!r)return NULL;
    r->front=ww_frontend_create();if(!r->front){free(r);return NULL;}
    r->sensitivity=c?c->sensitivity:WW_SENSITIVITY_DEFAULT;
    atomic_store(&ready_snap,true);publish(r);return r;
}
void ww_runner_destroy(ww_runner_t *r){if(r){atomic_store(&ready_snap,false);ww_frontend_destroy(r->front);memset(r,0,sizeof *r);free(r);}}
void ww_runner_reset(ww_runner_t *r){if(r){reset_capture(r);r->enroll=false;r->skip_until_quiet=true;}}
void ww_runner_set_listening(ww_runner_t *r,bool on){
    if(!r)return;
    r->listen=on;reset_capture(r);r->enroll=false;r->skip_until_quiet=true;
    if(!on){r->armed=false;atomic_store(&request,REQ_NONE);}
    publish(r);
}
void ww_runner_set_suppressed(ww_runner_t *r,bool on){if(r){r->suppress=on;reset_capture(r);r->enroll=false;r->skip_until_quiet=true;}}
bool ww_runner_ok(ww_runner_t *r){return r&&r->armed&&r->bank.count==SKY_TEMPLATES;}
void ww_runner_set_score_hook(ww_runner_t *r,void(*fn)(void*,float),void *ctx){if(r){r->score=fn;r->ctx=ctx;}}
/* Called only by the SDK's normal physical USB console; the runner task
 * consumes requests. No remote enrollment/arming. */
bool skyorbe_template_console(const char *line){
    int cmd=REQ_NONE;
    if(!strcmp(line,"sky.enroll"))cmd=REQ_ENROLL;
    else if(!strcmp(line,"sky.arm"))cmd=REQ_ARM;
    else if(!strcmp(line,"sky.clear"))cmd=REQ_CLEAR;
    else if(!strcmp(line,"sky.disarm"))cmd=REQ_DISARM;
    else if(!strcmp(line,"sky.status")){
        printf("@sky runner=%s templates=%u armed=%d\n",atomic_load(&ready_snap)?"template":"off",atomic_load(&count_snap),(int)atomic_load(&armed_snap));return true;
    }else return false;
    int expected=REQ_NONE;
    if(!atomic_load(&ready_snap)||!atomic_compare_exchange_strong(&request,&expected,cmd))printf("@sky not_ready_or_busy\n");
    else printf("@sky request_queued; enable wake.on before enrollment\n");
    return true;
}
static void feature(void *ctx,const int8_t f[40]){
    ww_runner_t *r=ctx;
    if(r->n<sizeof r->frames/sizeof r->frames[0])sky_features(r->frames[r->n++],f);else r->overflow=true;
}
static bool voiced(const int16_t *p,size_t n){
    uint64_t e=0;for(size_t i=0;i<n;i++){int32_t v=p[i];e+=(uint64_t)(v*v);}
    return e>(uint64_t)n*220u*220u; /* provisional RMS gate, device tuning required */
}
ww_event_t ww_runner_feed(ww_runner_t *r,const int16_t *pcm,size_t n){
    if(!r||!pcm||!n||n>320)return WW_EVENT_NONE; /* pinned voice path feeds 320 frames */
    int req=atomic_exchange(&request,REQ_NONE);
    if ((req==REQ_ENROLL && (!r->listen || r->suppress || r->bank.count>=SKY_TEMPLATES)) ||
        (req==REQ_ARM && (!r->listen || r->suppress || r->bank.count!=SKY_TEMPLATES))) {
        printf("@sky rejected, state unchanged\n");
        req=REQ_NONE;
    }
    if(req){
        reset_capture(r);r->enroll=false;r->armed=false;r->skip_until_quiet=true;
        if(req==REQ_CLEAR){memset(&r->bank,0,sizeof r->bank);}
        else if(req==REQ_ENROLL&&r->listen&&!r->suppress&&r->bank.count<SKY_TEMPLATES){r->enroll=true;r->waiting=300;printf("@sky dites Hé le Bleu une fois, puis marquez une pause\n");}
        else if(req==REQ_ARM&&r->listen&&!r->suppress&&r->bank.count==SKY_TEMPLATES){r->armed=true;printf("@sky armed, wait for a pause after phrase\n");}
        else if(req!=REQ_DISARM)printf("@sky rejected (need listening, silence, or templates)\n");
        publish(r);
    }
    if(!r->listen||r->suppress||(!r->armed&&!r->enroll))return WW_EVENT_NONE;
    /* This integration only uses fixed SDK chunks; reject partial chunks rather than silently changing time. */
    if(n!=320){reset_capture(r);r->enroll=false;return WW_EVENT_NONE;}
    if(r->cooldown){r->cooldown--;return WW_EVENT_NONE;}
    if(r->enroll&&r->waiting&&--r->waiting==0){r->enroll=false;reset_capture(r);printf("@sky enrollment expired\n");return WW_EVENT_NONE;}
    bool v=voiced(pcm,n);
    if(r->skip_until_quiet){if(!v){if(++r->tail>=5){r->skip_until_quiet=false;r->tail=0;}}else r->tail=0;return WW_EVENT_NONE;}
    if(!r->n&&!v)return WW_EVENT_NONE;
    ww_frontend_push(r->front,pcm,n,feature,r);
    if(v)r->tail=0;else r->tail++;
    r->elapsed++;
    if(r->overflow||r->elapsed>130){r->enroll=false;reset_capture(r);r->skip_until_quiet=true;return WW_EVENT_NONE;}
    if(r->tail<12)return WW_EVENT_NONE;
    /* Remove 240 ms tail (roughly 24 frontend frames). */
    size_t use=r->n>24?r->n-24:0;sky_template_t t;
    bool valid=sky_make(&t,r->frames,use),fire=false;
    if(r->enroll){
        bool ok=valid&&sky_add(&r->bank,&t);r->enroll=false;r->armed=false;
        printf("@sky enrollment=%s templates=%u\n",ok?"accepted":"rejected",r->bank.count);publish(r);
    }else if(valid&&r->armed){
        unsigned cutoff=r->sensitivity==WW_SENSITIVITY_LOW?8:r->sensitivity==WW_SENSITIVITY_HIGH?12:10;
        fire=sky_match(&r->bank,&t,cutoff);
        if(r->score)r->score(r->ctx,fire?1.f:0.f); /* binary match result, not calibrated ML score */
    }
    reset_capture(r);if(fire)r->cooldown=100; /* 2 s at 20 ms chunk; SDK still handles voice turn */
    return fire?WW_EVENT_WAKE:WW_EVENT_NONE;
}
