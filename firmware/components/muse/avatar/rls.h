#pragma once
// Experimental shared covariance. All outputs have identical input vectors,
// observation masks and forgetting factors. Store the lower triangle once.
enum { ORB_D=38, ORB_TRI=ORB_D*(ORB_D+1)/2 };
static inline int orb_idx(int i,int j) {
    return i>=j ? i*(i+1)/2+j : j*(j+1)/2+i;
}
static inline void orb_reset_p(float *p) {
    memset(p,0,ORB_TRI*sizeof(float));
    for(int i=0;i<ORB_D;i++) p[orb_idx(i,i)]=10;
}
static inline float orb_mix8(const float *y,const float *mse,int best) {
    float sum=0,mass=0;
    for(int k=0;k<5;k++) {
        float a=(mse[best]+1e-8f)/(mse[k]+1e-8f);
        a*=a; a*=a; a*=a;
        sum+=a*y[k]; mass+=a;
    }
    return sum/mass;
}
static inline void orb_rls(float *p,float w[4][ORB_D],const float *x,
                           const float *u,const float *prev) {
    float px[ORB_D]={0},err[4],maxerr=0;
    for(int j=0;j<4;j++) {
        float e=u[j]-prev[j];
        for(int i=0;i<ORB_D;i++) e-=x[i]*w[j][i];
        if(!isfinite(e)) { orb_reset_p(p); return; }
        err[j]=fmaxf(-1,fminf(1,e));
        maxerr=fmaxf(maxerr,fabsf(e));
    }
    // A single forgetting factor keeps the covariance identical across outputs.
    float lambda=maxerr<.01f ? 1.f : .998f;
    float denom=lambda;
    for(int i=0;i<ORB_D;i++) {
        for(int j=0;j<ORB_D;j++) px[i]+=p[orb_idx(i,j)]*x[j];
        denom+=px[i]*x[i];
    }
    if(!isfinite(denom) || denom<lambda*.99f) { orb_reset_p(p); return; }
    float maxdiag=0;
    for(int i=0;i<ORB_D;i++) {
        float g=px[i]/denom;
        for(int k=0;k<=i;k++) {
            int ix=orb_idx(i,k);
            p[ix]=(p[ix]-g*px[k])/lambda;
        }
        // Diagonal loading limits loss of rank in single precision.
        p[orb_idx(i,i)]+=1.e-5f;
        float d=p[orb_idx(i,i)];
        if(!(d>0) || !isfinite(d)) { orb_reset_p(p); return; }
        maxdiag=fmaxf(maxdiag,d);
    }
    // Scalar rescaling preserves positive definiteness unlike element clipping.
    if(maxdiag>100) for(int i=0;i<ORB_TRI;i++) p[i]*=100.f/maxdiag;
    for(int j=0;j<4;j++) for(int i=0;i<ORB_D;i++) {
        float next=.999f*w[j][i]+err[j]*(px[i]/denom);
        w[j][i]=fminf(16,fmaxf(-16,next));
    }
}
