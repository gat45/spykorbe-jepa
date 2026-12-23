#pragma once
#include "shell.h"
#ifndef ORB_G   /* s3_175.py 20/12 q: the grid's geometry (muse_pixel.c sets it), identity at 192 */
#define ORB_G 192
#define ORB_K 1.f
#define ORB_R(r) (r)
#define ORB_CX 96
#define ORB_CY 94
#define ORB_FR 69
#define ORB_FD 139
#endif
// Perspective camera and two-sided translucent shell, matching adaptive-canvas.
typedef struct { float x,y,z; } OrbPoint;
static OrbPoint project(float x,float y,float z,float co,float si) {
    float a=x*co-z*si,b=x*si+z*co;
    float v=.94f*y-.34117f*b,d=.34117f*y+.94f*b;
    float s=82.f*ORB_K/(1+d/3.8f);
    return (OrbPoint){ORB_CX+s*a,ORB_CY+s*v,d};
}
/* s3_18.py visuals: set by muse_pixel_render each frame. A silent cortex still stays still. */
static float orb_speed, orb_spin2, orb_spin3, orb_voice, orb_wave[4];
static int orb_inward;
static OrbPoint project_tilt(float x,float y,float z,float co,float si,float ct,float st) {
    return project(x,y*ct-z*st,y*st+z*ct,co,si);
}
static uint32_t orb_px_n;   /* s3_18.py: grid pixels blended, for the cost log */
static inline void light_at(int x,int y,uint16_t c,unsigned alpha) {
    if((unsigned)x>=ORB_G || (unsigned)y>=ORB_G || !alpha) return;   /* s3_18.py: all rows (home layout, no meter) */
    orb_px_n++;
    uint16_t *p=&grid[y*ORB_G+x],old=*p;
    unsigned r=(old>>11)+(((c>>11)*alpha)>>8);
    unsigned g=((old>>5)&63)+((((c>>5)&63)*alpha)>>8);
    unsigned b=(old&31)+(((c&31)*alpha)>>8);
    *p=((r>31?31:r)<<11)|((g>63?63:g)<<5)|(b>31?31:b);
}
static void glow(int x,int y,int r,uint16_t c,unsigned a);
static void shine(int x,int y,int r,uint16_t c,unsigned a) {
    if(r>=1 && r<=12) { glow(x,y,r,c,a); return; }   /* s3_18.py 19/12: tables, no division per pixel */
    r=ORB_R(r);   /* s3_175.py: sizes in 192 units */
    int rr=r*r;
    for(int j=-r;j<=r;j++) for(int i=-r;i<=r;i++) {
        int d=rr-i*i-j*j;
        if(d>0) light_at(x+i,y+j,c,(a*d*d)/(rr*rr));
    }
}
static void ray(OrbPoint a,OrbPoint b,uint16_t c,int brightness) {
    float dx=b.x-a.x,dy=b.y-a.y;
    int horizontal=fabsf(dx)>fabsf(dy);
    int n=(int)fabsf(horizontal?dx:dy)+1;
    dx/=n;dy/=n;
    for(int i=0;i<n;i++,a.x+=dx,a.y+=dy) {
        int x=(int)a.x,y=(int)a.y;
        int k=(int)(brightness*(horizontal?a.y-y:a.x-x));
        light_at(x,y,c,brightness-k);
        light_at(x+!horizontal,y+horizontal,c,k);
    }
}
static float face_r[11], face_s[11];   /* s3_18.py 19/12 e: the faces' rates on the predicted path, and surprise */
static int64_t face_t; static float face_a=1;   /* 19/12 k: per-frame smoothing of the measured path */
static float face_m;   /* 19/12 r: mean sqrt rate of the faces */
static void facet(const OrbPoint *v,int f,int front) {
    const unsigned char *p=polygons[f]+1;
    int count=p[-1],lo=ORB_G,hi=0;
    float area=0;
    for(int j=0;j<count;j++) {
        OrbPoint a=v[p[j]],b=v[p[(j+1)%count]];
        area+=a.x*b.y-a.y*b.x;
        if(a.y<lo) lo=(int)a.y;
        if(a.y>hi) hi=(int)a.y+1;
    }
    if((area<0)!=front) return;
    uint16_t c=rgb565(orb_rgb[f],1);
    float strength=sqrtf(face_r[f]);
    for(int y=lo;y<=hi;y++) {
        float l=ORB_G,r=0;
        for(int j=0;j<count;j++) {
            OrbPoint a=v[p[j]],b=v[p[(j+1)%count]];
            if((a.y>y)==(b.y>y)) continue;
            float x=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);
            if(x<l) l=x;
            if(x>r) r=x;
        }
        for(int x=(int)l+1;x<=r;x++) light_at(x,y,c,front?34+36*strength:17);
    }
    for(int j=0;j<count;j++)
        ray(v[p[j]],v[p[(j+1)%count]],c,front?184+100*strength+(int)(50*face_s[f]):66+(int)(30*face_s[f]));
}

/* Faces du solide fixe (shell.h, 11 faces d'aire egale 0.7789) : facet() les redessine telles
   quelles ; le SNN module seulement leur lumiere (remplissage + aretes). Le gouverneur garde la
   cadence de dessin et le plafond de cellules actives selon la surprise. */
static int64_t sf_rest_us=100000, sf_cost_us;   /* gouverneur */
static uint32_t orb_sec_us[9];   /* draw cost per part, us per 10 s */
static void sf_governor(void){
    static float se=0;
    float s=0; for(int f=0;f<11;f++) s+=face_s[f];
    se+=.05f*(s/11.f-se);
    unsigned want = se>.20f ? 100 : se>.06f ? 50 : 25;
    if(sf_cost_us>20000 && want>25) want/=2;   /* trop cher : on reduit */
    unsigned act = want < orb_gov_cells ? want : orb_gov_cells;
    if(act!=orb_active) orb_active=act;
    sf_rest_us = want==100 ? 1000000/12 : want==50 ? 1000000/10 : 1000000/5;   /* 23/12: repos 5 i/s (etait 8) : libere le coeur UI (swdraw+lvgl+lcd) */
}
static void ring(int r,uint16_t c,unsigned a) {   /* s3_18.py: one-pixel circle around the centre */
    r=ORB_R(r);
    if(r<2 || !a) return;
    int bound=(int)(r*.70710678f)+1;
    for(int y=0;y<=bound;y++) {
        int x=(int)roundf(sqrtf((float)(r*r-y*y)));
        light_at(ORB_CX+x,ORB_CY+y,c,a); light_at(ORB_CX-x,ORB_CY+y,c,a); light_at(ORB_CX+x,ORB_CY-y,c,a); light_at(ORB_CX-x,ORB_CY-y,c,a);
        light_at(ORB_CX+y,ORB_CY+x,c,a); light_at(ORB_CX-y,ORB_CY+x,c,a); light_at(ORB_CX+y,ORB_CY-x,c,a); light_at(ORB_CX-y,ORB_CY-x,c,a);
    }
}
/* s3_18.py 19/12: crisp centres. The scene lists each particle's centre (core_add); the bilinear
   scaler stamps them at screen resolution after the enlargement (core_row). Two lists: the scaler
   reads the one published last. Without the smooth scaler (lean), core_add draws into the grid. */
