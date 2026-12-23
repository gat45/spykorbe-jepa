#include "skyorbe_match.h"
#include <string.h>
/* Experimental speaker-dependent time-normalized spectral template.
 * No phoneme recognition, no speaker authentication. */
void sky_features(int8_t dst[SKY_BANDS],const int8_t src[40]){
    int v[SKY_BANDS],sum=0;for(unsigned i=0;i<SKY_BANDS;i++){v[i]=((int)src[2*i]+src[2*i+1])/2;sum+=v[i];}
    int mean=sum/SKY_BANDS;
    for(unsigned i=0;i<SKY_BANDS;i++){int x=v[i]-mean;dst[i]=(int8_t)(x>127?127:x<-128?-128:x);}
}
bool sky_make(sky_template_t *out,const int8_t (*frames)[SKY_BANDS],size_t n){
    if(!out||!frames||n<SKY_FRAMES_MIN||n>SKY_FRAMES_MAX)return false;
    out->length=(uint16_t)n;
    for(size_t t=0;t<SKY_STEPS;t++){
        size_t start=t*n/SKY_STEPS,end=(t+1)*n/SKY_STEPS;
        for(size_t b=0;b<SKY_BANDS;b++){
            int sum=0;for(size_t f=start;f<end;f++)sum+=frames[f][b];
            out->f[t][b]=(int8_t)(sum/(int)(end-start));
        }
    }
    return true;
}
unsigned sky_distance(const sky_template_t *a,const sky_template_t *b){
    unsigned sum=0;for(unsigned i=0;i<SKY_STEPS;i++)for(unsigned j=0;j<SKY_BANDS;j++){int d=(int)a->f[i][j]-b->f[i][j];sum+=(unsigned)(d<0?-d:d);}
    return (sum+SKY_STEPS*SKY_BANDS/2)/(SKY_STEPS*SKY_BANDS);
}
static bool duration(const sky_template_t *a,const sky_template_t *b){
    return a->length>=SKY_FRAMES_MIN&&a->length<=SKY_FRAMES_MAX&&b->length>=SKY_FRAMES_MIN&&b->length<=SKY_FRAMES_MAX&&
           100u*a->length>=65u*b->length&&100u*a->length<=150u*b->length;
}
static bool has_shape(const sky_template_t *t){
    unsigned s=0;for(unsigned i=0;i<SKY_STEPS;i++)for(unsigned j=0;j<SKY_BANDS;j++){int x=t->f[i][j];s+=(unsigned)(x<0?-x:x);}
    return s>=3u*SKY_STEPS*SKY_BANDS;
}
bool sky_add(sky_bank_t *b,const sky_template_t *t){
    if(!b||!t||b->count>=SKY_TEMPLATES||t->length<SKY_FRAMES_MIN||t->length>SKY_FRAMES_MAX||!has_shape(t))return false;
    /* Enrollment consistency cutoff is provisional and intentionally conservative. */
    for(unsigned i=0;i<b->count;i++)if(!duration(t,&b->sample[i])||sky_distance(t,&b->sample[i])>18)return false;
    b->sample[b->count++]=*t;return true;
}
bool sky_match(const sky_bank_t *b,const sky_template_t *t,unsigned threshold){
    if(!b||!t||b->count!=SKY_TEMPLATES||!has_shape(t))return false;
    unsigned hits=0;for(unsigned i=0;i<SKY_TEMPLATES;i++)if(duration(t,&b->sample[i])&&sky_distance(t,&b->sample[i])<=threshold)hits++;
    return hits>=2;
}
