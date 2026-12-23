#pragma once
#include "cortex.h"

#if ORB_FORECAST_V1
// Predict next resource levels from the previous window. Score before training.
typedef struct {
    float w[3][19], x[19], prev[3], next[3], loss[3], hold[3];
    unsigned ready, samples;
} OrbForecast;

static inline void forecast_step(OrbForecast *f,const float pose[4],
                                 const float rates[11],const float now[3]) {
    float norm=.02f;
    for(int i=0;i<19;i++) norm+=f->x[i]*f->x[i];
    if(f->ready) {
        for(int j=0;j<3;j++) {
            float e=now[j]-f->next[j], d=now[j]-f->prev[j];
            f->loss[j]+=e*e;
            f->hold[j]+=d*d;
            for(int i=0;i<19;i++) f->w[j][i]+=.12f*e*f->x[i]/norm;
        }
        f->samples++;
    }
    f->x[0]=.1f;
    memcpy(f->x+1,rates,11*sizeof(float));
    memcpy(f->x+12,pose,4*sizeof(float));
    for(int j=0;j<3;j++) f->x[16+j]=f->ready ? now[j]-f->prev[j] : 0;
    for(int j=0;j<3;j++) {
        float change=0;
        for(int i=0;i<19;i++) change+=f->w[j][i]*f->x[i];
        f->next[j]=orb_clip(now[j]+change);
        f->prev[j]=now[j];
    }
    f->ready=1;
}
#else
// Predict next resource levels. Three candidates per channel, scored before
// training: hold (last value), NLMS on spike rates and pose (v1), and an
// autoregression on the channel's own last 4 changes. A model counts only
// while its recent error is 10% below hold's, so a near-constant channel
// (free RAM, PSRAM) falls back to hold instead of fitting noise. On device v1
// lost to hold on both memory channels in 4/4 windows (RAM-PLUS2.md).
enum { ORB_FC_LAGS = 4 };
#ifndef ORB_FC_RATE
#define ORB_FC_RATE .02f    /* error EMA per candidate (.05: compute 0.771 vs 0.746 of hold) */
#endif
#ifndef ORB_FC_MIX
#define ORB_FC_MIX 1        /* 1: inverse-error mix, 0: pick the best */
#endif
typedef struct {
    float w[3][19], x[19], prev[3], next[3], loss[3], hold[3];
    unsigned ready, samples;
    float a[3][ORB_FC_LAGS+1], lag[3][ORB_FC_LAGS], err[3][3], guess[3][3];
    unsigned seen;
    uint8_t pick[3];
} OrbForecast;

static inline void forecast_step(OrbForecast *f,const float pose[4],
                                 const float rates[11],const float now_in[3]) {
    float now[3];
    for(int j=0;j<3;j++) now[j]=isfinite(now_in[j]) ? now_in[j] : f->prev[j];
    float norm=.02f;
    for(int i=0;i<19;i++) norm+=f->x[i]*f->x[i];
    if(f->ready) {
        for(int j=0;j<3;j++) {
            float e=now[j]-f->next[j], d=now[j]-f->prev[j];
            f->loss[j]+=e*e;
            f->hold[j]+=d*d;
            for(int c=0;c<3;c++) {
                float g=now[j]-f->guess[j][c];
                f->err[j][c]+=ORB_FC_RATE*(g*g-f->err[j][c]);
            }
            float e1=now[j]-f->guess[j][1];
            for(int i=0;i<19;i++) f->w[j][i]+=.12f*e1*f->x[i]/norm;
            // AR on own changes: target is this change, inputs the 4 before it.
            float an=1e-6f, e2=d-f->a[j][ORB_FC_LAGS];
            for(int k=0;k<ORB_FC_LAGS;k++) { an+=f->lag[j][k]*f->lag[j][k]; e2-=f->a[j][k]*f->lag[j][k]; }
            for(int k=0;k<ORB_FC_LAGS;k++) {
                float v=f->a[j][k]+.3f*e2*f->lag[j][k]/an;
                f->a[j][k]=!isfinite(v) ? 0 : v>1.5f ? 1.5f : v<-1.5f ? -1.5f : v;
            }
            f->a[j][ORB_FC_LAGS]+=.02f*e2;
            for(int k=ORB_FC_LAGS-1;k>0;k--) f->lag[j][k]=f->lag[j][k-1];
            f->lag[j][0]=d;
        }
        f->samples++;
        if(f->seen<1000000) f->seen++;
    } else memset(f->lag,0,sizeof f->lag);
    f->x[0]=.1f;
    memcpy(f->x+1,rates,11*sizeof(float));
    memcpy(f->x+12,pose,4*sizeof(float));
    for(int j=0;j<3;j++) f->x[16+j]=f->ready ? f->lag[j][0] : 0;
    for(int j=0;j<3;j++) {
        float change=0, ar=f->a[j][ORB_FC_LAGS];
        for(int i=0;i<19;i++) change+=f->w[j][i]*f->x[i];
        for(int k=0;k<ORB_FC_LAGS;k++) ar+=f->a[j][k]*f->lag[j][k];
        f->guess[j][0]=now[j];
        f->guess[j][1]=orb_clip(now[j]+change);
        f->guess[j][2]=orb_clip(now[j]+ar);
        int best=0;
        for(int c=1;c<3;c++) if(f->err[j][c]<.9f*f->err[j][0] && f->err[j][c]<f->err[j][best]) best=c;
        if(!f->ready || f->seen<16) best=0;
        f->pick[j]=(uint8_t)best;
#if ORB_FC_MIX
        // Weights 1/err^2 over the models that beat hold by the margin.
        if(best) {
            float sw=0, sx=0;
            for(int c=1;c<3;c++) if(f->err[j][c]<.9f*f->err[j][0]) {
                float e=f->err[j][c]+1e-12f, wgt=1/(e*e);
                sw+=wgt; sx+=wgt*f->guess[j][c];
            }
            f->next[j]=orb_clip(sx/sw);
        } else f->next[j]=now[j];
#else
        f->next[j]=f->guess[j][best];
#endif
        f->prev[j]=now[j];
    }
    f->ready=1;
}
#endif
