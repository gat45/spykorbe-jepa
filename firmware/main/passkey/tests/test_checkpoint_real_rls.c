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
#define ORB_RLS38 1
#define PAL_B 4
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define pdMS_TO_TICKS(x) (x)
static int64_t esp_timer_get_time(void){static int64_t t;return t+=1000000;}
static void vTaskDelay(int x){(void)x;}
#include "../../../components/muse/avatar/pop.h"
static Orb brain;
#include "../../../components/muse/avatar/bleu_jepa.h"
void conscience_external(void) {}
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
static OrbPop orb_pop;
#define orb_sd_sync(x) ((void)(x))
static bool resume;
bool muse_passkey_resume_pending(void){return resume;}
void muse_passkey_resume_clear(void){resume=false;}
#include "../../../components/muse/avatar/passkey_checkpoint.inc"
static void advance(unsigned start,unsigned count){
    for(unsigned t=start;t<start+count;t++){
        float u[4]={(float)(t%13)/13.f,(float)(t%7)/7.f,(float)(t%17)/17.f,(float)(t%19)/19.f};
        orb_pop_step(&orb_pop,u);
        float hw[11];for(unsigned j=0;j<11;j++)hw[j]=(float)((t+j)%31)/31.f;
        bj_step(orb_pop.net.rates,hw);
    }
}
int main(void){
    unlink(PK_PATH);unlink(PK_TMP);unlink(PK_PATH ".prev");
    for(unsigned n=200;n<=2000;n+=1800){
        memset(&brain,0,sizeof brain);memset(&bj,0,sizeof bj);
        assert(!orb_pop_build(&orb_pop,n,8,brain.cells,100,&brain.net[0]));
        advance(0,200);
        assert(orb_pop.net.samples>0);
        assert(bj.a.n==200);BleuJepa saved=bj;
        assert(pk_write());
        advance(200,100);
        OrbNet expect=orb_pop.net;
        uint32_t cells=esp_rom_crc32_le(0,(const uint8_t*)orb_pop.cell,n*sizeof(*orb_pop.cell));
        uint32_t current=esp_rom_crc32_le(0,(const uint8_t*)orb_pop.in,n*sizeof(*orb_pop.in));
        assert(pk_restore());
        saved.hist=0;assert(!memcmp(&bj,&saved,sizeof bj));
        assert(orb_pop.n==n&&orb_pop.bits==8);
        advance(200,100);
        assert(!memcmp(&orb_pop.net,&expect,sizeof expect));
        assert(cells==esp_rom_crc32_le(0,(const uint8_t*)orb_pop.cell,n*sizeof(*orb_pop.cell)));
        assert(current==esp_rom_crc32_le(0,(const uint8_t*)orb_pop.in,n*sizeof(*orb_pop.in)));
        printf("real RLS38/LIF: %u neurons, 100 continuation steps, net/covariance/cells/current EXACT; JEPA weights/stats exact at restore\n",n);
        orb_pop_free(&orb_pop);
    }
    assert(!orb_passkey_checkpoint());assert(!pk_poll());orb_passkey_checkpoint_abort();
    unlink(PK_PATH ".prev");
}
