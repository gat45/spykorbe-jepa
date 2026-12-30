// The worker owns the cortex. The UI reads only complete snapshots.
#include "muse_pixel.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if defined(CONFIG_MUSE_BOARD_M5STACK_STICKC_PLUS2) || defined(CONFIG_MUSE_BOARD_WAVESHARE_S3_18)
#define ORB_DEVICE_EXTRAS 1   /* s3_18.py: memory, forecast and stats on the S3 too */
#else
#define ORB_DEVICE_EXTRAS 0
#endif
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
#define ORB_PSRAM_FULL 8388608.f
#else
#define ORB_PSRAM_FULL 2097152.f
#endif
#include "cortex.h"

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"   /* s3_18.py 19/12 x */
#include "esp_cpu.h"   /* s3_18.py 20/12 g */
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
/* s3_18.py 20/12 h: log ring, printed by a low-priority task, off the neuron path */
#include <stdarg.h>
#include "driver/usb_serial_jtag.h"   /* s3_175.py 20/12 w */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_log.h"
enum { ORB_RN=32, ORB_RL=912 };
static char *orb_ring; static volatile uint32_t orb_rhd, orb_rtl, orb_rdrop; static TaskHandle_t orb_ltask;
static volatile uint32_t orb_in_drop;   /* pose overwritten before the worker consumed it (queue depth 1) */
static portMUX_TYPE orb_lmux=portMUX_INITIALIZER_UNLOCKED;
static void orb_log_task(void *arg) {
    (void)arg;
    for(;;) {
        ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(200));
        int host=usb_serial_jtag_is_connected();   /* s3_175.py 20/12 w: nobody reading, nothing printed */
        while(orb_rtl!=orb_rhd) { if(host) ESP_LOGI("spykorbe","%s",orb_ring+(orb_rtl%ORB_RN)*ORB_RL); orb_rtl++; }
    }
}
static void orb_ring_put(const char *s) {
    if(!orb_ring) {
        orb_ring=heap_caps_malloc(ORB_RN*ORB_RL,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!orb_ring || xTaskCreatePinnedToCoreWithCaps(orb_log_task,"orbl",3072,NULL,1,&orb_ltask,tskNO_AFFINITY,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) {
            ESP_LOGE("spykorbe","log ring: no memory, printing directly"); if(orb_ring) { heap_caps_free(orb_ring); orb_ring=NULL; }
        }
    }
    if(!orb_ring || !orb_ltask) { ESP_LOGI("spykorbe","%s",s); return; }
    taskENTER_CRITICAL(&orb_lmux);
    int full=orb_rhd-orb_rtl>=ORB_RN; uint32_t h=orb_rhd;
    taskEXIT_CRITICAL(&orb_lmux);
    if(full) { orb_rdrop++; return; }
    strlcpy(orb_ring+(h%ORB_RN)*ORB_RL,s,ORB_RL);
    taskENTER_CRITICAL(&orb_lmux); orb_rhd=h+1; taskEXIT_CRITICAL(&orb_lmux);
    xTaskNotifyGive(orb_ltask);
}
/* s3_18.py 20/12 i: a small online RLS (d inputs -> 11 outputs), forgetting lam; predicts, then learns */
enum { ORB_RLD=13 };
typedef struct { float W[ORB_RLD][11], P[ORB_RLD][ORB_RLD], php[ORB_RLD], prd[11]; int init, have; unsigned resets; double s10, S; uint32_t us; } orb_rls_t;
static void orb_rls_step(orb_rls_t *r, int d, const float *ph, const float *y, int pair_ok, float lam) {
    if(!r->init) { memset(r,0,sizeof *r); for(int i=0;i<d;i++) r->P[i][i]=10; r->init=1; }
    if(r->have && pair_ok) {
        float Px[ORB_RLD], den=lam;
        for(int f=0;f<11;f++) { float e=r->prd[f]-y[f]; r->s10+=e*e; }
        for(int i=0;i<d;i++) { float v=0; for(int j=0;j<d;j++) v+=r->P[i][j]*r->php[j]; Px[i]=v; den+=r->php[i]*v; }
        float tr=0;
        if(isfinite(den) && den>0) {
            for(int i=0;i<d;i++) { float g=Px[i]/den; for(int f=0;f<11;f++) r->W[i][f]+=g*(y[f]-r->prd[f]); }
            for(int i=0;i<d;i++) for(int j=i;j<d;j++) { float v=(r->P[i][j]-Px[i]*Px[j]/den)/lam; r->P[i][j]=r->P[j][i]=v; }
            for(int i=0;i<d;i++) tr+=r->P[i][i];
        }
        if(!isfinite(den) || den<=0 || !isfinite(tr) || tr>1e6f) {
            unsigned k=r->resets+1; memset(r,0,sizeof *r); for(int i=0;i<d;i++) r->P[i][i]=10; r->init=1; r->resets=k;
        }
    }
    for(int f=0;f<11;f++) { float v=0; for(int i=0;i<d;i++) v+=ph[i]*r->W[i][f]; r->prd[f]=v; }
    memcpy(r->php,ph,d*sizeof *ph); r->have=1;
}
static void orb_ring_printf(const char *fmt, ...) {
    char b[ORB_RL]; va_list ap; va_start(ap,fmt); vsnprintf(b,sizeof b,fmt,ap); va_end(ap); orb_ring_put(b);
}
#endif
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
/* s3_18.py 20/12 b: the picture's state, written where it is made, read by the self-observation */
static volatile struct { uint32_t cost, frames, sec[6]; float angle, speed, voice; int mapped, core, gf, gr, gd; } orb_vis;
extern volatile uint32_t orb_lv_last_us, orb_lv_count;
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/idf_additions.h"
#include "orb_memory.h"
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
#include "hw_probe.h"
#include "gov.h"
#include "vivant.h"
#endif
#if CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY
#define ORB_RAM EXT_RAM_BSS_ATTR
#endif
#endif
#ifndef ORB_RAM
#define ORB_RAM
#endif
static ORB_RAM Orb brain;
#if ORB_DEVICE_EXTRAS
#include "forecast.h"
static ORB_RAM OrbForecast forecast;
static void observe_device(const float pose[4],const float rates[11],unsigned us) {
    float now[]={orb_clip(us/100000.f),
        orb_clip(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)/524288.f),
        orb_clip(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/ORB_PSRAM_FULL)};
    forecast_step(&forecast,pose,rates,now);
    if(forecast.samples==128) {
        ESP_LOGI("spykorbe","next_us=%u next_ram=%u next_psram=%u",
            (unsigned)(forecast.next[0]*100000),(unsigned)(forecast.next[1]*524288),
            (unsigned)(forecast.next[2]*ORB_PSRAM_FULL));
        for(int j=0;j<3;j++) {
            ESP_LOGI("spykorbe","channel=%d mse_e12=%llu hold_e12=%llu",j,
                (unsigned long long)(forecast.loss[j]*1e12f/128),
                (unsigned long long)(forecast.hold[j]*1e12f/128));
            forecast.loss[j]=forecast.hold[j]=0;
        }
        forecast.samples=0;
    }
}
#endif
typedef struct {
    float rates[11], potential;
    float pred[11], surprise[11];   /* s3_18.py 19/12 e: the faces' world model */
    int64_t t_us; unsigned dt_us;
    uint8_t active[200], charge[200];
    unsigned n, pulse;
} OrbView;
static ORB_RAM OrbView view;   /* s3_18.py: -456 B internal */
static ORB_RAM OrbView view_ui;   /* s3_18.py 19/12 e: the UI thread's copy (view: the frame being drawn) */
static void snapshot(OrbView *out) {
    const OrbNet *net=&brain.net[brain.large];
    memcpy(out->rates,net->rates,sizeof(out->rates));
    out->n=100+100*brain.large;
    out->pulse=brain.pulse;
    const OrbCell *cell=brain.cells+100*brain.large;
    out->potential=0;
    for(unsigned i=0;i<out->n;i++) {
        out->potential+=orb_clip(fabsf(cell[i].v)/(1+cell[i].a))/out->n;
        out->active[i]=(brain.fired[brain.large][i>>3]&(1u<<(i&7))) || cell[i].refractory;
        out->charge[i]=(uint8_t)(255*orb_clip(cell[i].v/(1+cell[i].a)));
    }
}
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
static void pop_snapshot(OrbView *out) {   /* s3_18.py: n neurons folded onto the 200 drawn points */
    const OrbPop *p=&orb_pop;
    memcpy(out->rates,p->net.rates,sizeof(out->rates));
    out->n=p->n<200?p->n:200;
    out->pulse=0;
    out->potential=0;
    memset(out->active,0,sizeof(out->active));
    memset(out->charge,0,sizeof(out->charge));
    for(unsigned i=0;i<p->n;i++) {
        const OrbCell *c=&p->cell[i];
        unsigned k=i%200;
        out->potential+=orb_clip(fabsf(c->v)/(1+c->a))/p->n;
        out->active[k]|=((p->fired[i>>3]>>(i&7))&1) || c->refractory;
        uint8_t q=(uint8_t)(255*orb_clip(c->v/(1+c->a)));
        if(q>out->charge[k]) out->charge[k]=q;
    }
}
#endif
#ifdef ESP_PLATFORM
typedef struct { float u[4]; TickType_t at; } OrbInput;
static QueueHandle_t inputs, frames;
/* s3_18.py 19/12 e: the faces' world model, in neuron time. Per face: the change to the next step, from
   its last change, its neighbours' mean minus its own rate, and its own rate; NLMS, 11x4 weights. */
