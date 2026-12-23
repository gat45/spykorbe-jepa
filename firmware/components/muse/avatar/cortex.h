#pragma once
#include "model.h"
#ifndef ORB_RLS38
#define ORB_RLS38 0
#endif
#include <math.h>
#include <string.h>

typedef struct {
    float v, a, x, y;
    uint8_t refractory, spike, precision, stable;
} OrbCell;

#if ORB_RLS38
#include "rls.h"
#else
enum { ORB_D=16 };
#endif
typedef struct {
#if ORB_RLS38
    float covariance[ORB_TRI], ema[11];
#endif
    float rates[11], feature[ORB_D], pred[4], w[4][ORB_D], loss;
    float last[4], trend[4], mean[4], residual[4], error[4][5], recall[4];
    uint8_t history[16][4], cursor, length;
    unsigned samples;
} OrbNet;

typedef struct {
    OrbNet net[2];
    // The small challenger never needs slots 100..199.
    OrbCell cells[300];
    unsigned phase, large, pulse;
    uint8_t fired[2][25];
} Orb;

static inline float orb_clip(float x) { return !isfinite(x) || x < 0 ? 0 : x > 1 ? 1 : x; }

// Packed banks in flash. A cell selects one bank for all incoming weights.
static inline float orb_weight(unsigned k, unsigned p) {
    static const uint16_t *const bank[] = {orb_q2,orb_q4,orb_q8,orb_q16};
    static const float scale[] = {ORB_SCALE,ORB_SCALE/7,ORB_SCALE/127,ORB_SCALE/32767};
    unsigned bits=2u<<p, sign=1u<<(bits-1), bit=k*bits;
    int q=(bank[p][bit>>4]>>(bit&15)) & (2*sign-1);
    return ((q^(int)sign)-(int)sign)*(p==0 && k>=800 ? ORB_REC2 : scale[p]);
}

static inline float orb_current(unsigned i, unsigned p, const float *u, const uint8_t *prev) {
    float x=0;
    for(unsigned j=0;j<4;j++) x+=u[j]*orb_weight(i*4+j,p);
    for(unsigned k=orb_offset[i];k<orb_offset[i+1];k++)
        if(prev[orb_source[k]]) x+=orb_weight(800+k,p);
    return x;
}

static inline void orb_readout(OrbNet *net, const float *u, const unsigned hits[11], const unsigned count[11]);
static volatile unsigned orb_active=100;   /* s3_18.py: 100, 50 or 25 (small population) */
static unsigned orb_active_step=100;   /* 23/12: orb_active sampled once per orb_step */
static inline int orb_on(unsigned i) {
    static uint8_t rank[100], per_face[11], ready;
    if(!ready) {
        for(unsigned k=0;k<100;k++) rank[k]=per_face[orb_face[k]]++;
        ready=1;
    }
    unsigned f=orb_face[i];
    return rank[i] < (per_face[f]*orb_active_step+99)/100;
}
static inline void orb_run(Orb *o, unsigned large, const float *u) {
    OrbNet *net=&o->net[large];
    OrbCell *cell=o->cells+100*large;
    unsigned n=100+100*large;
    memset(o->fired[large],0,sizeof(o->fired[large]));
    unsigned count[11]={0}, hits[11]={0};
    uint8_t prev[200]={0};
    for(unsigned i=0;i<n;i++) if(large || orb_on(i)) count[orb_face[i]]++;
    for(unsigned t=0;t<5;t++) {
        for(unsigned i=0;i<n;i++) prev[i]=cell[i].spike;
        for(unsigned i=0;i<n;i++) {
            OrbCell *z=&cell[i];
            if(!large && !orb_on(i)) { z->spike=0; z->v=0; continue; }   /* s3_18.py: resting cell */
            unsigned kind=orb_kind[i];
            float base=orb_decay[i]*.01f*z->v;
            if(kind==2) {
                z->x=.72f*z->x+.24f*prev[i];
                z->y=.96f*z->y-.07f*prev[i];
                base+=z->x+z->y;
            } else if(kind==3) {
                base=.83091f*z->v-.37106f*z->x;
                z->x=.37106f*z->v+.83091f*z->x;
            }
            z->a*=.95f;
            float threshold=1+z->a;
            float v=z->refractory ? 0 : base+orb_current(i,z->precision,u,prev);   /* snn_wm.py */
            // Probe one fifth of the cells per tick against the INT16 bank.
            if(i%5==t && !z->refractory) {
                float ref=z->precision==3 ? v : base+orb_current(i,3,u,prev);
                float tol=.002f+.12f*fabsf(ref-threshold);
                if(fabsf(ref-v)>tol || (ref>=threshold)!=(v>=threshold)) {
                    if(z->precision<3) z->precision++;
                    z->stable=0;
                    v=ref;
                } else if(z->precision && ++z->stable>=8) {
                    float trial=base+orb_current(i,z->precision-1,u,prev);
                    if(fabsf(ref-trial)<tol*.5f && (trial>=threshold)==(ref>=threshold))
                        z->precision--;
                    z->stable=0;
                }
            }
            z->spike=!z->refractory && v>=threshold;
            z->v=(z->spike || z->refractory)?0:fmaxf(-8,fminf(8,v));
            if(z->refractory) z->refractory--;
            if(z->spike) {
                o->fired[large][i>>3]|=1u<<(i&7);
                z->refractory=2;
                if(kind==1) z->a+=.2f;
                hits[orb_face[i]]++;
            }
        }
    }
    orb_readout(net,u,hits,count);
}