typedef struct { int16_t x, y; uint16_t c; uint8_t a, r; } OrbCore;
enum { CORE_MAX=1536, CORE_BANDS=64 };
static ORB_RAM OrbCore core_tmp[CORE_MAX], core_buf[3][CORE_MAX];   /* one list per frame grid */
static uint16_t core_band[3][CORE_BANDS+1];
static unsigned core_tmp_n, core_drop, core_sum, orb_px_cloud;
static volatile int core_front=-1;   /* the list of the frame on screen (-1: none) */
static TaskHandle_t orb_rtask;   /* s3_18.py 19/12: the render task (muse_pixel.c) */
static volatile int orb_gd=1;        /* the frame grid being drawn (muse_pixel.c) */
static int core_on;
static void core_add(float gx,float gy,uint16_t c,unsigned a,int r) {
    if(!a) return;
    if(!core_on) { light_at((int)gx,(int)gy,c,a); return; }
    if(core_tmp_n>=CORE_MAX) { core_drop++; return; }
    int px=mapped_px>0 ? mapped_px : 352;
    int x=(int)(gx*px*(1.f/ORB_G)+.5f), y=(int)(gy*px*(1.f/ORB_G)+.5f);
    if(x<-2 || y<-2 || x>=px+2 || y>=px+2) return;
    if(r<0) r=0;
    if(r>2) r=2;
    core_tmp[core_tmp_n++]=(OrbCore){(int16_t)x,(int16_t)y,c,(uint8_t)(a>255 ? 255 : a),(uint8_t)r};
}
static void core_publish(int b) {   /* counting sort by 8-row band of the top row, into frame b's list */
    static unsigned cnt[CORE_BANDS], pos[CORE_BANDS];
    uint16_t *band=core_band[b];
    memset(cnt,0,sizeof cnt);
    for(unsigned i=0;i<core_tmp_n;i++) { int top=core_tmp[i].y-core_tmp[i].r, k=top<0 ? 0 : top>>3; cnt[k<CORE_BANDS ? k : CORE_BANDS-1]++; }
    band[0]=0;
    for(int k=0;k<CORE_BANDS;k++) { band[k+1]=band[k]+cnt[k]; pos[k]=band[k]; }
    for(unsigned i=0;i<core_tmp_n;i++) {
        int top=core_tmp[i].y-core_tmp[i].r, k=top<0 ? 0 : top>>3;
        if(k>=CORE_BANDS) k=CORE_BANDS-1;
        core_buf[b][pos[k]++]=core_tmp[i];
    }
    core_sum+=core_tmp_n;
    core_tmp_n=0;
}
static const uint8_t core_k[3][5][5]={   /* a small disc with soft edges: one pixel, 3x3, 5x5 */
    {{0,0,0,0,0},{0,0,0,0,0},{0,0,255,0,0},{0,0,0,0,0},{0,0,0,0,0}},
    {{0,0,0,0,0},{0,60,150,60,0},{0,150,255,150,0},{0,60,150,60,0},{0,0,0,0,0}},
    {{0,40,90,40,0},{40,170,230,170,40},{90,230,255,230,90},{40,170,230,170,40},{0,40,90,40,0}}};