static const uint16_t face_nb[11]={0x02e,0x05d,0x0b3,0x163,0x2c6,0x58d,0x31a,0x634,0x668,0x5d0,0x3a0};
static float orb_face_surp;   /* bleu.py: the faces' mean surprise, 0..2 */
static float orb_lat[4];      /* persona.h: derniers latents GHA (4 axes sur 14 mesures) */
static float orb_lr_fwm = .2f;   /* weights.py */
static struct { float w[11][4], x[11][4], r[11], d[11], err[11], perr[11], gerr[11], lerr[11], gate[11], p[11]; int64_t t; float dt; unsigned seen; } fwm;
/* 23/12 nuit : deuxième référence, la moyenne lente de chaque face (hors de fwm, dont la taille ne bouge pas).
 * Mesuré : sur ces signaux, la moyenne prédit 2 fois mieux que la persistance ; battre la persistance seule ne prouve rien. */
static float fwm_mu[11], fwm_merr[11];
static void faces_step(OrbView *v) {
    int64_t now=esp_timer_get_time();
    float nbm[11], sum_surprise=0.f;
    for(int f=0;f<11;f++){
        float r=v->rates[f];
        v->rates[f]=!isfinite(r) ? fwm.r[f] : r<0 ? 0 : r>1 ? 1 : r;
    }
    for(int f=0;f<11;f++) {
        float s=0; int k=0;
        for(int g=0;g<11;g++) if(face_nb[f]>>g&1) { s+=v->rates[g]; k++; }
        nbm[f]=k ? s/k : 0;
    }
    for(int f=0;f<11;f++) {
        float r=isfinite(v->rates[f]) ? v->rates[f] : 0, d=r-fwm.r[f];
        v->surprise[f]=0;
        if(fwm.seen) {   /* learn from the step just seen */
            float p=0, nx=1e-3f;
            for(int k=0;k<4;k++) { p+=fwm.w[f][k]*fwm.x[f][k]; nx+=fwm.x[f][k]*fwm.x[f][k]; }
            float e=d-p, eg=d-fwm.p[f], el=d-fwm.d[f];   /* raw, gated (what was shown), linear */
            float em=d-(fwm_mu[f]-fwm.r[f]);   /* la moyenne d'avant ce pas */
            fwm_merr[f]+=.05f*(em*em-fwm_merr[f]);
            fwm_mu[f]+=.01f*(r-fwm_mu[f]);
            for(int k=0;k<4;k++) fwm.w[f][k]+=orb_lr_fwm*e*fwm.x[f][k]/nx;
            fwm.err[f]+=.05f*(e*e-fwm.err[f]);
            fwm.perr[f]+=.05f*(d*d-fwm.perr[f]);
            fwm.gerr[f]+=.05f*(eg*eg-fwm.gerr[f]);
            fwm.lerr[f]+=.05f*(el*el-fwm.lerr[f]);
            v->surprise[f]=fminf(2.f,fabsf(eg)/(sqrtf(fwm.perr[f])+.02f));
            sum_surprise+=v->surprise[f];   /* bleu.py */
            /* Confidence gate: the share of the change the model has earned, from its skill over
               the BEST baseline (23/12 nuit : persistance ou moyenne, mesuré : la moyenne gagnait et la porte,
               réglée sur la persistance seule, rendait la prédiction affichée pire que la moyenne). */
            float best=fwm_merr[f]<fwm.perr[f] ? fwm_merr[f] : fwm.perr[f];
            float sk=fwm.seen>=32 && best>1e-9f ? 1-fwm.err[f]/best : 0;
            fwm.gate[f]=sk<0 ? 0 : sk>1 ? 1 : sk;
        }
        if(!fwm.seen) fwm_mu[f]=r;
        float x[4]={.1f, fwm.seen ? d : 0, nbm[f]-r, r};
        float p=0;
        for(int k=0;k<4;k++) { fwm.x[f][k]=x[k]; p+=fwm.w[f][k]*x[k]; }
        /* Sans confiance, on retombe sur la meilleure référence (la moyenne si elle bat la persistance). */
        float base=fwm.seen>=32 && fwm_merr[f]<fwm.perr[f] ? fwm_mu[f]-r : 0;
        float q=r+fwm.gate[f]*p+(1-fwm.gate[f])*base;
        v->pred[f]=q<0 ? 0 : q>1 ? 1 : q;
        fwm.p[f]=v->pred[f]-r; fwm.d[f]=fwm.seen ? d : 0; fwm.r[f]=r;
    }
    if(fwm.seen) {
        /* Même constante de temps que onze mises à jour de 1 %, poids égaux. */
        orb_face_surp+=.104661746f*(sum_surprise/11.f-orb_face_surp);
        float dt=(float)(now-fwm.t);
        fwm.dt+=(dt-fwm.dt)*(fwm.dt>0 ? .1f : 1.f);
    }
    fwm.t=now; v->t_us=now;
    v->dt_us=(unsigned)(fwm.dt<50000 ? 100000 : fwm.dt>500000 ? 500000 : fwm.dt);
    if(++fwm.seen%128==0) {
        /* 19/12 f: a face that does not move has no skill to show (was +1.00); pooled over moving faces. */
        char s[120]; int n=0, moving=0; float P=0, G=0, R=0, L=0, g=0, M=0, B=0, Bk=0;
        for(int f=0;f<11;f++) {
            int mv=fwm.perr[f]>1e-6f;
            float best=fwm_merr[f]<fwm.perr[f] ? fwm_merr[f] : fwm.perr[f];
            float sk=mv ? 1-fwm.gerr[f]/best : 0;   /* contre la meilleure des deux références */
            if(mv) { moving++; P+=fwm.perr[f]; G+=fwm.gerr[f]; R+=fwm.err[f]; L+=fwm.lerr[f]; M+=fwm_merr[f]; B+=best; Bk+=fwm.gerr[f]<best; }
            g+=fwm.gate[f];
            if(n<(int)sizeof(s)-8) n+=snprintf(s+n,sizeof(s)-n,mv ? " %+.2f" : "   .  ",sk);
        }
        ESP_LOGI("spykorbe","faces wm skill vs best(persistence, mean) (gated, per face):%s | pooled %d moving: gated=%+.3f raw=%+.3f faces_won=%d/%d | vs persistence only: gated=%+.3f linear=%+.3f mean=%+.3f gate=%.2f step=%ums",
                 s,moving,B>0?1-G/B:0,B>0?1-R/B:0,(int)Bk,moving,P>0?1-G/P:0,P>0?1-L/P:0,P>0?1-M/P:0,g/11,v->dt_us/1000);
    }
}
#if CONFIG_MUSE_PASSKEY && CONFIG_MUSE_BOARD_WAVESHARE_S3_18
#include "passkey_checkpoint.inc"
#endif
static void orb_worker(void *arg) {
    (void)arg;
    OrbInput in;
    OrbView out={0};
    unsigned peak=0;
    TickType_t last_at=0;
    int seen=0;
#if ORB_DEVICE_EXTRAS
    orb_load(&brain);
    int64_t next_save=esp_timer_get_time()+30000000LL;
    unsigned learned=0;
#endif
    for(;;) {
#if CONFIG_MUSE_PASSKEY && CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        if(pk_poll()) continue;
#endif
        // Consume each pose at most once. Block indefinitely while UI sleeps.
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        /* s3_175.py 23/12: the worker owns its 100 ms slot; the UI now publishes the latest
           pose every frame. The step cadence no longer depends on LVGL's frame timer. */
        static OrbInput held; static int have_held; static TickType_t next_slot;
        static unsigned sleep_ticks, sleep_half;
        OrbInput tmp; TickType_t wake, over=0, lag_ticks=0;
        if(!have_held) {
            if(xQueueReceive(inputs,&held,portMAX_DELAY)!=pdTRUE) continue;
            have_held=1; wake=xTaskGetTickCount(); next_slot=wake;
        } else {
            TickType_t now=xTaskGetTickCount(), wait=next_slot-now;
            if((int32_t)wait>0) {
                if(xQueueReceive(inputs,&tmp,wait)==pdTRUE) held=tmp;
                for(;;) {   /* wait out the slot even if a pose came early */
                    const TickType_t rem=next_slot-xTaskGetTickCount();
                    if((int32_t)rem<=0) break;
                    if(xQueueReceive(inputs,&tmp,rem)==pdTRUE) held=tmp;
                }
            }
            while(xQueueReceive(inputs,&tmp,0)==pdTRUE) held=tmp;   /* freshest pose */
            wake=xTaskGetTickCount();
            over=wake-next_slot;
            next_slot=wake+pdMS_TO_TICKS(100);
        }
        {   uint32_t age_t=wake-held.at;
            if(age_t>pdMS_TO_TICKS(500) && age_t<=pdMS_TO_TICKS(1000)) continue;   /* UI paused: hold the brain */
            if(age_t>pdMS_TO_TICKS(1000)) {   /* no pose for 1 s: screen asleep/off, feed the sleep state at 5 Hz */
                if(sleep_half++&1u) continue;
                if(++sleep_ticks%10==1) {   /* every ~2 s: hardware probe, world model, governor */
                    static const float still[11];
                    hwj_sample(-1,0,0);
                    if(seen) orb_govern(held.u,still,gov_n,0,0,hwj.drx,hwj.dtx,1);
                }
                in=held;
                in.u[0]=in.u[1]=in.u[2]=0; in.u[3]=(float)(MUSE_MODE_OFF+1)/MUSE_MODE_COUNT;
                in.at=wake;   /* a steady sleep stream is not a gap */
                last_at=in.at;
            } else {
                sleep_ticks=sleep_half=0;
                in=held;
                /* Lag: how late the slot woke (overrun) or how old the newest pose is, whichever is
                   larger. A 100 ms slot normally adds 0-70 ms of pose age; a stalled UI shows up older. */
                lag_ticks=age_t>over ? age_t : over;
                in.at=wake-lag_ticks;
            }
        }
#else
        if(xQueueReceive(inputs,&in,portMAX_DELAY)!=pdTRUE) continue;
        if(xTaskGetTickCount()-in.at>pdMS_TO_TICKS(500)) continue;
#endif
        if(seen && in.at-last_at>pdMS_TO_TICKS(500)) orb_gap(&brain);
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        if(seen && in.at-last_at>pdMS_TO_TICKS(500) && orb_pop.n) orb_pop_gap(&orb_pop);
#endif
#if ORB_DEVICE_EXTRAS
        if(seen && in.at-last_at>pdMS_TO_TICKS(500)) forecast.ready=0;
#endif
        last_at=in.at;
        seen=1;
#ifndef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        TickType_t start=xTaskGetTickCount();
#endif
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        if(orb_n_want!=orb_n_now || orb_b_want!=orb_b_now) orb_resize(&brain);   /* s3_18.py: step A ; 24/12 : et la précision */
#endif
        int64_t before=esp_timer_get_time();
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        if(orb_pop.n) { orb_pop_step(&orb_pop,in.u); pop_snapshot(&out); if(++brain.phase>=128) brain.phase=0; } else
#endif
        { orb_step(&brain,in.u); snapshot(&out); gov_brain=&brain; }
        unsigned us=(unsigned)(esp_timer_get_time()-before);
        if(us>peak) peak=us;
        faces_step(&out);   /* s3_18.py 19/12 e */
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        enum { ORB_OBS3_EVERY=10 };   /* s3_18.py 20/12 m: obs3 one step in 10 */
        {   /* s3_18.py 19/12 x: raw self-observation, no meaning assigned */
            static char obs[900];
            /* s3_18.py 20/12 g: profile per part */
            typedef struct { uint16_t b[64]; uint32_t mn, mx, n, ovf; } orb_ph_t;
            static orb_ph_t ph_obs, ph_gha, ph_rls; static int64_t ph_log; static uint32_t ph_cyc[3], ph_cn;
            #define ORB_PH_ADD(h,us) do { uint32_t _u=(uint32_t)(us); unsigned _k=_u/8; (h).b[_k>63 ? 63 : _k]++; if(_u>=512) { (h).ovf++; } \
                if(!(h).n || _u<(h).mn) { (h).mn=_u; } \
                if(_u>(h).mx) { (h).mx=_u; } \
                (h).n++; } while(0)
            static uint32_t ph_mig, ph_ovf[3];
            int64_t ph_t0=esp_timer_get_time(); uint32_t ph_c0=esp_cpu_get_cycle_count();
            int ph_core0=xPortGetCoreID();
            const OrbCell *cl; unsigned cn;
            if(orb_pop.n) { cl=orb_pop.cell; cn=orb_pop.n; } else { cl=brain.cells+100*brain.large; cn=out.n; }
            float am=0; unsigned hi=0;
            for(unsigned i=0;i<cn;i++) { am+=cl[i].a; hi+=cl[i].precision==3; }
            static unsigned obs_i; if(obs_i++%ORB_OBS3_EVERY==0 && usb_serial_jtag_is_connected()) {   /* s3_175.py 20/12 w */   /* 20/12 m */
            int k=snprintf(obs,sizeof obs,"obs3,%u,%u,%u,%u,%u,%u,%u,%d",(unsigned)(out.t_us/1000),cn,us,
                           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                           cn ? hi*1000/cn : 0,(unsigned)(1000*out.potential),cn ? (int)(1000*am/cn) : 0);
            for(int f=0;f<11 && k<(int)sizeof obs-8;f++) k+=snprintf(obs+k,sizeof obs-k,",%d",(int)(1000*out.rates[f]));
            for(int f=0;f<11 && k<(int)sizeof obs-8;f++) k+=snprintf(obs+k,sizeof obs-k,",%d",(int)(1000*out.pred[f]));
            for(int f=0;f<11 && k<(int)sizeof obs-8;f++) k+=snprintf(obs+k,sizeof obs-k,",%d",(int)(1000*out.surprise[f]));
            /* 19/12 y: inputs, active net, governor, PSRAM, the faces model's confidence gates, the cortex's loss */
            k+=snprintf(obs+k,sizeof obs-k,",%d,%d,%d,%d,%u,%u,%u,%d",(int)(1000*in.u[0]),(int)(1000*in.u[1]),
                        (int)(1000*in.u[2]),(int)(1000*in.u[3]),brain.large,orb_budget_ok,
                        (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024),(int)(1e6f*brain.net[brain.large].loss));
            for(int f=0;f<11 && k<(int)sizeof obs-8;f++) k+=snprintf(obs+k,sizeof obs-k,",%d",(int)(1000*fwm.gate[f]));
            if(k<(int)sizeof obs-60) { obs[k++]=',';
                for(unsigned i=0;i<200;i+=4) obs[k++]="0123456789abcdef"[(out.active[i]!=0)|(out.active[i+1]!=0)<<1|(out.active[i+2]!=0)<<2|(out.active[i+3]!=0)<<3];
                obs[k]=0; }
            k+=snprintf(obs+k,sizeof obs-k,",%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u",
                        (unsigned)orb_vis.cost,(unsigned)orb_vis.frames,(unsigned)orb_vis.sec[0],(unsigned)orb_vis.sec[1],
                        (unsigned)orb_vis.sec[2],(unsigned)orb_vis.sec[3],(unsigned)orb_vis.sec[4],(unsigned)orb_vis.sec[5],
                        (int)(1000*orb_vis.angle),(int)(1000*orb_vis.speed),(int)(1000*orb_vis.voice),orb_vis.mapped,orb_vis.core,
                        orb_vis.gf,orb_vis.gr,orb_vis.gd,(unsigned)orb_lv_last_us,(unsigned)orb_lv_count);
            { static int said; if(!said) { said=1;   /* how it is built, once, from the code's constants */
                ESP_LOGI("spykorbe","orb_self: shell 11 planar faces, each 9.09 %% of the sphere seen from the centre (shell.h, 24/12), 18 vertices, 27 edges, 3 faces a vertex, fixed (no drift)");
                ESP_LOGI("spykorbe","orb_self: surface 192x192 RGB565 grid x3 (shown/ready/drawing), drawn by orbr; enlarged to %d px on screen by the quarter-pixel bilinear scaler; LVGL 9.6, 4 bands of 112 lines, 2 draw units; QSPI AMOLED panel",orb_vis.mapped);
                ESP_LOGI("spykorbe","orb_self: drawn: core glow, 200 neuron points (halo), their strongest links, 20 anchors, 11 facets (fill + edges lit by face rate and surprise), crisp centres; neurons %u (%u drawn), step %ums",cn,out.n,out.dt_us/1000);
                ESP_LOGI("spykorbe","orb_self: learners: faces world model NLMS 11x4, online axes GHA 4x14; observation obs3 one neuron step in 10, lag-1 RLS logged");
            } }
            orb_ring_put(obs); }
            ORB_PH_ADD(ph_obs, esp_timer_get_time()-ph_t0);
            if(xPortGetCoreID()==ph_core0) ph_cyc[0]+=esp_cpu_get_cycle_count()-ph_c0; else ph_mig++;
            {   /* step rhythm (out.t_us is the step's own time) */
                static int64_t st_last; static uint16_t st_b[64]; static uint32_t st_n, st_late, st_max;
                if(st_last) { uint32_t dt=(uint32_t)((out.t_us-st_last)/1000); unsigned kb=dt/8; st_b[kb>63 ? 63 : kb]++; st_n++;
                    if(dt>st_max) { st_max=dt; }
                    if(in.u[3]<.99f && dt>150) { st_late++; } }
                st_last=out.t_us;
                static int64_t st_log;
                if(!st_log) st_log=ph_t0+10000000LL;
                if(ph_t0>=st_log && st_n) { unsigned c=0,p50=0,p95=0;
                    for(int i=0;i<64;i++) { c+=st_b[i]; if(!p50 && c*2>=st_n) p50=8*i+8; if(!p95 && c*20>=st_n*19) p95=8*i+8; }
                    orb_ring_printf("rhythm 10s: %u steps, interval p50<=%ums p95<=%ums max=%ums, late(>150ms awake) %u, ring drops %u, input drops %u, core migrations %u",
                                    (unsigned)st_n,p50,p95,(unsigned)st_max,(unsigned)st_late,(unsigned)orb_rdrop,(unsigned)orb_in_drop,(unsigned)ph_mig);
                    memset(st_b,0,sizeof st_b); st_n=st_late=st_max=0; ph_mig=0; st_log=ph_t0+10000000LL; }
            }
            /* 19/12 z: the Orbe finds its own axes, online (GHA, Sanger's rule) over its 14 neural measures,
               normalised online; no meaning given. Logged only (axes not shown yet): variance each axis
               explains, how much each axis turned in 10 s (|cos| with its direction 10 s before), cost. */
            {
                enum { GD=14, GK=4 };
                static float gm[GD], gv[GD], W[GK][GD], W0[GK][GD], yv[GK], zv;
                static int ginit; static unsigned gn; static uint32_t gus; static int64_t glog;
                int64_t g0=esp_timer_get_time();
                uint32_t ph_cg=esp_cpu_get_cycle_count(); int ph_coreg=xPortGetCoreID();
                float x[GD], y[GK];
                unsigned sp=0; for(unsigned i=0;i<out.n && i<200;i++) sp+=out.active[i]!=0;
                for(int f=0;f<11;f++) x[f]=out.rates[f];
                x[11]=out.potential; x[12]=cn ? am/cn : 0; x[13]=out.n ? (float)sp/out.n : 0;
                if(!ginit) {
                    for(int j=0;j<GD;j++) { gm[j]=x[j]; gv[j]=1e-4f; }
                    for(int i=0;i<GK;i++) for(int j=0;j<GD;j++) W[i][j]=W0[i][j]=(i==j%GK ? .5f : .05f)*((j*7+i*3)%5<2 ? -1 : 1);
                    ginit=1;
                }
                for(int j=0;j<GD;j++) {   /* running mean and variance (~100 steps), then a bounded z-score */
                    float d=x[j]-gm[j]; gm[j]+=.01f*d; gv[j]+=.01f*(d*d-gv[j]);
                    float z=d/sqrtf(gv[j]+1e-4f); x[j]=z<-5 ? -5 : z>5 ? 5 : z;
                }
                { float q=0; for(int j=0;j<GD;j++) q+=x[j]*x[j]; zv+=.01f*(q-zv); }   /* debug 19/12: the share is of the measured variance, not of GD */
                for(int i=0;i<GK;i++) { y[i]=0; for(int j=0;j<GD;j++) y[i]+=W[i][j]*x[j]; yv[i]+=.01f*(y[i]*y[i]-yv[i]); }
                for(int i=0;i<GK;i++) orb_lat[i]=y[i];   /* persona.h : latents des deux registres */
                for(int j=0;j<GD;j++) {   /* Sanger: dW_i = eta*y_i*(x - sum_{k<=i} y_k W_k) */
                    float r=x[j];
                    for(int i=0;i<GK;i++) { r-=y[i]*W[i][j]; W[i][j]+=.002f*y[i]*r; }
                }
                {   /* guard (host check gha_check.py: eta >= .02 diverged to NaN): a broken axis restarts */
                    static unsigned resets;
                    for(int i=0;i<GK;i++) { float nn=0; for(int j=0;j<GD;j++) nn+=W[i][j]*W[i][j];
                        if(!isfinite(nn) || nn>16) { for(int j=0;j<GD;j++) W[i][j]=W0[i][j]=(i==j%GK ? .5f : .05f); yv[i]=0; resets++;
                            ESP_LOGW("spykorbe","axes: axis %d reset (%u)",i,resets); } }
                }
                ORB_PH_ADD(ph_gha, esp_timer_get_time()-g0);
                if(xPortGetCoreID()==ph_coreg) ph_cyc[1]+=esp_cpu_get_cycle_count()-ph_cg; else ph_mig++;
                uint32_t ph_c1=esp_cpu_get_cycle_count(); int64_t ph_t1=esp_timer_get_time();
                int ph_core1=xPortGetCoreID();
                {   /* s3_18.py 20/12 f: online RLS, logged only */
                    enum { RD=GK+4+1, RO=11 };
                    static float Wr[RD][RO], Pr[RD][RD], php[RD], rlp[RO], nlp[RO], rtp[RO];
                    static int rinit, rhave; static int64_t rlast_us, rlog;
                    static double s_r, s_n, s_p, S_r, S_n, S_p, s_m, S_m; static float rmu[11]; static bool rmu_ok; static unsigned rn, rres; static uint32_t rus;
                    int64_t r0=esp_timer_get_time();
                    const float lam=.999f;
                    if(!rinit) { for(int i=0;i<RD;i++) for(int j=0;j<RD;j++) Pr[i][j]=i==j ? 10 : 0; rinit=1; }
                    float ph[RD];
                    for(int i=0;i<GK;i++) ph[i]=y[i];
                    for(int i=0;i<4;i++) ph[GK+i]=in.u[i];
                    ph[RD-1]=1;
                    static orb_rls_t rl1; static float yprev[GK];
                    int pair_ok=rhave && out.t_us-rlast_us<=1000000;
                    {   int64_t l0=esp_timer_get_time(); float p13[ORB_RLD];
                        if(!pair_ok) for(int i=0;i<GK;i++) yprev[i]=y[i];
                        for(int i=0;i<GK;i++) { p13[i]=y[i]; p13[GK+i]=yprev[i]; }
                        for(int i=0;i<4;i++) p13[2*GK+i]=in.u[i];
                        p13[ORB_RLD-1]=1;
                        orb_rls_step(&rl1,ORB_RLD,p13,out.rates,pair_ok,lam);
                        for(int i=0;i<GK;i++) yprev[i]=y[i];
                        rl1.us+=(uint32_t)(esp_timer_get_time()-l0); }
                    if(rhave && out.t_us-rlast_us<=1000000) {
                        float Px[RD], den=lam;
                        for(int f=0;f<RO;f++) { float a=rlp[f]-out.rates[f], b=nlp[f]-out.rates[f], c=rtp[f]-out.rates[f];
                            s_r+=a*a; s_n+=b*b; s_p+=c*c;
                            float m=rmu[f]-out.rates[f]; s_m+=m*m; rmu[f]-=.01f*m; }   /* référence : la moyenne d'avant ce pas */
#if 0   /* 20/12 m: current RLS no longer learns */
                        for(int i=0;i<RD;i++) { float v=0; for(int j=0;j<RD;j++) v+=Pr[i][j]*php[j]; Px[i]=v; den+=php[i]*v; }
                        if(!isfinite(den) || den<=0) goto rls_reset;
                        for(int i=0;i<RD;i++) { float g=Px[i]/den;
                            for(int f=0;f<RO;f++) Wr[i][f]+=g*(out.rates[f]-rlp[f]); }
                        { float tr=0;
                          for(int i=0;i<RD;i++) for(int j=i;j<RD;j++) {
                              float v=(Pr[i][j]-Px[i]*Px[j]/den)/lam; Pr[i][j]=Pr[j][i]=v; }
                          for(int i=0;i<RD;i++) tr+=Pr[i][i];
                          if(!isfinite(tr) || tr>1e6f) {
                            rls_reset:
                              for(int i=0;i<RD;i++) for(int j=0;j<RD;j++) Pr[i][j]=i==j ? 10 : 0;
                              memset(Wr,0,sizeof Wr); rres++;
                              orb_ring_printf("rls: reset (%u)",rres); } }
#endif
                        (void)Px; (void)den;
                        rn++;
                    }
                    if(!rmu_ok) { for(int f=0;f<RO && f<11;f++) rmu[f]=out.rates[f]; rmu_ok=true; }
                    for(int f=0;f<RO;f++) { float v=0; for(int i=0;i<RD;i++) v+=ph[i]*Wr[i][f]; rlp[f]=v;
                        nlp[f]=out.pred[f]; rtp[f]=out.rates[f]; }
                    memcpy(php,ph,sizeof php); rhave=1; rlast_us=out.t_us;
                    rus+=(uint32_t)(esp_timer_get_time()-r0);
                    if(!rlog) rlog=r0+10000000LL;
                    if(r0>=rlog) {
                        S_r+=s_r; S_n+=s_n; S_p+=s_p; S_m+=s_m;
                        { double b=s_m<s_p ? s_m : s_p, B=S_m<S_p ? S_m : S_p;
                          orb_ring_printf("rls 10s vs best(persistence, mean): lag1=%+.3f nlms=%+.3f mean_vs_persistence=%+.3f; since boot lag1=%+.3f nlms=%+.3f",
                                 b>0 ? 1-rl1.s10/b : 0, b>0 ? 1-s_n/b : 0, s_p>0 ? 1-s_m/s_p : 0, B>0 ? 1-rl1.S/B : 0, B>0 ? 1-S_n/B : 0); }
                        rl1.S+=rl1.s10;
                        orb_ring_printf("rls 10s (%u steps, lag1 %uus/step, resets %u, block %uus/step): skill vs persistence lag1=%+.3f nlms=%+.3f; since boot lag1=%+.3f nlms=%+.3f",
                                 rn,rn ? (unsigned)(rl1.us/rn) : 0,rl1.resets+rres,rn ? (unsigned)(rus/rn) : 0,
                                 s_p>0 ? 1-rl1.s10/s_p : 0,s_p>0 ? 1-s_n/s_p : 0,S_p>0 ? 1-rl1.S/S_p : 0,S_p>0 ? 1-S_n/S_p : 0);
                        rl1.s10=0; rl1.us=0;
                        s_r=s_n=s_p=s_m=0; rn=0; rus=0; rlog=r0+10000000LL;
                    }
                }
                ORB_PH_ADD(ph_rls, esp_timer_get_time()-ph_t1); if(xPortGetCoreID()==ph_core1) ph_cyc[2]+=esp_cpu_get_cycle_count()-ph_c1; else ph_mig++; ph_cn+=xPortGetCoreID();
                if(!ph_log) ph_log=ph_t1+10000000LL;
                if(ph_t1>=ph_log) {
                    unsigned ph_n=ph_rls.n, ph_sh=ph_n ? ph_cn*100/ph_n : 0;
                    orb_ph_t *hs[3]={&ph_obs,&ph_gha,&ph_rls}; const char *nm[3]={"obs3","gha","rls"}; char s3[320]; int m3=0;
                    for(int q=0;q<3;q++) { orb_ph_t *h=hs[q]; unsigned c=0,p50=0,p95=0;
                        for(int i=0;i<64;i++) { c+=h->b[i]; if(!p50 && c*2>=h->n) p50=8*i+8; if(!p95 && c*20>=h->n*19) p95=8*i+8; }
                        m3+=snprintf(s3+m3,sizeof s3-m3," %s min=%u p50%s%u p95%s%u max=%u over512=%u cpu=%uus;",nm[q],(unsigned)h->mn,
                                     p50>=512 ? ">" : "<=",p50,p95>=512 ? ">" : "<=",p95,(unsigned)h->mx,(unsigned)h->ovf,
                                     h->n ? (unsigned)(ph_cyc[q]/h->n/240) : 0);
                        memset(h,0,sizeof *h); ph_cyc[q]=0; }
                    orb_ring_printf("prof 10s (us, %u steps, on core 1 %u%%; obs3 = build + copy to ring; cpu = cycles/240 when one core):%s",ph_n,ph_sh,s3);
                    ph_cn=0; ph_log=ph_t1+10000000LL;
                }
                gn++; gus+=(uint32_t)(esp_timer_get_time()-g0);
                if(!glog) glog=g0+10000000LL;
                if(g0>=glog) {
                    char s2[160]; int m=0; float tot=0;
                    tot=zv>1e-6f ? zv : 1e-6f;
                    for(int i=0;i<GK;i++) {
                        float c=0,n0=0,n1=0;
                        for(int j=0;j<GD;j++) { c+=W[i][j]*W0[i][j]; n0+=W0[i][j]*W0[i][j]; n1+=W[i][j]*W[i][j]; W0[i][j]=W[i][j]; }
                        { float cc=fabsf(c)/sqrtf(n0*n1+1e-12f); cc=cc>1 ? 1 : cc;
                          m+=snprintf(s2+m,sizeof s2-m," a%d var=%.0f%% |W|=%.2f turn=%.1fdeg;",i,100*yv[i]/tot,sqrtf(n1),acosf(cc)*57.2958f); }
                    }
                    orb_ring_printf("axes 10s (GHA, %u steps, %uus/step):%s",gn,gn ? (unsigned)(gus/gn) : 0,s2);
                    gn=0; gus=0; glog=g0+10000000LL;
                }
            }
        }
#endif
        xQueueOverwrite(frames,&out);
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        hwj_sample((int)(in.u[3]*MUSE_MODE_COUNT+.5f)-1,
                   (unsigned)((xTaskGetTickCount()-in.at)*portTICK_PERIOD_MS),us);   /* s3_18.py: JEPA data */
        orb_govern(in.u,out.rates,out.n,us,(unsigned)((xTaskGetTickCount()-in.at)*portTICK_PERIOD_MS),hwj.drx,hwj.dtx,0);
        orb_sd_sync(&brain);   /* learned state <-> /sdcard/orbe/state.bin */
        viv_sync(&brain);      /* 24/12 : état vivant <-> queue de « modeles » (vivant.h) */
#endif
#if ORB_DEVICE_EXTRAS
#ifndef CONFIG_MUSE_BOARD_WAVESHARE_S3_18   /* s3_18.py 19/12: one world model here, wm (gov.h) */
        observe_device(in.u,out.rates,us);
#endif
        if(learned<128) learned++;
        if(learned>=128 && before>=next_save) {
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
            if(!sd_ok)   /* s3_18.py: with a card, the state goes to the SD (gov.h), not NVS */
#endif
            if(orb_pop.n) brain.net[brain.large]=orb_pop.net;   /* 24/12 : la lecture apprise par la population est gardée aussi */
            orb_save(&brain);
            next_save=before+900000000LL;
            learned=0;
        }
        if(!brain.phase) orb_stats();
#endif
        if(!brain.phase) {
            ESP_LOGI("spykorbe","n=%u peak_us=%u pulse=%u",out.n,peak,out.pulse);
            peak=0;
        }
#ifndef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        vTaskDelayUntil(&start,pdMS_TO_TICKS(100));
#endif
    }
}
static void submit(const float *u) {
    if(!inputs) {
        inputs=xQueueCreate(1,sizeof(OrbInput));
        frames=xQueueCreate(1,sizeof(OrbView));
        if(!inputs || !frames || xTaskCreate(orb_worker,"orbe",4096,NULL,5,NULL)!=pdPASS) {
            if(inputs) vQueueDelete(inputs);
            if(frames) vQueueDelete(frames);
            inputs=frames=NULL;
            return;
        }
    }
    OrbInput in={.at=xTaskGetTickCount()};
    memcpy(in.u,u,sizeof(in.u));
    if(uxQueueMessagesWaiting(inputs)>0) orb_in_drop++;   /* measured occupancy before overwrite */
    xQueueOverwrite(inputs,&in);
    xQueuePeek(frames,&view_ui,0);   /* s3_18.py 19/12 e: the render task takes its own */
}
#else
static void submit(const float *u) { orb_step(&brain,u); snapshot(&view); view_ui=view; }
#endif
#define ORB_G 224   /* s3_175.py 20/12 q: grid side, drawn at half the Orbe's screen size */
#define ORB_K (224/192.f)
#define ORB_R(r) (((r)*ORB_G+96)/192)
#define ORB_CX (224/2)
#define ORB_CY (224/2)
#define ORB_FR 81
#define ORB_FD (163)
static ORB_RAM uint16_t grid_mem[3][ORB_G*ORB_G];   /* s3_18.py 19/12: on screen, ready, being drawn */
static uint16_t *grid=grid_mem[1];                 /* the one being drawn */
static uint16_t *volatile orb_front=grid_mem[0];  /* the one on screen (scaler, cells) */
static uint16_t bg;
static int size_px=64;
// LVGL may decode two independent 16-row strips. Only geometry is shared.
static ORB_RAM uint8_t sample_at[512];
static int mapped_px;
static uint8_t lerp_at[512], lerp_w[512];   /* s3_18.py: bilinear geometry, set with the size (internal RAM) */
static volatile unsigned orb_scale_us;
static int dirty=1;
static float last=-1, angle;
static uint16_t rgb565(uint32_t c, float light) {
    unsigned r=((c>>16)&255)*light, g=((c>>8)&255)*light, b=(c&255)*light;
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);
}
uint32_t muse_face_accent(muse_mode_t mode);
uint32_t muse_face_working_accent(void);
void muse_face_render(const muse_pose_t *pose);
uint16_t muse_face_cell_rgb565(int x, int y);
void muse_face_set_size(int px);
void muse_face_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1);
void muse_face_set_background(uint32_t rgb);
uint32_t muse_pixel_accent(muse_mode_t mode) {
    if(!orb_enabled) return muse_face_accent(mode);   /* s3_18.py: Muse's face */
    return mode==MUSE_MODE_ERROR ? orb_rgb[0] : orb_rgb[5];
}
uint32_t muse_pixel_working_accent(void) { return orb_enabled ? orb_rgb[8] : muse_face_working_accent(); }
void muse_pixel_set_background(uint32_t rgb) {
    muse_face_set_background(rgb);
    uint16_t next=rgb565(rgb,1);
    if(bg!=next) dirty=1;
    bg=next;
}
void muse_pixel_set_size(int px) {
    muse_face_set_size(px);
    size_px=px>0?px:64;
    if(size_px==mapped_px || size_px>(int)sizeof(sample_at)) return;
    for(int i=0;i<size_px;i++) sample_at[i]=(i*ORB_G)/size_px;
    for(int i=0;i<size_px;i++) {
        float s=(i+.5f)*(float)ORB_G/size_px-.5f;
        int lo=s<0 ? 0 : (int)s;
        if(lo>ORB_G-1) lo=ORB_G-1;
        int w=(int)((s-lo)*32+.5f);
        lerp_at[i]=(uint8_t)lo; lerp_w[i]=(uint8_t)(w<0 ? 0 : w>31 ? 31 : w);
    }
    mapped_px=size_px;
}
uint16_t muse_pixel_cell_rgb565(int x,int y) {
    if(!orb_enabled) return muse_face_cell_rgb565(x,y);
    return (unsigned)x<64 && (unsigned)y<64 ? orb_front[(y*ORB_G/64)*ORB_G+x*ORB_G/64] : 0;
}
#include "scene.h"
static unsigned revision;
unsigned orb_revision(void);
unsigned orb_revision(void) { return orb_enabled ? revision : 0; }   /* 0: Muse redraws its face as usual */
void orb_avatar_seen(void);
static volatile TickType_t orb_avatar_tick;
static volatile int orb_avatar_any, orb_paused;
void orb_avatar_seen(void) { orb_avatar_tick=xTaskGetTickCount(); orb_avatar_any=1; }
/* s3_18.py 19/12: the render task and three frame grids: orb_gf on screen, orb_gr finished and not yet
   shown (-1: none), orb_gd being drawn. The UI takes orb_gr; the task draws into the one left free. */