// The readout: learns from the eleven face rates, whatever population produced them.
static inline void orb_readout(OrbNet *net, const float *u, const unsigned hits[11], const unsigned count[11]) {
    // Score only forecasts issued before this observation. Learn the increment,
    // not the absolute level. The four outputs have independent error histories.
    float delta[4];
#if ORB_RLS38
    if(net->samples) orb_rls(net->covariance,net->w,net->feature,u,net->last);
    else {
        orb_reset_p(net->covariance);
        memset(net->rates,0,sizeof net->rates);
        memset(net->ema,0,sizeof net->ema);
    }
#else
    float norm=.05f;
    for(int k=0;k<16;k++) norm+=net->feature[k]*net->feature[k];
    float eta=.16f/norm;
#endif
    for(int j=0;j<4;j++) {
        delta[j]=net->samples ? u[j]-net->last[j] : 0;
        if(!net->samples) { net->mean[j]=u[j]; continue; }
        float e=u[j]-net->pred[j];
        net->loss+=e*e;
        float prior[]={net->last[j],net->trend[j],net->mean[j],
                       orb_clip(net->last[j]+net->residual[j]),net->recall[j]};
        for(int k=0;k<5;k++) {
            float d=u[j]-prior[k];
            net->error[j][k]+=.04f*(d*d-net->error[j][k]);
        }
#if !ORB_RLS38
        float correction=eta*(delta[j]-net->residual[j]);
        for(int k=0;k<16;k++) net->w[j][k]+=correction*net->feature[k];
#endif
        net->mean[j]+=.06f*(u[j]-net->mean[j]);
    }
    // Recall a known successor of the most recent matching pair. Exclude
    // the newest observation from the search until the query is complete.
    uint8_t key[4];
    for(int j=0;j<4;j++) key[j]=(uint8_t)(orb_clip(u[j])*255+.5f);
    int match=-1, pos=net->cursor;
#define ORB_D1(x,y) ((x)>(y)?(x)-(y):(y)-(x))
#define ORB_NEAR(a,b) (ORB_D1((a)[0],(b)[0])<=4 && ORB_D1((a)[1],(b)[1])<=4 && ORB_D1((a)[2],(b)[2])<=4 && ORB_D1((a)[3],(b)[3])<=4)   /* snn_wm.py */
    for(int age=2;age<net->length;age++) {
        int k=(pos+16-age)&15;
        if(ORB_NEAR(key,net->history[k]) &&
           ORB_NEAR(net->history[(pos+15)&15],net->history[(k+15)&15])) {
            match=(k+1)&15;
            break;
        }
    }
    memcpy(net->history[pos],key,4);
    net->cursor=(pos+1)&15;
    if(net->length<16) net->length++;
    net->feature[0]=.1f;
#if ORB_RLS38
    for(int f=0;f<11;f++) {
        net->feature[16+f]=net->rates[f];
        net->ema[f]+=.25f*(net->rates[f]-net->ema[f]);
        net->feature[27+f]=net->ema[f];
    }
#endif
    for(int f=0;f<11;f++)
        net->feature[f+1]=net->rates[f]=count[f] ? (float)hits[f]/(5*count[f]) : 0;
    for(int j=0;j<4;j++)
        net->feature[12+j]=delta[j]+.25f*net->residual[j];
    for(int j=0;j<4;j++) {
        float sum=0;
        for(int k=0;k<ORB_D;k++) sum+=net->feature[k]*net->w[j][k];
        net->residual[j]=fmaxf(-1,fminf(1,sum));
        net->last[j]=u[j];
        net->trend[j]=orb_clip(u[j]+delta[j]);
        net->recall[j]=match<0 ? u[j] : net->history[match][j]*(1.f/255);
        float next[]={u[j],net->trend[j],net->mean[j],orb_clip(u[j]+sum),net->recall[j]};
        int best=0;
        for(int k=1;k<5;k++) if(net->error[j][k]<net->error[j][best]) best=k;
#if ORB_RLS38
        net->pred[j]=orb_mix8(next,net->error[j],best);
#else
        net->pred[j]=next[best];
#endif
    }
    net->samples=1;
}

