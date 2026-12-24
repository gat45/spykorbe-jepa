#include <stdio.h>
#include <stdlib.h>
#include "transformer_step.h"
#include "orbe_bpe.h"
#include "orbe_text.h"
#include "llm_poids.h"
#include "llm_conte.h"
#include "orbe_apprend.h"
extern float *tr_avant; extern void (*tr_sortie)(const float*,float*); extern int transformer_engram_on; void transformer_bind(const tr_poids_t*);
static const uint8_t*EB;static bool lg(unsigned i,int8_t*o){memcpy(o,EB+ENG_TABLE_OFF+i*96u,96);return 1;}static eng_reste_t ER;
static void*ent(uint8_t*b,const char*n){uint32_t k=*(uint32_t*)(b+12);for(uint32_t i=0;i<k;i++){uint8_t*e=b+16+32*i;if(!strcmp((char*)e,n))return b+*(uint32_t*)(e+16);}return 0;}
typedef struct{int n,ids[64];float h[64][96];}ph_t;static ph_t P[400],Q[40],T[300];static ap_poids_t A;static ap_pas_t S;static float d[1024];
static int lit(const char*f,ph_t*p,int max){FILE*g=fopen(f,"rb");char l[2000];int k=0;while(k<max&&fgets(l,2000,g)){l[strcspn(l,"\n")]=0;static int t[1500];size_t n=orbe_encode(l,strlen(l),t,1500);if(n==(size_t)-1||n<4)continue;if(n>63)n=63;p[k].n=n;transformer_reset();for(size_t i=0;i<n;i++){p[k].ids[i]=t[i];tr_avant=p[k].h[i];transformer_step(t[i]);}k++;}tr_avant=0;fclose(g);return k;}
static double phr(ph_t*p,const ap_reglage_t*r,ap_pas_t*s){double t=0;for(int i=0;i+1<p->n;i++)t+=ap_position(&A,s,r,p->h[i],ap_tri(p->ids,i),p->ids[i+1],d);return t;}
static double bits(ph_t*p,int a,int b){double t=0;int n=0;for(int i=a;i<b;i++){t+=phr(&p[i],0,0);n+=p[i].n-1;}return t/n/M_LN2;}
static float al(void){return rand()/(RAND_MAX+1.f);}static bool st(void){return 0;}
static void sor(const float*f,float*l){ap_sortie(&A,f,l);}static const float*app(unsigned i){return A.ou[i]<0?0:A.E[A.ou[i]];}
int main(int c,char**g){FILE*f=fopen(g[1],"rb");static uint8_t b[3000000];fread(b,1,sizeof b,f);transformer_bind(ent(b,"transformer"));EB=ent(b,"engram");memcpy(&ER,EB,16);memcpy(ER.gw,EB+ENG_SUITE_OFF,sizeof ER-16);eng_r=&ER;eng_ligne=lg;transformer_init();
 char z[300];sprintf(z,"%s/nous.txt",g[2]);int n=lit(z,P,400);sprintf(z,"%s/recits.txt",g[2]);int m=lit(z,Q,40),te=n/4;sprintf(z,"%s/recits_tr.txt",g[2]);int nt=lit(z,T,300);int rec=getenv("REC")?atoi(getenv("REC")):0;
 ap_reglage_t R={atof(g[3]),atof(g[4]),atof(g[5])};int pas=atoi(g[6]),rap=atoi(g[7]);ap_neuf(&A);
 if(c>8){/* parité avec le moteur, gradient par différences finies */
  transformer_reset();float mx=0;for(int i=0;i<20;i++){transformer_step(P[0].ids[i]);const float*l=transformer_logits();float s=0,M=l[0];for(int v=0;v<1024;v++)if(l[v]>M)M=l[v];for(int v=0;v<1024;v++)s+=expf(l[v]-M);float a=M-l[P[0].ids[i+1]]+logf(s),e=ap_position(&A,0,0,P[0].h[i],ap_tri(P[0].ids,i),P[0].ids[i+1],d);if(fabsf(a-e)>mx)mx=fabsf(a-e);}printf("parite ecart max %.1e\n",mx);
  for(int i=0;i<8*1024;i++)A.W[i]=.01f*((i*7919)%13-6);int i=9,t=ap_tri(P[0].ids,i),y=P[0].ids[i+1];ap_reglage_t e={1e-9,1e-9,1e-9};
  ap_position(&A,&S,&e,P[0].h[i],t,y,d);int o=A.ou[t];for(int k=0;k<4;k++){float*p[4]={&A.b[y],&A.U[13],&A.W[2*1024+y],&A.E[o][5]},s2[4]={S.b[y],S.U[13],S.W[2*1024+y],S.E[o][5]};float h=k==3?.02f:.01f,v=*p[k];*p[k]=v+h;double a=ap_position(&A,0,0,P[0].h[i],t,y,d);*p[k]=v-h;double q=ap_position(&A,0,0,P[0].h[i],t,y,d);*p[k]=v;printf("grad %d : analytique |%.5f| numerique %.5f\n",k,sqrtf(s2[k]),(a-q)/2/h);}return 0;}
 double a0=bits(P,0,te),r0=bits(Q,0,m),av[4]={0};int cn[4]={0};srand(1);
 for(int i=te;i<n;i++){int q=(i-te)*4/(n-te);av[q]+=phr(&P[i],0,0)/M_LN2;cn[q]+=P[i].n-1;for(int k=0;k<pas;k++)phr(&P[i],&R,&S);for(int k=0;k<rap&&i>te;k++)phr(&P[te+rand()%(i-te)],&R,&S);for(int k=0;k<rec;k++)phr(&T[rand()%nt],&R,&S);}
 printf("rec%d b%s lr%s E%s pas%d rappels%d | jamais vues %.2f -> %.2f | recits %.2f -> %.2f | apprises %.2f | avant lecon %.2f %.2f %.2f %.2f | lignes %u\n",rec,g[3],g[4],g[5],pas,rap,a0,bits(P,0,te),r0,bits(Q,0,m),bits(P,te,n),av[0]/cn[0],av[1]/cn[1],av[2]/cn[2],av[3]/cn[3],A.lignes);
 if(getenv("DIT")){tr_sortie=sor;eng_appris=app;const char*D[]={"En 1985,","La musique","Toi, tu","Le Bleu","Moi, je"};for(int i=0;i<10;i++){srand(i+3);char o[340];int j;bool k=conte(D[i%5],al,st,o,sizeof o,&j);printf("   %s\n",k?o:"(rien)");}}}