static volatile int orb_gf=0, orb_gr=-1, orb_ractive, orb_rbusy, orb_rfail;
static volatile int64_t orb_rkick_us;   /* the UI's last frame request: the task stops 200 ms after */
static float orb_rangle;
static uint32_t orb_rcost_sum, orb_rcost_max, orb_rframes;
static portMUX_TYPE orb_rmux=portMUX_INITIALIZER_UNLOCKED;
static void orb_fill(uint16_t *g) {
    uint32_t v=bg|((uint32_t)bg<<16), *p=(uint32_t *)g;
    for(int i=0;i<ORB_G*ORB_G/2;i++) p[i]=v;
}
static void orb_draw_frame(void) {   /* one frame into orb_gd, then it becomes the ready one */
    int64_t t0=esp_timer_get_time();
    xQueuePeek(frames,&view,0);   /* s3_18.py 19/12 e: this frame's neuron state, whole (S3: worker) */
    grid=grid_mem[orb_gd];
    orb_fill(grid);
    scene_web(orb_rangle);   /* lists its crisp centres in orb_gd's list */
    unsigned cost=(unsigned)(esp_timer_get_time()-t0);
    orb_rcost_sum+=cost; if(cost>orb_rcost_max) orb_rcost_max=cost; orb_rframes++;
    orb_vis.cost=cost; orb_vis.frames++; orb_vis.angle=orb_rangle;   /* s3_18.py 20/12 b */
    for(int i=0;i<6;i++) orb_vis.sec[i]=orb_sec_us[i];
    taskENTER_CRITICAL(&orb_rmux);
    int old=orb_gr;
    orb_gr=orb_gd;
    orb_gd=old>=0 ? old : 3-orb_gf-orb_gr;   /* a skipped frame's grid, or the one nobody holds */
    taskEXIT_CRITICAL(&orb_rmux);
}
static void orb_render_task(void *arg) {
    (void)arg;
    TickType_t start=xTaskGetTickCount();
    for(;;) {
        if(orb_ractive && esp_timer_get_time()-orb_rkick_us>200000) orb_ractive=0;   /* no UI asking: other page, off */
        if(!orb_ractive) { orb_rbusy=0; ulTaskNotifyTake(pdTRUE,portMAX_DELAY); start=xTaskGetTickCount(); continue; }
        orb_rbusy=1;
        orb_draw_frame();
        /* 19/12 m: one frame ahead of the screen. Measured 250 drawn for 125 shown: half the drawing was thrown
           away. Wait until the UI takes this frame (it notifies), then draw the next one, fresh for its next tick. */
        while(orb_ractive && orb_gr>=0) {
            ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(50));
            if(esp_timer_get_time()-orb_rkick_us>200000) orb_ractive=0;
        }
        TickType_t period=pdMS_TO_TICKS(orb_budget_ok ? 40 : 100), now_t=xTaskGetTickCount();
        if(now_t-start>2*period) start=now_t;   /* 19/12 k: behind (a call took the CPU): start again, no catch-up burst (measured 90% CPU, 33 fps for 60 s) */
        vTaskDelayUntil(&start,period);   /* 25 fps; lean 10 fps (19/12 g: priority 1 measured worse, lag unchanged) */
    }
}
static int orb_render_start(void) {
    if(orb_rtask || orb_rfail) return orb_rtask!=NULL;
    /* Priority 4: under Muse's UI (5), over LVGL's draw threads (3); on the core the UI is not pinned to. */
    if(xTaskCreatePinnedToCoreWithCaps(orb_render_task,"orbr",8192,NULL,4,&orb_rtask,xPortGetCoreID()^1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) {
        orb_rtask=NULL; orb_rfail=1;
        ESP_LOGW("spykorbe","render task: not created, drawing on the UI thread");
        return 0;
    }
    ESP_LOGI("spykorbe","render task: frames drawn beside the UI (three grids, PSRAM stack)");
    return 1;
}
static void orb_grid_clear_all(void) {   /* stop the task, then all frames (pause, sleep) */
    orb_ractive=0;
    for(int i=0;i<60 && orb_rbusy;i++) vTaskDelay(pdMS_TO_TICKS(2));
    if(orb_rbusy) return;
    for(int k=0;k<3;k++) orb_fill(grid_mem[k]);
    orb_gr=-1;
}
static unsigned ui_ticks, ui_gap_sum, ui_gap_max;   /* s3_18.py 19/12 e: the UI loop's own pace */
void muse_pixel_render(const muse_pose_t *pose) {
    { static int64_t prev; int64_t n=esp_timer_get_time();
      if(prev) { unsigned g=(unsigned)(n-prev); ui_gap_sum+=g; if(g>ui_gap_max) ui_gap_max=g; ui_ticks++; }
      prev=n; }
    static int off=-1;
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
    if(!orb_enabled) {   /* s3_18.py: >orb.enable=off, Muse's own face, the Orbe does not step */
        if(orb_paused!=2) { orb_paused=2; ESP_LOGI("spykorbe","Orbe off: Muse face"); }
        orb_ractive=0;   /* s3_18.py 19/12: no Orbe frames behind Muse's face */
        muse_face_render(pose); last=-1; return;
    }
    if(!orb_behind && orb_avatar_any && (xTaskGetTickCount()-orb_avatar_tick)*portTICK_PERIOD_MS<3000) {
        if(orb_paused!=1) {   /* the paired avatar on screen and >orb.behind=off: the Orbe rests */
            orb_grid_clear_all();   /* s3_18.py 19/12: all frames */
            revision++; orb_paused=1;
            ESP_LOGI("spykorbe","Orbe paused (Muse avatar)");
        }
        last=-1; return;
    }
    if(orb_paused) { orb_paused=0; dirty=1; revision++; ESP_LOGI("spykorbe","Orbe back"); }
#endif
    int sleeping=pose->mode==MUSE_MODE_OFF;
    int talk=pose->mode==MUSE_MODE_LISTENING || pose->mode==MUSE_MODE_THINKING ||
             pose->mode==MUSE_MODE_SPEAKING;   /* s3_18.py: 5 Hz while busy */
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
    if(!orb_budget_ok) talk=1;   /* s3_18.py governor: lean = 5 Hz */
#endif
    int tick=pose->t-last>=(talk ? .199f : .099f) || pose->t<last;
    static float frame_t=-1;   /* s3_18.py: drawing at 25 fps, neuron steps unchanged */
    int frame=pose->t-frame_t>=(orb_budget_ok ? .035f : .095f) || pose->t<frame_t;   /* 19/12 g: lean draws at 10 fps, neurons stay at 5 Hz */
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
    /* s3_175.py 23/12: publish the latest pose on every UI call, even when this tick draws
       nothing; the worker steps at its own 100 ms slot and ignores the UI's frame pacing. */
    if(!sleeping) {
        float u[]={orb_clip(pose->level),orb_clip(pose->happy),orb_clip(pose->working),
                   (float)(pose->mode+1)/MUSE_MODE_COUNT};
        submit(u);
    }
#endif
    if(!dirty && sleeping==off && (sleeping || !(tick || frame))) return;
    if(dirty || sleeping!=off) revision++;   /* s3_18.py 19/12 s: a new frame moves it too (below) */
    dirty=0;
    off=sleeping;
    if(sleeping) { orb_grid_clear_all(); last=-1; frame_t=-1; return; }   /* s3_18.py 19/12 */
    if(tick) {
#ifndef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        float u[]={orb_clip(pose->level),orb_clip(pose->happy),orb_clip(pose->working),
                   (float)(pose->mode+1)/MUSE_MODE_COUNT};
        submit(u);
#endif
        float dt=last<0 || pose->t<last ? 0 : fminf(.2f,pose->t-last);
        last=pose->t;
        float activity=0;
        for(unsigned f=0;f<11;f++) activity+=view_ui.rates[f];
        // Include subthreshold activity. A silent, uncharged cortex stays still.
        (void)dt;
        orb_speed=sqrtf(view_ui.potential)+3.f*sqrtf(activity/11.f);
        static float wave_t=-1;
        unsigned spikes=0;
        for(unsigned i=0;i<view_ui.n;i++) spikes+=view_ui.active[i]!=0;
        if(spikes>=2+view_ui.n/25 && (pose->t-wave_t>=.25f || pose->t<wave_t)) {   /* a burst: one wave */
            for(int k=0;k<4;k++) if(orb_wave[k]<=0) { orb_wave[k]=orb_inward?95.f:8.f; break; }
            wave_t=pose->t;
        }
    }
    float fdt=frame_t<0 || pose->t<frame_t ? 0 : fminf(.2f,pose->t-frame_t);
    frame_t=pose->t;
    angle+=fdt*orb_speed;           if(angle>6.283185f) angle-=6.283185f;
    orb_spin2-=fdt*.7f*orb_speed;   if(orb_spin2<0) orb_spin2+=6.283185f;
    orb_spin3+=fdt*1.3f*orb_speed;  if(orb_spin3>6.283185f) orb_spin3-=6.283185f;
    float voice=pose->mode==MUSE_MODE_SPEAKING || pose->mode==MUSE_MODE_LISTENING ? orb_clip(pose->level) : 0;
    orb_voice+=(voice-orb_voice)*fminf(1.f,fdt*12.f);
    orb_inward=pose->mode==MUSE_MODE_LISTENING;
    for(int k=0;k<4;k++) if(orb_wave[k]>0) {
        orb_wave[k]+=(orb_inward?-110.f:110.f)*fdt;
        if(orb_wave[k]>96 || orb_wave[k]<6) orb_wave[k]=0;
    }
    int64_t t0=esp_timer_get_time();
    static unsigned frames, cost_sum, cost_max;
    static int64_t report_at;
    orb_rangle=angle; orb_t=pose->t; core_on=orb_budget_ok && mapped_px>=ORB_G;   /* read by the next frame drawn */
    orb_vis.mapped=mapped_px; orb_vis.core=core_on; orb_vis.speed=orb_speed; orb_vis.voice=orb_voice;   /* s3_18.py 20/12 b */
    orb_vis.gf=orb_gf; orb_vis.gr=orb_gr; orb_vis.gd=orb_gd;
    orb_rkick_us=esp_timer_get_time();
    if(orb_render_start()) {   /* s3_18.py 19/12: drawn beside the UI */
        if(!orb_ractive) { orb_ractive=1; xTaskNotifyGive(orb_rtask); }
    } else { orb_draw_frame(); revision++; }   /* as before: drawn here (19/12 s: a new frame) */
    int shown=-1;
    taskENTER_CRITICAL(&orb_rmux);
    static int64_t orb_next_us;   /* s3_175.py 20/12 v: dynamic rate, 12 frames/s when the Orbe moves, 8 at rest */
    extern bool muse_voice_in_call(void);   /* s3_175.py 21/12 ad */
    int64_t orb_period=muse_voice_in_call() ? 1000000/4 : ((orb_voice>.03f || orb_wave[0]>0 || orb_wave[1]>0 || orb_wave[2]>0 || orb_wave[3]>0 || orb_pulse_t0>=0) ? 1000000/12 : sf_rest_us);   /* gouverneur snn_faces.py */
    if(orb_gr>=0 && t0>=orb_next_us) { orb_gf=orb_gr; orb_gr=-1; shown=orb_gf;
        orb_next_us+=orb_period; if(orb_next_us<t0-orb_period/2) orb_next_us=t0+orb_period/2; }
    taskEXIT_CRITICAL(&orb_rmux);
    if(shown>=0) { orb_front=grid_mem[shown]; core_front=shown; frames++; revision++; }   /* grid and centres together; 19/12 s */
    if(shown>=0 && orb_rtask) xTaskNotifyGive(orb_rtask);   /* s3_18.py 19/12 m: the render task draws the next */
    cost_sum=orb_rcost_sum; cost_max=orb_rcost_max;
    if(t0>=report_at) {
        if(report_at) ESP_LOGI("spykorbe","draw: %u frames/10s shown, %u drawn, render avg=%uus max=%uus scale=%uus/s%s",
                               frames,orb_rframes,orb_rframes?cost_sum/orb_rframes:0,cost_max,orb_scale_us/10,orb_budget_ok?" smooth":" plain");
        if(report_at && frames) { unsigned pf=orb_rframes?orb_rframes:frames;   /* 19/12 j: parts are summed over drawn frames */
                               ESP_LOGI("spykorbe","draw parts us/frame: scene=%u cloud=%u (maths %u) links=%u anchors=%u pulse=%u bursts=%u faces=%u (shape %u); px/frame=%u (cloud %u) centres/frame=%u dropped=%u",
                               (unsigned)(orb_sec_us[0]/pf),(unsigned)(orb_sec_us[1]/pf),(unsigned)(orb_sec_us[6]/pf),(unsigned)(orb_sec_us[2]/pf),
                               (unsigned)(orb_sec_us[3]/pf),(unsigned)(orb_sec_us[4]/pf),(unsigned)(orb_sec_us[5]/pf),
                               (unsigned)(orb_sec_us[7]/pf),(unsigned)(orb_sec_us[8]/pf),
                               (unsigned)(orb_px_n/pf),orb_px_cloud/pf,core_sum/pf,core_drop);
                               memset(orb_sec_us,0,sizeof orb_sec_us); orb_px_n=orb_px_cloud=core_sum=core_drop=0; }
        if(report_at && ui_ticks) ESP_LOGI("spykorbe","ui: %u ticks/10s, interval avg=%uus max=%uus, scale %uus/tick",
                                     ui_ticks,ui_gap_sum/ui_ticks,ui_gap_max,orb_scale_us/ui_ticks);
        ui_ticks=ui_gap_sum=ui_gap_max=0;
        report_at=t0+10000000LL; frames=cost_sum=cost_max=0; orb_scale_us=0;
        orb_rcost_sum=orb_rcost_max=orb_rframes=0;
    }
}
IRAM_ATTR void muse_pixel_scale(uint16_t *dst,int stride_px,int x0,int x1,int y0,int y1) {   /* s3_18.py 19/12 t */
    const uint16_t *grid=(const uint16_t *)orb_front;   /* s3_18.py 19/12: the last finished frame */
    if(!orb_enabled) { muse_face_scale(dst,stride_px,x0,x1,y0,y1); return; }
    if(size_px==2*ORB_G && size_px==mapped_px && x0>=0 && y0>=0 && x1<size_px && y1<size_px && x1-x0<512) {
        int64_t t0=esp_timer_get_time();   /* s3_175.py 20/12 q: exact x2, each grid pixel a 2 x 2 block */
        uint32_t hrow[258];   /* 20/12 s: one grid pixel = one 32-bit word (two screen pixels) */
        int hr=-1, w=x1-x0+1, cf=core_front, xe=x0&~1, n=((x1-xe)>>1)+1;
        for(int y=y0;y<=y1;y++,dst+=stride_px) {
            int r=y>>1;
            if(r!=hr) { const uint16_t *a=grid+r*ORB_G+(xe>>1); for(int i=0;i<n;i++) { uint32_t v=a[i]; hrow[i]=v|(v<<16); } hr=r; }
            memcpy(dst,(const uint16_t *)hrow+(x0&1),w*sizeof(*dst));
            if(cf>=0) core_row(dst,y,x0,x1,cf);
        }
        orb_scale_us+=(unsigned)(esp_timer_get_time()-t0);
        return;
    }
    if(orb_budget_ok && size_px==mapped_px && x0>=0 && y0>=0 && x1<size_px && y1<size_px) {
        int64_t t0=esp_timer_get_time();   /* s3_18.py: bilinear, RGB565 spread over 32 bits */
        /* Each source row is interpolated across once per strip (measured 19/12: 4 taps per pixel
           straight from PSRAM cost ~30 ms a frame). Per call, on the stack: LVGL decodes with two
           draw threads at once. Row r sits in slot r&1, so rows r and r+1 never share a slot. */
        uint16_t hrow[2][516] __attribute__((aligned(4)));   /* 19/12 p: word-aligned like dst */
        const int off=(int)(((uintptr_t)dst>>1)&1);
        int hsrc[2]={-1,-1}, w=x1-x0+1, cf=core_front;   /* s3_18.py 19/12: crisp centres list */
        for(int y=y0;y<=y1;y++,dst+=stride_px) {
            int r0=lerp_at[y],r1=r0<ORB_G-1?r0+1:ORB_G-1;
            unsigned wy=lerp_w[y];
            for(int pass=0;pass<2;pass++) {
                int r=pass?r1:r0, slot=r&1;
                if(hsrc[slot]==r) continue;
                const uint16_t *a=grid+r*ORB_G;
                uint16_t *h=hrow[slot]+off;
                for(int x=x0;x<=x1;x++) {
                    int c0=lerp_at[x],c1=c0<ORB_G-1?c0+1:ORB_G-1;
                    unsigned qx=(lerp_w[x]+4u)>>3;   /* 0..4 quarters */
                    uint32_t pa=a[c0], pb=a[c1], m=(pa&pb)+(((pa^pb)&0xF7DEu)>>1);
                    uint32_t s1=qx<=1 ? pa : qx>=4 ? pb : m, s2=qx==0 ? pa : qx<=2 ? m : pb;
                    h[x-x0]=(uint16_t)((s1&s2)+(((s1^s2)&0xF7DEu)>>1));
                }
                hsrc[slot]=r;
            }
            const uint16_t *top=hrow[r0&1]+off,*bot=hrow[r1&1]+off;
            unsigned qy=(wy+4u)>>3;   /* 19/12 p: 0..4 quarters */
            if(r0!=r1 && qy==4) { memcpy(dst,bot,w*sizeof(*dst)); if(cf>=0) core_row(dst,y,x0,x1,cf); continue; }
            if(r0!=r1 && qy && (int)(((uintptr_t)dst>>1)&1)==off) {
                int x=0;
                if(off) { uint32_t t=top[0],b=bot[0],m=(t&b)+(((t^b)&0xF7DEu)>>1);
                          uint32_t s=qy==1 ? t : qy==3 ? b : m; dst[0]=(uint16_t)((s&m)+(((s^m)&0xF7DEu)>>1)); x=1; }
                const uint32_t *T=(const uint32_t*)(top+x),*B=(const uint32_t*)(bot+x); uint32_t *D=(uint32_t*)(dst+x);
                int n=(w-x)>>1;
                if(qy==2) for(int i=0;i<n;i++) { uint32_t t=T[i],b=B[i]; D[i]=(t&b)+(((t^b)&0xF7DEF7DEu)>>1); }
                else { const uint32_t *S=qy==1 ? T : B;
                    for(int i=0;i<n;i++) { uint32_t t=T[i],b=B[i],m=(t&b)+(((t^b)&0xF7DEF7DEu)>>1),s=S[i];
                                           D[i]=(s&m)+(((s^m)&0xF7DEF7DEu)>>1); } }
                x+=n<<1;
                if(x<w) { uint32_t t=top[x],b=bot[x],m=(t&b)+(((t^b)&0xF7DEu)>>1);
                          uint32_t s=qy==1 ? t : qy==3 ? b : m; dst[x]=(uint16_t)((s&m)+(((s^m)&0xF7DEu)>>1)); }
                if(cf>=0) core_row(dst,y,x0,x1,cf);
                continue;
            }
            if(!qy) wy=0;
            if(!wy || r0==r1) { memcpy(dst,top,w*sizeof(*dst)); if(cf>=0) core_row(dst,y,x0,x1,cf); continue; }
            for(int x=0;x<w;x++) {
                uint32_t p=(top[x]|((uint32_t)top[x]<<16))&0x07E0F81Fu, q=(bot[x]|((uint32_t)bot[x]<<16))&0x07E0F81Fu;
                uint32_t v=((p*(32-wy)+q*wy)>>5)&0x07E0F81Fu;
                dst[x]=(uint16_t)(v|(v>>16));
            }
            if(cf>=0) core_row(dst,y,x0,x1,cf);
        }
        orb_scale_us+=(unsigned)(esp_timer_get_time()-t0);
        return;
    }
    if(x0>x1 || y0>y1) return;
    if(size_px==mapped_px && x0>=0 && y0>=0 && x1<size_px && y1<size_px) {
        int previous=-1;
        for(int y=y0;y<=y1;y++,dst+=stride_px) {
            int row=sample_at[y];
            if(row==previous) {
                memcpy(dst,dst-stride_px,(x1-x0+1)*sizeof(*dst));
            } else {
                const uint16_t *src=grid+row*ORB_G;
                for(int x=x0;x<=x1;x++) dst[x-x0]=src[sample_at[x]];
                previous=row;
            }
        }
        return;
    }
    for(int y=y0;y<=y1;y++,dst+=stride_px) {
        int row=y*ORB_G/size_px;
        for(int x=x0;x<=x1;x++) {
            int col=x*ORB_G/size_px;
            dst[x-x0]=(unsigned)row<ORB_G && (unsigned)col<ORB_G ? grid[row*ORB_G+col] : 0;
        }
    }
}

