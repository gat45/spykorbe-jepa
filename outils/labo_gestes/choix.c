/* C99, test hôte. Entrées contiguës, FP32. C contient uniquement +/-1.
   W[64][64], C[40][64], Q[2][31], m[32][2] (m[0] déjà essayé),
   cible[2], entendu[2]. Un indice dans [0,31], ou -1 si données invalides.
   La validation de l'autoécoute et le filtrage du bruit sont externes. */
#include <math.h>
int choisir(const float W[64][64], const float C[40][64], const float Q[2][31],
            const float m[32][2], const float cible[2], const float entendu[2], float sigma) {
    if(!isfinite(sigma) || sigma<0)return -1;
    float z[32][2],a=.001f,b=0,c=.001f,v[2]={0},u[2]={0};
    for(int k=0;k<32;k++){
        float x[64],h[64];
        for(int i=0;i<64;i++)
            x[i]=.55f*C[1][i]+.65f*(m[k][0]*C[6][i]+m[k][1]*C[7][i]);
        for(int i=0;i<64;i++){
            float s=.35f,t=0,count=0;
            for(int j=0;j<64;j++)s+=x[j]*W[i][j];
            for(int j=0;j<6;j++){t=t*.85f+s;if(t>=1){t-=1;count++;}}
            if(!isfinite(t))return -1;
            t=fminf(1,fmaxf(0,t));
            h[i]=fminf(1,fmaxf(0,(count+t-.5f)/6))-.25f;
        }
        z[k][0]=z[k][1]=0;
        for(int i=0;i<31;i++){
            float s=0;
            for(int j=0;j<64;j++)s+=h[j]*W[i+33][j];
            z[k][0]+=s*Q[0][i]; z[k][1]+=s*Q[1][i];
        }
        float p=m[k][0]-m[0][0],q=m[k][1]-m[0][1];
        a+=p*p;b+=p*q;c+=q*q;
        for(int j=0;j<2;j++){u[j]+=p*(z[k][j]-z[0][j]);v[j]+=q*(z[k][j]-z[0][j]);}
    }
    float det=a*c-b*b;
    if(!(det>0))return -1;
    float best=INFINITY;int index=0;
    for(int k=0;k<32;k++){
        float p=m[k][0]-m[0][0],q=m[k][1]-m[0][1],norme=0,loss=.5f*(p*p+q*q);
        for(int j=0;j<2;j++){
            float de=(p*(c*u[j]-b*v[j])+q*(a*v[j]-b*u[j]))/det;
            norme+=de*de;
            float e=entendu[j]-cible[j]+de;
            loss+=e*e;
        }
        loss+=4*sigma*sqrtf(norme);
        if(!isfinite(loss))return -1;
        if(loss<best){best=loss;index=k;}
    }
    return index;
}