// s3_18.py governor: 0 = lean (no challenger, no 200-neuron population). Set by the worker.
static volatile unsigned orb_budget_ok=1;
static inline void orb_shrink(Orb *o) {   /* keep what the large population learned */
    if(!o->large) return;
    o->net[0]=o->net[1];
    memcpy(o->cells,o->cells+100,100*sizeof(OrbCell));
    o->large=0; o->phase=0;
}

// Never infer a one-step transition across sleep. Retain the slow weights and
// the selected population, discard stale spikes, trial losses and short traces.
static inline void orb_gap(Orb *o) {
    OrbNet *net=&o->net[o->large];
    enum { ORB_NC = sizeof(o->cells)/sizeof(o->cells[0]) };
    uint8_t keep[ORB_NC];   /* snn_wm.py: la précision choisie survit au trou */
    for(int i=0;i<ORB_NC;i++) keep[i]=o->cells[i].precision;
    memset(o->cells,0,sizeof(o->cells));
    for(int i=0;i<ORB_NC;i++) o->cells[i].precision=keep[i];
    memset(net->error,0,sizeof(net->error));
    memset(net->residual,0,sizeof(net->residual));
    memset(net->history,0,sizeof(net->history));
    net->cursor=net->length=0;
    net->samples=0;
    net->loss=0;
    o->phase=o->pulse=0;
}

static inline void orb_step(Orb *o, const float *u) {
    // A missing observation is a gap. Do not invent a target across it.
    float input[4];
    for(unsigned j=0;j<4;j++) {
        if(!isfinite(u[j])) { orb_gap(o); return; }
        input[j]=orb_clip(u[j]);
    }
    u=input;
    orb_active_step=orb_active;   /* 23/12: stable within the step (both populations see the same set) */
    if(o->pulse) o->pulse--;
    if(!orb_budget_ok) orb_shrink(o);
    unsigned other=1-o->large;
    // Clone before either population consumes the first warm-up observation.
    if(o->phase==88) {
        o->net[other]=o->net[o->large];
        memcpy(o->cells+100*other,o->cells+100*o->large,100*sizeof(OrbCell));
        if(other) memset(o->cells+200,0,100*sizeof(OrbCell));
    }
    orb_run(o,o->large,u);
    if(o->phase>=88 && orb_budget_ok) orb_run(o,other,u);
    if(o->phase==95) o->net[0].loss=o->net[1].loss=0;
    if(++o->phase==128) {
        float small=o->net[0].loss, big=o->net[1].loss;
        if(!o->large && orb_budget_ok && big<small*.98f) { o->large=1; o->pulse=8; }
        else if(o->large && small<=big*1.005f) o->large=0;
        o->phase=0;
    }
}