static IRAM_ATTR void core_row(uint16_t *dst,int y,int x0,int x1,int f) {   /* additive, saturating, one screen row */
    const OrbCore *cb=core_buf[f];
    const uint16_t *band=core_band[f];
    for(int bb=(y>>3)-1;bb<=(y>>3);bb++) {
        if(bb<0 || bb>=CORE_BANDS) continue;
        for(unsigned i=band[bb];i<band[bb+1];i++) {
            const OrbCore *q=&cb[i];
            int r=q->r, dy=y-q->y;
            if(dy<-r || dy>r) continue;
            const uint8_t *k=core_k[r][dy+2];
            unsigned cr=q->c>>11, cg=(q->c>>5)&63, cl=q->c&31;
            for(int dx=-r;dx<=r;dx++) {
                int x=q->x+dx;
                if(x<x0 || x>x1) continue;
                unsigned w=k[dx+2]*q->a;
                if(!w) continue;
                uint16_t *p=&dst[x-x0], o=*p;
                unsigned rr=(o>>11)+((cr*w)>>16), gg=((o>>5)&63)+((cg*w)>>16), bl=(o&31)+((cl*w)>>16);
                *p=(uint16_t)(((rr>31 ? 31 : rr)<<11)|((gg>63 ? 63 : gg)<<5)|(bl>31 ? 31 : bl));
            }
        }
    }
}
/* orb_sec_us: 0 scene,1 cloud,2 links,3 anchors,4 pulse,5 bursts,6 cloud maths,7 faces facet,8 gouverneur faces */
static uint8_t glow_w[15][29*29];   /* s3_175.py: radius 1..14 */   /* weight 255*(d/rr)^2 for radius 1..12, internal RAM */
static void glow(int x,int y,int r,uint16_t c,unsigned a) {   /* shine() without a division per pixel */
    r=ORB_R(r);
    if(r<1) r=1;
    if(r>14) r=14;
    uint8_t *w=glow_w[r];
    if(!w[r*(2*r+1)+r]) {
        int rr=r*r;
        for(int j=-r;j<=r;j++) for(int i=-r;i<=r;i++) { int d=rr-i*i-j*j; w[(j+r)*(2*r+1)+i+r]=d>0?(uint8_t)(255*d*d/(rr*rr)):0; }
    }
    if(x+r<0 || y+r<0 || x-r>=ORB_G || y-r>=ORB_G) return;
    for(int j=-r;j<=r;j++) { const uint8_t *row=w+(j+r)*(2*r+1)+r; for(int i=-r;i<=r;i++) if(row[i]) light_at(x+i,y+j,c,a*row[i]>>8); }
}
static inline uint32_t orb_hash(uint32_t h) { h*=2654435761u; h^=h>>15; h*=2246822519u; h^=h>>13; return h; }
static unsigned orb_wave_id[4], orb_wave_next=1;
static void orb_burst(const uint16_t *color) {
    /* 72 particles per wave, each on its own 3D direction and speed: a cloud that spreads from the
       core and grazes the screen's edges (radius up to ~100 of 96), fading as it goes. */
    for(int k=0;k<4;k++) if(orb_wave[k]>0) {
        if(!orb_wave_id[k]) orb_wave_id[k]=orb_wave_next++;
        float w=orb_wave[k]/96.f, fade=1-w*w*.85f;
        for(int i=0;i<72;i++) {
            uint32_t h=orb_hash(orb_wave_id[k]*131u+i);
            float z=((h&1023)/511.5f-1), an=((h>>10)&1023)*.0061359f, sq=sqrtf(fmaxf(0,1-z*z));
            float sp=.55f+.5f*((h>>20)&255)/255.f, r=orb_wave[k]*sp*1.04f;
            float s=3.8f/(3.8f+z*.8f);
            int x=ORB_CX+(int)(ORB_K*cosf(an)*sq*r*s), y=ORB_CY+(int)(ORB_K*sinf(an)*sq*r*s);
            unsigned a=(unsigned)(230*fade*(.55f+.45f*s));
            uint16_t c=color[(h>>28)%11];
            glow(x,y,1+(int)(1.6f*s),c,a/2);
            core_add((float)x,(float)y,0xffff,a*3/4,s>1.05f ? 1 : 0);
        }
    } else orb_wave_id[k]=0;
}
static void orb_corona(int r,uint16_t c,unsigned a) {   /* the voice: twinkling sparkles around the rim */
    for(int i=0;i<56;i++) {
        uint32_t h=orb_hash(i*977u+(uint32_t)(orb_voice*40));
        float an=i*.1121997f+orb_spin2*.5f, rr=r+(int)(h&15)-7;
        int x=ORB_CX+(int)(ORB_K*cosf(an)*rr), y=ORB_CY+(int)(ORB_K*sinf(an)*rr);
        glow(x,y,2,c,a/2);
        core_add((float)x,(float)y,0xffff,a/2,0);
    }
}
static float shell_R[9]={1,0,0,0,1,0,0,0,1}, shell_ax[3]={0,1,0}, shell_n[11][3];
static int64_t shell_t, shell_seen;
static ORB_RAM uint8_t shell_glow[200];
static void shell_turn(void) {
    static int ready, frames;
    if(!ready) {   /* face normals: centroid directions of the rest shell */
        for(int f=0;f<11;f++) {
            float c[3]={0}, l=0; int m=polygons[f][0];
            for(int j=1;j<=m;j++) for(int k=0;k<3;k++) c[k]+=vertices[polygons[f][j]][k];
            for(int k=0;k<3;k++) l+=c[k]*c[k];
            l=sqrtf(l);
            for(int k=0;k<3;k++) shell_n[f][k]=c[k]/l;
        }
        ready=1;
    }
    int64_t now=esp_timer_get_time();
    float dt=shell_t ? (now-shell_t)*1e-6f : 0; shell_t=now;
    if(dt>.2f) dt=.2f;
    float mean=0, A[3]={0}, l=0;
    for(int f=0;f<11;f++) mean+=face_r[f]/11;
    for(int f=0;f<11;f++) { float wf=face_r[f]-mean+.15f*face_s[f]; for(int k=0;k<3;k++) A[k]+=wf*shell_n[f][k]; }
    for(int k=0;k<3;k++) l+=A[k]*A[k];
    l=sqrtf(l);
    if(l>1e-3f) {
        float d=0;
        for(int k=0;k<3;k++) d+=A[k]*shell_ax[k];
        float s=(d<0 ? -1 : 1)/l, g=fminf(1,dt*.8f), n=0;   /* keep the spin's sense, follow in ~1 s */
        for(int k=0;k<3;k++) { shell_ax[k]+=(A[k]*s-shell_ax[k])*g; n+=shell_ax[k]*shell_ax[k]; }
        n=sqrtf(n);
        if(n>1e-6f) for(int k=0;k<3;k++) shell_ax[k]/=n;
    }
    float th=dt*orb_speed, c=cosf(th), s=sinf(th), x=shell_ax[0], y=shell_ax[1], z=shell_ax[2], C=1-c;
    float D[9]={c+x*x*C, x*y*C-z*s, x*z*C+y*s,  y*x*C+z*s, c+y*y*C, y*z*C-x*s,  z*x*C-y*s, z*y*C+x*s, c+z*z*C};
    float N[9];
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) N[3*i+j]=D[3*i]*shell_R[j]+D[3*i+1]*shell_R[3+j]+D[3*i+2]*shell_R[6+j];
    memcpy(shell_R,N,sizeof N);
    if(++frames%64==0) {   /* re-orthonormalise the rows (Gram-Schmidt) */
        float *a=shell_R, *b=shell_R+3, *e=shell_R+6, q=0;
        for(int k=0;k<3;k++) q+=a[k]*a[k];
        q=sqrtf(q);
        for(int k=0;k<3;k++) a[k]/=q;
        q=0;
        for(int k=0;k<3;k++) q+=a[k]*b[k];
        for(int k=0;k<3;k++) b[k]-=q*a[k];
        q=0;
        for(int k=0;k<3;k++) q+=b[k]*b[k];
        q=sqrtf(q);
        for(int k=0;k<3;k++) b[k]/=q;
        e[0]=a[1]*b[2]-a[2]*b[1]; e[1]=a[2]*b[0]-a[0]*b[2]; e[2]=a[0]*b[1]-a[1]*b[0];
    }
}
static void shell_sparks(const uint16_t *color) {
    static int64_t last; int64_t now=esp_timer_get_time();
    float dt=last ? (now-last)*1e-6f : 0; last=now;
    unsigned fade=(unsigned)(256*expf(-dt/.12f));
    int fresh=view.t_us!=shell_seen; shell_seen=view.t_us;
    unsigned n=view.n<200 ? view.n : 200;
    for(unsigned i=0;i<n;i++) {
        unsigned g=fresh && view.active[i] ? 255 : shell_glow[i]*fade>>8;
        shell_glow[i]=(uint8_t)g;
        if(g<12) continue;
        int f=orb_face[i]; const int8_t *p=orb_pos+3*i;
        float u[3], m=0, w[3];
        for(int k=0;k<3;k++) { u[k]=shell_n[f][k]+.22f*p[k]/27.f; m+=u[k]*u[k]; }
        m=.62f*.84f/sqrtf(m);   /* on the face, just under the shell */
        for(int k=0;k<3;k++) w[k]=(shell_R[3*k]*u[0]+shell_R[3*k+1]*u[1]+shell_R[3*k+2]*u[2])*m;
        OrbPoint q=project(w[0],w[1],w[2],1,0);
        if(q.z>=0) continue;   /* 19/12 l: only the neurons on the visible side */
        unsigned a=g;
        shine((int)q.x,(int)q.y,2+g/90,color[f],a);
        light_at((int)q.x,(int)q.y,0xffff,a*3/4);
    }
}
static void scene(float angle) {
    float co2=cosf(orb_spin2),si2=sinf(orb_spin2),co3=cosf(orb_spin3),si3=sinf(orb_spin3);
    float co=cosf(angle),si=sinf(angle),drift[11];
    uint32_t face_us=0;
    static ORB_RAM OrbPoint core[18],nodes[20],halo[200];
    unsigned activity[20]={0};
    uint16_t color[11];
    int dominant=0;
    for(int f=0;f<11;f++) {
        color[f]=rgb565(orb_rgb[f],1);
        {   /* s3_18.py 19/12 e: from the last real step toward the world model's prediction, in step time */
            float tau=view.dt_us ? (float)(esp_timer_get_time()-view.t_us)/view.dt_us : 0;
            tau=tau<0 ? 0 : tau>1 ? 1 : tau;
            float r=view.rates[f]+tau*(view.pred[f]-view.rates[f]);
            r=r<0 ? 0 : r;
            if(!f) {   /* 19/12 k: the shape jumped at each neuron step (5 Hz): follow it over ~0.15 s */
                int64_t nw=esp_timer_get_time();
                float d=face_t ? (nw-face_t)*1e-6f : 1;
                face_t=nw; face_a=d>=1 ? 1 : 1-expf(-d/.15f);
            }
            face_r[f]+=(r-face_r[f])*face_a; face_s[f]+=(view.surprise[f]-face_s[f])*face_a;
            /* 19/12 r: relative to the mean face (uniform activity used to swell the shell, not deform it), with
               the surprise, held in 0..0.20 (geo11.py: convex up to 0.20). 0.14*sqrt(rate) gave 0.02-0.04: invisible. */
            /* 19/12 w: owner's rule, the 11 faces stay perfect and equal: shell.h's equal-area 11-hedron (each face
               0.7789, checked), never moved. An isohedron always has an even face count (Grunbaum 1960): equal area
               is the best 11 faces can do. The SNN shows in each face's fill and edge light, not in its shape. */
            drift[f]=0; (void)face_m;
        }
        if(view.rates[f]>view.rates[dominant]) dominant=f;
    }
    shell_turn();   /* s3_18.py 19/12 g: axis from the faces' activity */
    // Intersect the three moving support planes at each exported vertex.
    for(int i=0;i<18;i++) {
        float v[3];
        for(int k=0;k<3;k++) {
            v[k]=vertices[i][k];
            for(int j=0;j<3;j++) v[k]+=inverse[i][j][k]*drift[planes[i][j]];
        }
        float w[3];
        for(int k=0;k<3;k++) w[k]=shell_R[3*k]*v[0]+shell_R[3*k+1]*v[1]+shell_R[3*k+2]*v[2];
        core[i]=project(.62f*w[0],.62f*w[1],.62f*w[2],1,0);   /* s3_18.py 19/12 g */
    }
    {   /* s3_18.py 19/12: the falloff disc, cached per colour, voice level and background, copied over the
           cleared grid (same blends as before: colour a, white a/10, a = d^2/420000 breathing with the voice) */
        static ORB_RAM uint16_t fall[ORB_FD*ORB_FD];
        static uint32_t key=~0u;
        unsigned vq=(unsigned)(orb_voice*8+.5f);
        uint32_t k=(uint32_t)color[dominant]^(vq<<16)^((uint32_t)bg<<20)^((uint32_t)bg>>12<<28);
        if(k!=key) {
            key=k;
            unsigned boost=256+vq*25;
            uint16_t c=color[dominant];
            for(int y=-ORB_FR;y<=ORB_FR;y++) for(int x=-ORB_FR;x<=ORB_FR;x++) {
                int d=ORB_FR*ORB_FR-x*x-y*y;
                uint16_t p=bg;
                if(d>0) {
                    unsigned a=(unsigned)(d*d)/753004u*boost/256, w=a/10;
                    unsigned r=(p>>11)+(((c>>11)*a)>>8), g=((p>>5)&63)+((((c>>5)&63)*a)>>8), b=(p&31)+(((c&31)*a)>>8);
                    r=r>31?31:r; g=g>63?63:g; b=b>31?31:b;
                    r+=(31*w)>>8; g+=(63*w)>>8; b+=(31*w)>>8;
                    p=(uint16_t)(((r>31?31:r)<<11)|((g>63?63:g)<<5)|(b>31?31:b));
                }
                fall[(y+ORB_FR)*ORB_FD+x+ORB_FR]=p;
            }
        }
        for(int y=0;y<ORB_FD;y++) memcpy(&grid[(ORB_CY-ORB_FR+y)*ORB_G+ORB_CX-ORB_FR],&fall[y*ORB_FD],ORB_FD*sizeof(uint16_t));
    }
    // At rest there may be no spikes. Membrane potential controls the halo
    // and the selected afferent, without inventing spike or growth events.
    for(unsigned i=0;i<view.n;i++) {
        const int8_t *p=orb_pos+3*i;
        halo[i]=project_tilt(p[0]/27.f,p[1]/27.f,p[2]/27.f,co2,si2,.97f,-.24f);   /* s3_18.py: counter-rotating cloud */
        activity[i%20]+=view.active[i];
    }
    for(unsigned i=0;i<view.n;i++) if((view.active[i] || view.charge[i]>96) && halo[i].z<0) {   /* s3_18.py 19/12 l: visible side */
        float strongest=0;
        int source=-1;
        for(int k=orb_offset[i];k<orb_offset[i+1];k++) {
            unsigned j=orb_source[k];
            if(j>=view.n) continue;
            float s=fabsf(orb_weight(800+k,3))*(view.active[j]?255:view.charge[j]);
            if(s>strongest) { strongest=s; source=j; }
        }
        if(source>=0) {
            ray(halo[source],halo[i],0xffff,14+(int)(strongest*.35f));
            ray(halo[source],halo[i],color[orb_face[source]],19);
        }
    }
    for(unsigned i=0;i<view.n;i++) {
        if(halo[i].z>=0) continue;   /* s3_18.py 19/12 l: only the visible neurons */
        int x=(int)halo[i].x,y=(int)halo[i].y,on=view.active[i];
        uint16_t c=color[orb_face[i]];
        unsigned power=on?255:view.charge[i];
        shine(x,y,3+power/80,c,46+power/3);   /* s3_18.py 19/12: was 5+power/56 (~30k pixels a frame) */
        shine(x,y,2+power/128,c,189+power/3);
        core_add(halo[i].x,halo[i].y,0xffff,48+power*3/4,on ? 1 : 0);   /* s3_18.py 19/12: crisp */
    }
    { int64_t t0=esp_timer_get_time(); sf_governor(); orb_sec_us[8]+=(uint32_t)(esp_timer_get_time()-t0); }
    { int64_t t0=esp_timer_get_time(); for(int f=0;f<11;f++) facet(core,f,0); face_us=(uint32_t)(esp_timer_get_time()-t0); }
    for(int i=0;i<20;i++) nodes[i]=project_tilt(.62f*anchors[i][0],.62f*anchors[i][1],.62f*anchors[i][2],co3,si3,.88f,.47f);   /* s3_18.py: tilted, faster */
    for(int i=0;i<20;i++) {
        int best=-1;
        float weight=0;
        for(unsigned slot=i;slot<view.n;slot+=20) {
            for(int k=orb_offset[slot];k<orb_offset[slot+1];k++) {
                int j=orb_source[k];
                if((unsigned)j>=view.n || !view.active[j] || j%20==i) continue;
                float w=fabsf(orb_weight(800+k,3));
                if(w>weight) { weight=w; best=j; }
            }
        }
        if(best>=0) ray(nodes[best%20],nodes[i],color[orb_face[best]],59);
    }
    for(int i=0;i<20;i++) {
        int x=nodes[i].x,y=nodes[i].y;
        uint16_t c=color[orb_face[i]];
        shine(x,y,activity[i]?6:3,c,activity[i]?97:39);
        shine(x,y,2,c,230);
        light_at(x,y,0xffff,activity[i]?186:68);
    }
    { int64_t t0=esp_timer_get_time(); for(int f=0;f<11;f++) facet(core,f,1); face_us+=(uint32_t)(esp_timer_get_time()-t0);
      orb_sec_us[7]+=face_us; sf_cost_us+=((int64_t)face_us-sf_cost_us)/8; }
    shell_sparks(color);   /* s3_18.py 19/12 g */
    /* s3_18.py: spike waves, brightest near the centre, fading as they reach the rim. */
    { int64_t tb=esp_timer_get_time(); orb_burst(color); orb_sec_us[5]+=(uint32_t)(esp_timer_get_time()-tb); }   /* s3_18.py 19/12: each spike wave is a particle cloud flying outward */
    /* s3_18.py: Muse's voice level as a halo at the rim (the other faces move a mouth). */
    if(orb_voice>.03f) {
        int r=74+(int)(16*orb_voice);
        unsigned a=(unsigned)(40+170*orb_voice);
        orb_corona(r,color[dominant],a);   /* s3_18.py 19/12: sparkles, not a ring */
    }
    if(0 && view.pulse) {   /* s3_18.py: the growth pulse is drawn as clusters (web_pulse) */
        int radius=92-6*view.pulse;
        int bound=(int)(radius*.70710678f);
        for(int y=-bound;y<=bound;y++) {
            int x=(int)roundf(sqrtf((float)(radius*radius-y*y)));
            for(int sign=-1;sign<=1;sign+=2) {
                shine(96+sign*x,94+y,4,color[dominant],55);
                light_at(96+sign*x,94+y,0xffff,162);
                shine(96+y,94+sign*x,4,color[dominant],55);
                light_at(96+y,94+sign*x,0xffff,162);
            }
        }
    }
}