/* bleu.py: the two world models' surprise, for the Bleu's spontaneous lines. */
float orb_face_surprise(void) { return orb_enabled ? orb_face_surp : 0.f; }
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
float orb_world_surprise(void) { return orb_wm_on ? wm.surprise : 0.f; }
#else
float orb_world_surprise(void) { return 1.f; }
#endif
/* bleu_outils.c : modèle du matériel, canal par canal. gain contre la meilleure référence (persistance, moyenne) ; NAN : ne bouge pas. */
int orb_monde_lit(float gain[11])
{
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
    if (!orb_wm_on || !wm.ready) return 0;
    for (int j = 0; j < 11; j++) {
        float b = wm.err[j][0] < wm_merr[j] ? wm.err[j][0] : wm_merr[j];
        gain[j] = wm.err[j][0] < 1e-9f || b < 1e-9f ? NAN : 1 - wm.err_mix[j] / b;
    }
    return 11;
#else
    (void)gain; return 0;
#endif
}
/* persona.h : entrées brutes de la représentation des deux registres.
 * Taux des 11 faces du SNN (population si elle tourne, sinon réseau 100/200),
 * surprise des faces, surprise du world model, 4 latents GHA. */
void orb_persona_raw(float rates[11], float *face_surp, float *wm_surp, float lat[4])
{
    if (rates) {
        for (int f = 0; f < 11; f++) rates[f] = 0.f;
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
        const OrbNet *net = orb_pop.n ? &orb_pop.net : &brain.net[brain.large];
        for (int f = 0; f < 11; f++)
            if (isfinite(net->rates[f])) rates[f] = net->rates[f];
#endif
    }
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
    if (face_surp) *face_surp = orb_enabled ? orb_face_surp : 0.f;
    if (wm_surp) *wm_surp = orb_wm_on ? wm.surprise : 1.f;
    if (lat) for (int i = 0; i < 4; i++) lat[i] = orb_lat[i];
#else
    if (face_surp) *face_surp = 0.f;
    if (wm_surp) *wm_surp = 1.f;
    if (lat) for (int i = 0; i < 4; i++) lat[i] = 0.f;
#endif
}

