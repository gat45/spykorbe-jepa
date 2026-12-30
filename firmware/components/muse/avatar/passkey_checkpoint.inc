/* Included by muse_pixel.c on S3 1.8 only. Worker-owned model state is streamed
 * directly to SD; no duplicate neural state, no model format quantization.
 * This is a one-shot transition checkpoint, not a periodic save format. */
#include <stdatomic.h>
#include <unistd.h>
#include <errno.h>
#include "esp_rom_crc.h"
#ifndef PK_PATH
#define PK_PATH "/sdcard/orbe/passkey.chk"
#define PK_TMP "/sdcard/orbe/passkey.tmp"
#endif
#define PK_MAGIC UINT32_C(0x504b4331)
enum { PK_IDLE, PK_ASK, PK_WRITE, PK_READY, PK_FAILED, PK_CANCEL };
extern bool muse_passkey_resume_pending(void);
extern void muse_passkey_resume_clear(void);
static atomic_int pk_state;
static bool pk_restore_checked;
typedef struct {
    uint32_t magic, version, rls, brain_size, jepa_size, world_size, net_size;
    uint32_t n, bits, bytes, crc;
} pk_header_t;
typedef struct { void *p; size_t n; } pk_span_t;
static unsigned pk_spans(pk_span_t *s, bool pop)
{
    unsigned k=0;
#define SPAN(v) do { s[k++]=(pk_span_t){&(v),sizeof(v)}; } while(0)
    SPAN(brain); SPAN(bj); SPAN(wm); SPAN(fwm);
    SPAN(wm_mu); SPAN(wm_merr); SPAN(wm_mu_ok);
    SPAN(fwm_mu); SPAN(fwm_merr); SPAN(pal); SPAN(orb_n_base);
    if (pop) {
        SPAN(orb_pop.net);
        s[k++]=(pk_span_t){orb_pop.cell,orb_pop.n*sizeof(*orb_pop.cell)};
        s[k++]=(pk_span_t){orb_pop.in,orb_pop.n*sizeof(*orb_pop.in)};
        s[k++]=(pk_span_t){orb_pop.fired,(orb_pop.n+7)/8};
    }
#undef SPAN
    return k;
}
static bool pk_header_valid(const pk_header_t *h)
{
    if (h->magic!=PK_MAGIC || h->version!=1 || h->rls!=ORB_RLS38 ||
        h->brain_size!=sizeof brain || h->jepa_size!=sizeof bj ||
        h->world_size!=sizeof wm || h->net_size!=sizeof(OrbNet) ||
        h->n>ORB_POP_MAX || (h->n && h->n<ORB_POP_MIN) ||
        (h->n && h->bits!=2 && h->bits!=4 && h->bits!=8 && h->bits!=16) ||
        (!h->n && h->bits)) return false;
    pk_span_t s[15]; unsigned k=pk_spans(s,false);
    size_t bytes=0;
    for(unsigned i=0;i<k;i++) bytes+=s[i].n;
    if(h->n) bytes+=sizeof(OrbNet)+h->n*(sizeof(OrbCell)+sizeof(float))+(h->n+7)/8;
    return h->bytes==bytes;
}
static bool pk_check(FILE *f,pk_header_t *h)
{
    uint8_t buf[256]; uint32_t crc=0;
    if(fread(h,1,sizeof *h,f)!=sizeof *h || !pk_header_valid(h)) return false;
    /* Bind version, population metadata and all payload bytes. */
    crc=esp_rom_crc32_le(crc,(const uint8_t*)h,offsetof(pk_header_t,crc));
    for(size_t left=h->bytes;left;) {
        size_t n=left>sizeof buf?sizeof buf:left;
        if(fread(buf,1,n,f)!=n) return false;
        crc=esp_rom_crc32_le(crc,buf,n);
        left-=n;
    }
    return crc==h->crc && fgetc(f)==EOF && !ferror(f);
}
static bool pk_write(void)
{
    pk_span_t s[15]; unsigned k=pk_spans(s,orb_pop.n!=0);
    pk_header_t h={.magic=PK_MAGIC,.version=1,.rls=ORB_RLS38,
        .brain_size=sizeof brain,.jepa_size=sizeof bj,.world_size=sizeof wm,
        .net_size=sizeof(OrbNet),.n=orb_pop.n,.bits=orb_pop.n?orb_pop.bits:0};
    for(unsigned i=0;i<k;i++) h.bytes+=s[i].n;
    h.crc=esp_rom_crc32_le(0,(const uint8_t*)&h,offsetof(pk_header_t,crc));
    for(unsigned i=0;i<k;i++) h.crc=esp_rom_crc32_le(h.crc,s[i].p,s[i].n);
    /* Never overwrite a pending checkpoint. */
    if(access(PK_PATH,F_OK)==0 || errno!=ENOENT) return false;
    FILE *f=fopen(PK_TMP,"wb");
    if(!f) return false;
    bool ok=fwrite(&h,1,sizeof h,f)==sizeof h;
    for(unsigned i=0;ok&&i<k;i++) ok=fwrite(s[i].p,1,s[i].n,f)==s[i].n;
    if(fflush(f)!=0 || fsync(fileno(f))!=0) ok=false;
    if(fclose(f)!=0) ok=false;
    if(ok) {
        f=fopen(PK_TMP,"rb");
        pk_header_t r;
        ok=f && pk_check(f,&r) && !memcmp(&r,&h,sizeof h);
        if(f) fclose(f);
    }
    if(ok) ok=rename(PK_TMP,PK_PATH)==0;
    if(!ok) unlink(PK_TMP);
    return ok;
}
static bool pk_restore(void)
{
    FILE *f=fopen(PK_PATH,"rb");
    if(!f) return errno==ENOENT && !muse_passkey_resume_pending();
    pk_header_t h;
    bool ok=pk_check(f,&h) && fseek(f,sizeof h,SEEK_SET)==0;
    pk_span_t s[15]; unsigned k=pk_spans(s,false);
    for(unsigned i=0;ok&&i<k;i++) ok=fread(s[i].p,1,s[i].n,f)==s[i].n;
    if(ok && brain.large>1) ok=false;
    if(ok) {
        /* Rebuild only deterministic topology; the complete RLS covariance,
         * readout and neuron state are read from the verified checkpoint. */
        orb_pop_free(&orb_pop);
        unsigned bw=0;
        if(h.n) {
            for(;bw<PAL_B && PAL_BITS[bw]!=h.bits;bw++) {}
            ok=bw<PAL_B && !orb_pop_build(&orb_pop,h.n,h.bits,
                brain.cells+100*brain.large,100+100*brain.large,&brain.net[brain.large]);
            if(ok) {
                unsigned all=pk_spans(s,true);
                for(unsigned i=k;ok&&i<all;i++) ok=fread(s[i].p,1,s[i].n,f)==s[i].n;
            }
        }
        if(ok) {
            orb_n_now=orb_n_want=h.n?h.n:100;
            orb_b_now=orb_b_want=bw;
            /* No temporal sample spans the offline interval. Learned weights,
             * covariance, normalizers and errors remain bit-identical. */
            bj.hist=0;
            fwm.t=esp_timer_get_time();
            sd_next_us=fwm.t+120000000LL;
        }
    }
    if(fclose(f)!=0) ok=false;
    /* Keep a recovered checkpoint as a fallback until the next verified
     * transition. A distinct consumed name prevents replay on normal boot. */
    if(ok) {
        unlink(PK_PATH ".prev");
        ok=rename(PK_PATH,PK_PATH ".prev")==0;
    }
    if(ok) {
        muse_passkey_resume_clear();
        ESP_LOGI("spykorbe","passkey checkpoint restored (RLS38=%u, n=%u)",h.rls,h.n);
    }
    return ok;
}
bool orb_passkey_checkpoint(void)
{
    if(!atomic_load(&pk_sd_ready) || !sd_ok) return false;
    int old=PK_IDLE;
    if(!atomic_compare_exchange_strong(&pk_state,&old,PK_ASK)) return false;
    int64_t deadline=esp_timer_get_time()+15000000LL;
    while(esp_timer_get_time()<deadline) {
        int state=atomic_load(&pk_state);
        if(state==PK_READY) return true;
        if(state==PK_FAILED) { atomic_store(&pk_state,PK_IDLE); return false; }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    atomic_store(&pk_state,PK_CANCEL);
    return false;
}
void orb_passkey_checkpoint_abort(void) { atomic_store(&pk_state,PK_CANCEL); }
/* Call only at a worker step boundary; never operate from the console thread. */
static bool pk_poll(void)
{
    if(!atomic_load(&pk_sd_ready)) {
        if(muse_passkey_resume_pending()) { vTaskDelay(pdMS_TO_TICKS(100)); return true; }
        return false;
    }
    if(!pk_restore_checked) {
        /* Let the normal loader apply its older SD state first. Journal
         * exchange must not be overwritten while the writer owns bj_buf. */
        if(sd_in_ready==1) orb_sd_sync(&brain);
        if(atomic_load(&bj_xchg)!=0) return false;
        if(!pk_restore()) {
            ESP_LOGE("spykorbe","passkey checkpoint unreadable: training frozen");
            vTaskDelay(pdMS_TO_TICKS(100));
            return true;
        }
        pk_restore_checked=true;
    }
    int state=atomic_load(&pk_state);
    if(state==PK_CANCEL) {
        unlink(PK_TMP); unlink(PK_PATH);
        atomic_store(&pk_state,PK_IDLE);
        return false;
    }
    if(state==PK_ASK) {
        if(!sd_ok || atomic_load(&bj_xchg)!=0 || sd_out_ready) return false;
        int expected=PK_ASK;
        if(!atomic_compare_exchange_strong(&pk_state,&expected,PK_WRITE)) return false;
        bool ok=pk_write();
        expected=PK_WRITE;
        if(!atomic_compare_exchange_strong(&pk_state,&expected,ok?PK_READY:PK_FAILED)) {
            if(ok) unlink(PK_PATH);
        }
        return true;
    }
    if(state==PK_READY || state==PK_WRITE) {
        vTaskDelay(pdMS_TO_TICKS(20)); /* freeze exact state until planned restart */
        return true;
    }
    return false;
}