/* s3_18.py: the GENESIS page's elements (tagman45.github.io/Orbe) added on top of the Orbe's own scene. */
static float orb_t, orb_pulse_t0=-1, orb_pulse_k;
static const uint32_t web_rgb[20]={0x00e8ff,0x0060ff,0xffd000,0xff8800,0xff4040,0x00ffa0,0x00e8ff,0x80ff00,0xffd000,0xff8800,
                                   0xff4040,0x00ffa0,0x0060ff,0xd000ff,0xff00a0,0x00e8ff,0x0060ff,0x8000ff,0xffd000,0x00ff9d};
static const uint8_t web_edges[][2]={{0,1},{0,2},{0,13},{1,0},{1,2},{1,12},{2,0},{2,3},{2,4},{2,5},{2,8},{2,9},{2,10},{2,11},{2,12},{2,14},{2,17},{2,18},{2,19},{3,2},{3,5},{4,2},{4,8},{5,2},{5,3},{5,6},{5,7},{5,12},{6,8},{7,5},{8,4},{8,6},{9,11},{10,12},{11,9},{12,0},{12,1},{12,5},{12,10},{12,13},{12,14},{13,0},{13,1},{14,2},{15,16},{16,15},{17,2},{18,19},{19,18}};
static const float web_alpha[20]={.1f,.1f,.5f,.5f,.1f,.5f,.1f,.1f,.1f,.1f,.5f,.1f,.5f,.1f,.1f,.01f,.01f,.1f,.01f,.01f};
enum { WEB_N=420 };
static ORB_RAM float web_p[WEB_N][3];
static ORB_RAM uint8_t web_k[WEB_N];
static ORB_RAM float web_c[WEB_N][4], web_size[WEB_N];   /* cos, sin of the phase and of 6y; size */
static float web_anchor[20][3], web_act[20];
static int web_ready;
typedef struct { float x,y,z,s; } WebPoint;
static WebPoint web_proj(const float p[3],float m,float co,float si,float ct,float st,float R) {
    float x=p[0]*m,y=p[1]*m,z=p[2]*m;
    float u=x*co-z*si,v=x*si+z*co,yy=y*ct-v*st,zz=y*st+v*ct,s=3.8f/(3.8f+zz);
    return (WebPoint){ORB_CX+ORB_K*u*R*s,ORB_CY+ORB_K*yy*R*s,zz,s};
}
static void web_init(void) {
    const float phi=1.6180340f;
    const float ico[12][3]={{0,1,phi},{0,-1,phi},{0,1,-phi},{0,-1,-phi},{1,phi,0},{-1,phi,0},{1,-phi,0},{-1,-phi,0},
                            {phi,0,1},{phi,0,-1},{-phi,0,1},{-phi,0,-1}};
    for(int i=0;i<12;i++) for(int k=0;k<3;k++) web_anchor[i][k]=ico[i][k];
    int a=12;
    for(int x=-1;x<=1;x+=2) for(int y=-1;y<=1;y+=2) for(int z=-1;z<=1;z+=2) { web_anchor[a][0]=x; web_anchor[a][1]=y; web_anchor[a][2]=z; a++; }
    for(int i=0;i<20;i++) {
        float h=sqrtf(web_anchor[i][0]*web_anchor[i][0]+web_anchor[i][1]*web_anchor[i][1]+web_anchor[i][2]*web_anchor[i][2]);
        for(int k=0;k<3;k++) web_anchor[i][k]/=h;
    }
    for(int i=0;i<WEB_N;i++) {
        float y=1-2*(i+.5f)/WEB_N,an=i*2.399963f,r=sqrtf(1-y*y);
        web_p[i][0]=r*cosf(an); web_p[i][1]=y; web_p[i][2]=r*sinf(an);
        float best=-2; int k=0;
        for(int j=0;j<20;j++) {
            float d=web_anchor[j][0]*web_p[i][0]+web_anchor[j][1]*web_p[i][1]+web_anchor[j][2]*web_p[i][2];
            if(d>best) { best=d; k=j; }
        }
        web_k[i]=(uint8_t)k;
        float ph=i*3.71f;
        web_c[i][0]=cosf(ph); web_c[i][1]=sinf(ph); web_c[i][2]=cosf(web_p[i][1]*6); web_c[i][3]=sinf(web_p[i][1]*6);
        web_size[i]=.8f+.4f*(.5f+.5f*sinf(i*9.71f));
    }
    web_ready=1;
}
static inline float web_frac(float x) { return x-floorf(x); }
static void web_disc(int r,uint16_t c,unsigned peak) {   /* soft radial glow at the centre */
    r=ORB_R(r);
    int rr=r*r;
    for(int y=-r;y<=r;y++) for(int x=-r;x<=r;x++) {
        int d=rr-x*x-y*y;
        if(d>0) light_at(ORB_CX+x,ORB_CY+y,c,(unsigned)((unsigned long long)peak*d*d/((unsigned long long)rr*rr)));
    }
}
/* The growth pulse as a recruitment cloud (19/12, after the page's makeGrowthCloud/drawGrowth):
   somas with short dendrites fill a volume from the core, turn, twinkle and fade, in the Orbe's
   anchor colours. More dynamic than the page: faster turn, a flash at the core, sparks running out
   along the dendrites and a few synapses between neighbouring somas. An illustration of the
   growth, not a count or a synaptic map. */