#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
void orb_set_enabled(int on) { orb_enabled = on; }   /* bleu.py: restored from NVS */
void orb_set_wm(int on) { orb_wm_on = on; }
int orb_get_enabled(void) { return orb_enabled; }
int orb_get_wm(void) { return orb_wm_on; }
#endif


#include "esp_heap_caps.h"
#include <math.h>
/* ---- weights.py: lecture des poids et réglage des vitesses d'apprentissage ---- */
void orb_weights_dump(void)
{
    printf("@w lr_wm=%.3f lr_fwm=%.3f surp=%.3f wm_ready=%d wm_surprise=%.3f faces_surprise=%.3f\n",
           orb_lr_wm, orb_lr_fwm, orb_surp_ema, (int)wm.ready, wm.surprise, orb_face_surp);
    for (int j = 0; j < WM_C; j++) {
        printf("@wm c=%d skill=%.3f err=%.5f a=", j, wm.skill[j], wm.err_mix[j]);
        for (int k = 0; k <= WM_LAGS; k++) printf("%s%.5f", k ? "," : "", wm.a[j][k]);
        float mx = 0; for (int i = 0; i < WM_X; i++) mx = fmaxf(mx, fabsf(wm.w[j][i]));
        printf(" wmax=%.5f w=", mx);
        for (int i = 0; i < WM_X; i++) printf("%s%.5f", i ? "," : "", wm.w[j][i]);
        printf("\n");
    }
    printf("@wmx x=");
    for (int i = 0; i < WM_X; i++) printf("%s%.5f", i ? "," : "", wm.x[i]);
    printf("\n");
    for (int f = 0; f < 11; f++)
        printf("@fwm f=%d rate=%.4f w=%.5f,%.5f,%.5f,%.5f err=%.5f gate=%.3f\n", f, fwm.r[f],
               fwm.w[f][0], fwm.w[f][1], fwm.w[f][2], fwm.w[f][3], fwm.err[f], fwm.gate[f]);
    enum { NC = sizeof(brain.cells) / sizeof(brain.cells[0]) };
    int prec[4] = {0}, spikes = 0;
    for (int i = 0; i < NC; i++) { prec[brain.cells[i].precision & 3]++; spikes += brain.cells[i].spike != 0; }
    printf("@snn cells=%d large=%d spikes=%d precision=%d,%d,%d,%d\n", NC, (int)brain.large, spikes,
           prec[0], prec[1], prec[2], prec[3]);
}

