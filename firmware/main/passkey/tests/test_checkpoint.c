#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <unistd.h>
#include <sys/stat.h>
#define PK_PATH "passkey-test.chk"
#define PK_TMP "passkey-test.tmp"
#ifndef ORB_RLS38
#define ORB_RLS38 1
#endif
#define ORB_POP_MIN 50
#define ORB_POP_MAX 8000
#define PAL_B 4
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define pdMS_TO_TICKS(x) (x)
static int64_t esp_timer_get_time(void){static int64_t t;return t+=1000000;}
static void vTaskDelay(int x){(void)x;}
typedef struct {float w[4][38];float covariance[741];} OrbNet;
typedef struct {float v[4];uint8_t p[4];} OrbCell;
static struct {OrbNet net[2];OrbCell cells[300];unsigned large;} brain;
static struct {float w[800];unsigned hist;} bj;
static struct {float w[418];} wm;
static struct {float w[44];int64_t t;} fwm;
static float wm_mu[11],wm_merr[11],fwm_mu[11],fwm_merr[11];
static bool wm_mu_ok;
static float pal[32][4];
static unsigned orb_n_base,orb_n_now,orb_n_want,orb_b_now,orb_b_want;
static int64_t sd_next_us;
static atomic_int bj_xchg,sd_in_ready,sd_out_ready;
static atomic_bool pk_sd_ready;
static bool sd_ok;
static const unsigned PAL_BITS[]={16,8,4,2};
typedef struct {unsigned n,bits;OrbNet net;OrbCell *cell;float *in;uint8_t *fired;} Pop;
static Pop orb_pop;
static void orb_pop_free(Pop *p){free(p->cell);free(p->in);free(p->fired);memset(p,0,sizeof *p);}
static int orb_pop_build(Pop *p,unsigned n,unsigned bits,const OrbCell *cells,unsigned have,const OrbNet *net){
    (void)cells;(void)have;p->n=n;p->bits=bits;p->net=*net;
    p->cell=calloc(n,sizeof *p->cell);p->in=calloc(n,sizeof *p->in);p->fired=calloc((n+7)/8,1);
    return !(p->cell&&p->in&&p->fired);
}
#define orb_sd_sync(x) ((void)(x))
static bool resume;
bool muse_passkey_resume_pending(void){return resume;}
void muse_passkey_resume_clear(void){resume=false;}
#include "../../../components/muse/avatar/passkey_checkpoint.inc"
int main(void){
    unlink(PK_PATH);unlink(PK_TMP);unlink(PK_PATH ".prev");
    for(unsigned n=200;n<=2000;n+=1800){
        brain.net[0].covariance[740]=1.25f;bj.w[799]=0.75f;wm.w[417]=3.5f;
        assert(!orb_pop_build(&orb_pop,n,8,brain.cells,100,&brain.net[0]));
        orb_pop.net.covariance[740]=9.125f;orb_pop.cell[n-1].v[0]=0.125f;
        assert(pk_write());assert(!pk_write()); /* pending record cannot be overwritten */
        memset(&brain,0,sizeof brain);memset(&bj,0,sizeof bj);memset(&wm,0,sizeof wm);
        orb_pop_free(&orb_pop);
        assert(pk_restore());
        assert(orb_pop.n==n&&orb_pop.bits==8&&orb_pop.net.covariance[740]==9.125f);
        assert(orb_pop.cell[n-1].v[0]==0.125f&&brain.net[0].covariance[740]==1.25f);
        assert(bj.w[799]==0.75f&&wm.w[417]==3.5f);
        assert(pk_write());FILE *f=fopen(PK_PATH,"r+b");assert(f);
        assert(fseek(f,-1,SEEK_END)==0);int c=fgetc(f);assert(c!=EOF);
        assert(fseek(f,-1,SEEK_END)==0);fputc(c^1,f);fclose(f);
        assert(!pk_restore());assert(orb_pop.net.covariance[740]==9.125f); /* reject before mutating */
        unlink(PK_PATH);orb_pop_free(&orb_pop);
    }
    assert(!orb_passkey_checkpoint()); /* SD not ready */
    resume=true;assert(pk_poll());assert(!pk_restore());resume=false;
    atomic_store(&pk_sd_ready,true);sd_ok=true;pk_restore_checked=true;
    atomic_store(&pk_state,PK_ASK);assert(pk_poll());assert(atomic_load(&pk_state)==PK_READY);
    orb_passkey_checkpoint_abort();assert(!pk_poll());assert(access(PK_PATH,F_OK)!=0);
    unlink(PK_PATH ".prev");
    puts("checkpoint: 200/2000, covariance and JEPA exact; corruption/abort rejected");
}