typedef struct { float p[3], delay, size, phase; int16_t parent; uint8_t k; } WebGrow;
enum { GROW_MAX=64*8 };
static ORB_RAM WebGrow web_grow[GROW_MAX];
static unsigned web_grow_n, web_grow_seed=0x9e3779b9u;
static float web_rand(void) { web_grow_seed=web_grow_seed*1664525u+1013904223u; return web_grow_seed/4294967296.f; }
static void web_dir(float d[3]) { float z=2*web_rand()-1,a=6.2831853f*web_rand(),s=sqrtf(1-z*z); d[0]=s*cosf(a); d[1]=s*sinf(a); d[2]=z; }
static void web_grow_make(float strength) {
    web_grow_seed^=(uint32_t)(orb_t*1000)*2654435761u;
    unsigned add=orb_grow_add, somas=add ? (unsigned)(20+8*log2f(1+add)+.5f) : (unsigned)(24+40*strength);   /* the page's formula */
    orb_grow_add=0;
    if(somas<20) somas=20;
    if(somas>64) somas=64;
    web_grow_n=0;
    for(unsigned i=0;i<somas;i++) {
        float d[3]; web_dir(d);
        if(web_rand()<.6f) {   /* most somas grow where activity converges: the busiest anchors */
            int a=0; float best=-1;
            for(int j=0;j<20;j++) { float v=web_act[j]*(.6f+.4f*web_rand()); if(v>best){best=v;a=j;} }
            for(int k=0;k<3;k++) d[k]=web_anchor[a][k]+.45f*d[k];
            float m=sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
            for(int k=0;k<3;k++) d[k]/=m;
        }
        float rad=.24f+.72f*cbrtf(web_rand()), delay=.04f+.24f*web_rand();
        int best=0; float bd=-2;   /* the colour of the nearest anchor, as the cloud's particles */
        for(int j=0;j<20;j++) { float x=d[0]*web_anchor[j][0]+d[1]*web_anchor[j][1]+d[2]*web_anchor[j][2]; if(x>bd){bd=x;best=j;} }
        int root=web_grow_n;
        web_grow[web_grow_n++]=(WebGrow){{d[0]*rad,d[1]*rad,d[2]*rad},delay,1.55f+1.15f*web_rand(),6.2831853f*web_rand(),-1,(uint8_t)best};
        int br=4+(int)(web_rand()*4);
        for(int j=0;j<br && web_grow_n<GROW_MAX;j++) {
            float o[3]; web_dir(o); float len=.035f+.17f*web_rand();
            WebGrow *r=&web_grow[root];
            web_grow[web_grow_n++]=(WebGrow){{r->p[0]+len*o[0],r->p[1]+len*o[1],r->p[2]+len*o[2]},
                delay+.045f+.08f*web_rand(),.5f+.8f*web_rand(),6.2831853f*web_rand(),(int16_t)root,(uint8_t)best};
        }
    }
}
static void web_pulse(float R,float co,float si,float ct,float st) {
    if(orb_pulse_t0<0) return;
    float u=(orb_t-orb_pulse_t0)/3.3f;
    if(u>=1 || u<0) { orb_pulse_t0=-1; return; }
    float limit=R*1.22f;   /* 19/12: out to the screen edges */
    float turn=u*1.7f, cs=cosf(turn), sn=sinf(turn);
    float appear=fminf(1,u/.2f), fade=fminf(1,(1-u)/.26f), env=appear*fade*(.72f+.28f*orb_pulse_k);
    float sp=fminf(1,u/.6f), spread=.18f+.82f*(1-powf(1-sp,2.6f));
    if(u<.18f) {   /* the flash at the core the cloud comes out of */
        float f=1-u/.18f;
        shine(ORB_CX,ORB_CY,(int)(10+30*u/.18f),0xffff,(unsigned)(160*f));
    }
    static ORB_RAM float px[GROW_MAX], py[GROW_MAX], pa[GROW_MAX], pz[GROW_MAX];
    for(unsigned i=0;i<web_grow_n;i++) {
        WebGrow *g=&web_grow[i];
        float a=g->p[0], b=g->p[1], z=g->p[2];
        float xx=a*cs-z*sn, zz=a*sn+z*cs, yy=b*ct-zz*st*.3f;   /* turn, with the Orbe's tilt */
        float depth=1/(1+zz*.23f);
        float life=fmaxf(0,fminf(1,(u-g->delay)/.18f));
        float local=.72f+.28f*life, drift=.03f*sinf(u*13+g->phase), tw=.65f+.35f*sinf(u*22+g->phase);
        px[i]=ORB_CX+ORB_K*limit*depth*(xx*spread*local+drift);
        py[i]=ORB_CY+ORB_K*limit*depth*(yy*spread*local+drift*.7f);
        pz[i]=depth;
        pa[i]=env*life*(.65f+.35f*depth)*tw;
    }
    for(unsigned i=0;i<web_grow_n;i++) {   /* dendrites, with a spark running out to the tip */
        WebGrow *g=&web_grow[i];
        if(g->parent<0 || pa[i]<=0) continue;
        int r=g->parent;
        uint16_t c=rgb565(web_rgb[g->k],1);
        OrbPoint A={px[r],py[r],0}, B={px[i],py[i],0};
        ray(A,B,c,(int)(255*fminf(.5f,fminf(pa[i],pa[r])*.45f)));
        float f=web_frac(u*2.6f+g->phase*.16f);
        core_add(px[r]+(px[i]-px[r])*f,py[r]+(py[i]-py[r])*f,0xffff,(unsigned)(200*pa[i]),0);
    }
    unsigned prev=~0u;
    for(unsigned i=0;i<web_grow_n;i++) {   /* somas: halo + white core; dendrite tips: small dots */
        WebGrow *g=&web_grow[i];
        if(pa[i]<=0) { if(g->parent<0) prev=i; continue; }
        uint16_t c=rgb565(web_rgb[g->k],1);
        float sz=g->size*pz[i]*(.8f+.2f*spread)*1.4f;
        unsigned a=(unsigned)(255*fminf(1,pa[i]));
        if(g->parent<0) {
            shine((int)px[i],(int)py[i],(int)(sz*4.5f)+1,c,a*7/8);
            shine((int)px[i],(int)py[i],(int)sz,0xffff,a/2);
            core_add(px[i],py[i],0xffff,a,sz>1.6f ? 2 : 1);
            if(prev!=~0u && pa[prev]>0 && ((i*7)&3)==0) {   /* a few synapses between somas */
                OrbPoint A={px[prev],py[prev],0}, B={px[i],py[i],0};
                ray(A,B,c,(int)(110*fminf(pa[i],pa[prev])));
            }
            prev=i;
        } else {
            shine((int)px[i],(int)py[i],(int)(sz*2.7f)+1,c,a/4);
            core_add(px[i],py[i],c,a,0);
        }
    }
}
static void scene_web(float angle) {
    if(!web_ready) web_init();
    const float R=80;   /* fills the canvas inside Muse's blue ring (photo 19/12: 58 filled 60%) */
    uint16_t face_c[11];
    int dominant=0;
    for(int f=0;f<11;f++) { face_c[f]=rgb565(orb_rgb[f],1); if(view.rates[f]>view.rates[dominant]) dominant=f; }
    /* Activity of the 20 anchors: the neurons of each capacity (i%20), smoothed as on the page. */
    float target[20]={0}; unsigned cnt[20]={0}, fired=0;
    for(unsigned i=0;i<view.n;i++) { target[i%20]+=view.active[i]?1.f:view.charge[i]/400.f; cnt[i%20]++; fired+=view.active[i]!=0; }   /* 19/12: one pass */
    float energy=0;
    for(int k=0;k<20;k++) {
        float x=cnt[k]?target[k]/cnt[k]:0, tg=fminf(1,.08f+.9f*x);
        web_act[k]+=(tg-web_act[k])*.35f; energy+=web_act[k]/20;
    }
    float t=orb_t, co=cosf(orb_spin2), si=sinf(orb_spin2), tilt=.49f+.12f*sinf(t*.21f), ct=cosf(tilt), st=sinf(tilt);
    int64_t tq=esp_timer_get_time(), tn;
    scene(angle);   /* the Orbe as it was: neurons, synapses, capacities, faces, waves, voice */
    tn=esp_timer_get_time(); orb_sec_us[0]+=(uint32_t)(tn-tq); tq=tn;
    WebPoint P[20];
    uint16_t col[20];
    for(int i=0;i<20;i++) {
        col[i]=rgb565(web_rgb[i],1);
        P[i]=web_proj(web_anchor[i],1+web_act[i]*.1f*sinf(t*2+i),co,si,ct,st,R);
    }
    for(unsigned k=0;k<sizeof web_edges/sizeof *web_edges;k++) {   /* links, sparks travelling along them */
        int i=web_edges[k][0], j=web_edges[k][1];
        float v=web_act[i], wave=.5f+.5f*sinf(t*3+k*.7f);
        OrbPoint a={P[i].x,P[i].y,0}, b={P[j].x,P[j].y,0};
        ray(a,b,col[i],(int)(255*(.045f+v*.32f*wave)*(.6f+web_alpha[i])));
        if(v>.17f) {
            float f=web_frac(t*.35f+k*.137f), x=a.x+(b.x-a.x)*f, y=a.y+(b.y-a.y)*f;
            shine((int)x,(int)y,2+(int)(v*3),col[i],(unsigned)(200*v));
            core_add(x,y,0xffff,(unsigned)(180*v),1);
        }
    }
    for(int i=0;i<20;i++) {   /* spokes from the centre, inward while Muse listens */
        float a=web_act[i];
        OrbPoint c0={ORB_CX,ORB_CY,0}, p={P[i].x,P[i].y,0};
        ray(c0,p,col[i],(int)(255*(.03f+a*.18f)));
        if(a>.2f) {
            float f=web_frac(t*.4f+i*.13f);
            if(orb_inward) f=1-f;
            shine((int)(ORB_CX+(p.x-ORB_CX)*f),(int)(ORB_CY+(p.y-ORB_CY)*f),3,col[i],(unsigned)(200*a));
        }
    }
    tn=esp_timer_get_time(); orb_sec_us[2]+=(uint32_t)(tn-tq); tq=tn;
    {   /* the particle cloud (19/12): maths in one pass, then glows in row order (PSRAM cache) */
        static ORB_RAM float cx[WEB_N], cy[WEB_N], cz[WEB_N], cf[WEB_N];
        static uint16_t order[WEB_N];
        static int order_ready;
        if(!order_ready) { for(int n=0;n<WEB_N;n++) order[n]=(uint16_t)n; order_ready=1; }
        float s3=sinf(t*3), c3=cosf(t*3), s37=sinf(t*3.7f), c37=cosf(t*3.7f), s16=sinf(t*1.6f), c16=cosf(t*1.6f);
        for(int n=0;n<WEB_N;n++) {
            float a=web_act[web_k[n]];
            float wave=s3*web_c[n][0]+c3*web_c[n][1], breath=s16*web_c[n][2]+c16*web_c[n][3];
            WebPoint q=web_proj(web_p[n],fminf(1.08f,1+1.3f*(.025f+a*.12f)*wave+energy*.035f*breath),co,si,ct,st,R);
            float h=.5f+.5f*(s37*web_c[n][0]+c37*web_c[n][1]);
            h*=h;
            cx[n]=q.x; cy[n]=q.y; cz[n]=q.s; cf[n]=h*h;
        }
        for(int i=1;i<WEB_N;i++) {   /* nearly sorted from the last frame */
            uint16_t v=order[i];
            float y=cy[v];
            int j=i-1;
            while(j>=0 && cy[order[j]]>y) { order[j+1]=order[j]; j--; }
            order[j+1]=v;
        }
        int64_t tm=esp_timer_get_time(); orb_sec_us[6]+=(uint32_t)(tm-tq);
        uint32_t px0=orb_px_n;
        for(int i=0;i<WEB_N;i++) {
            int n=order[i], k=web_k[n];
            float a=web_act[k], f=cf[n], s=cz[n];
            float r=(1.15f+web_size[n]*.6f+a*1.1f+f*(.65f+a*2.4f))*s*.42f;
            int gr=(int)(r*2.3f+.5f);
            if(gr<1) gr=1;
            glow((int)cx[n],(int)cy[n],gr,col[k],(unsigned)(255*(.16f+a*.22f+f*.42f)*.8f));
            core_add(cx[n],cy[n],col[k],(unsigned)(255*(.42f+a*.35f+f*.23f)),s>1.05f || f>.5f ? 2 : s>.9f ? 1 : 0);
            if(f>.75f) core_add(cx[n],cy[n],0xffff,(unsigned)(200*f),s>1.05f ? 1 : 0);
        }
        orb_px_cloud+=orb_px_n-px0;
    }
    tn=esp_timer_get_time(); orb_sec_us[1]+=(uint32_t)(tn-tq); tq=tn;
    for(int i=0;i<20;i++) {   /* the anchors; hubs 2,5,12,13,19 glow wider */
        float a=web_act[i], f=.5f+.5f*sinf(t*3+i);
        float r=(3+a*4+f*2*a)*P[i].s*.42f;
        int hub=i==2||i==5||i==12||i==13||i==19;
        shine((int)P[i].x,(int)P[i].y,(int)(r*(hub?4.4f:3.2f))+2,col[i],(unsigned)(255*(.35f+a*.6f)*.55f));
        shine((int)P[i].x,(int)P[i].y,(int)r+1,col[i],230);
        core_add(P[i].x,P[i].y,0xffff,(unsigned)(255*(.3f+f*a*.65f)),hub ? 2 : 1);
    }
    tn=esp_timer_get_time(); orb_sec_us[3]+=(uint32_t)(tn-tq); tq=tn;
    if(view.pulse==8 && orb_pulse_t0<0) orb_grow_req=1;
    { static float last=-100, ema;   /* 19/12: a pulse when spikes burst, at most every 7 s (fired: counted above) */
      ema+=(fired-ema)*.05f;
      if(orb_pulse_t0<0 && t-last>7 && fired>ema*1.8f+3 && orb_boost()) last=t;   /* 19/12: real neurons (gov.h) */
      if(orb_pulse_t0>=0) last=t; }   /* 100 -> 200: log2(2) = 1 */
    if(orb_grow_req>0) { orb_pulse_k=fminf(1,orb_grow_req); orb_grow_req=0; orb_pulse_t0=t; web_grow_make(orb_pulse_k); }
    web_pulse(R,co,si,ct,st);
    orb_sec_us[4]+=(uint32_t)(esp_timer_get_time()-tq);
    core_publish(orb_gd);
}