bool orb_weights_console(const char *line)
{
    if (strncmp(line, "w.", 2)) return false;
    if (!strcmp(line, "w.dump")) { orb_weights_dump(); return true; }
    static OrbWorld *snap_wm; static void *snap_fwm;   /* copie PSRAM, réversibilité */
    if (!strcmp(line, "w.snapshot")) {
        if (!snap_wm) snap_wm = heap_caps_malloc(sizeof wm, MALLOC_CAP_SPIRAM);
        if (!snap_fwm) snap_fwm = heap_caps_malloc(sizeof fwm, MALLOC_CAP_SPIRAM);
        if (snap_wm && snap_fwm) { memcpy(snap_wm, &wm, sizeof wm); memcpy(snap_fwm, &fwm, sizeof fwm); }
        printf("@w snapshot %s\n", snap_wm && snap_fwm ? "ok" : "mémoire");
        return true;
    }
    if (!strcmp(line, "w.restore")) {
        if (snap_wm && snap_fwm) { memcpy(&wm, snap_wm, sizeof wm); memcpy(&fwm, snap_fwm, sizeof fwm); }
        printf("@w restore %s\n", snap_wm ? "ok" : "aucun snapshot");
        return true;
    }
    if (!strcmp(line, "w.reset_wm")) { memset(&wm, 0, sizeof wm); printf("@w modèle du monde remis à zéro\n"); return true; }
    if (!strcmp(line, "w.reset_fwm")) { memset(&fwm, 0, sizeof fwm); printf("@w modèle des faces remis à zéro\n"); return true; }
    static const struct { const char *k; float *v, lo, hi; } P[] = {
        {"w.lr_wm=", &orb_lr_wm, 0, .5f}, {"w.lr_fwm=", &orb_lr_fwm, 0, .5f}, {"w.surp=", &orb_surp_ema, .01f, .5f}};
    for (size_t i = 0; i < sizeof P / sizeof *P; i++) {
        size_t n = strlen(P[i].k);
        if (strncmp(line, P[i].k, n)) continue;
        char *end; float v = strtof(line + n, &end);
        if (end == line + n || *end || !(v >= P[i].lo && v <= P[i].hi)) { printf("@w refus %s\n", line); return true; }
        *P[i].v = v;
        printf("@w %s%.3f\n", P[i].k + 2, v);
        return true;
    }
    printf("@w inconnu\n");
    return true;
}
