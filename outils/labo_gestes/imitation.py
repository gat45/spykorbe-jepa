"""Simulation de coordonnées acoustiques, sans son ni données de microphones."""
import os
os.environ['OPENBLAS_NUM_THREADS']='1'
import numpy as np
# UNSW, colonne F1/F2 finale, patte, pie, pot, pu, poux.
names=['A','I','O','U','OU']
hz=np.array([[756,1391],[277,2321],[450,853],[300,1863],[279,811]])
center=np.array([550,1550]); span=np.array([350,950])
goal=(hz-center)/span
def monde(m):
    # Relation inconnue de l'apprenant, hypothétique, sans modèle anatomique.
    p,q=m.T
    return np.column_stack([p+.1*q*q,q-.12*p*q])
D=64
C=np.random.default_rng(42).choice([-1.,1.],(40,D)) # code fixe commun
def encode(mode,z):
    return .55*C[mode]+(.65*z@C[4+2*mode:6+2*mode] if mode<2 else .8*C[8+z])
def spike(X,W):
    b=.35+X@W.T; v=np.zeros_like(b); h=np.zeros_like(b)
    for _ in range(6):
        v=.85*v+b; s=v>=1; v-=s; h+=s
    return h/6-.25,1/(1+5*(b-.48)**2)
def train(seed,jepa=True,detail=False):
    rng=np.random.default_rng(seed)
    W=rng.uniform(-.055,.055,(D,D)); T=W.copy()
    def pred(X):return spike(X,W)[0]@W.T
    def learn(X,k,target,lr):
        h,d=spike(X,W); Y=h@W.T; e=np.zeros_like(Y); sl=slice(k,k+target.shape[1])
        e[:,sl]=np.clip(target-Y[:,sl],-1,1)
        W[:]+=(lr/len(X))*(e.T@h+((e@W)*d).T@X)
    ask=encode(2,np.arange(5)); alphabet=encode(3,np.arange(25))
    def assess():
        z=monde(pred(ask)[:,:2].clip(-1,1))
        mse=((z-goal)**2).sum(1).mean()
        ids=((z[:,None]-goal)**2).sum(2).argmin(1)
        return mse**.5,int(np.sum(ids==np.arange(5))),z
    start=assess()[0]
    for i in range(700):
        # Babillage. Le monde convertit le geste en observation. Pas de dérivée du monde.
        m=rng.uniform(-1,1,(12,2)); a=monde(m); hear=encode(0,a)
        target=spike(hear,T)[0][:,:31]
        learn(hear,0,m,.042)
        if jepa:learn(encode(1,m),33,target,.008)
        if i>=100:
            # La référence ne fournit aucun geste. On en essaie six autres.
            g=pred(encode(0,goal))[:,:2].clip(-1,1)
            for _ in range(6):
                trial=(g+.18*rng.uniform(-1,1,g.shape)).clip(-1,1)
                ok=((monde(trial)-goal)**2).sum(1)<((monde(g)-goal)**2).sum(1)
                g[ok]=trial[ok]
            learn(ask,0,g,.03)
            learn(encode(0,goal),2,.85*np.eye(5)-.15,.02)
        learn(alphabet,7,.675*np.eye(26)[1:]-.025,.06)
        T+=.01*(W-T)
    end,correct,z=assess()
    rec=(pred(encode(0,goal))[:,2:7].argmax(1)==np.arange(5)).sum()
    lm=(pred(alphabet)[:,7:33].argmax(1)==np.arange(1,26)).sum()
    if detail:
        np.save('W_demo.npy',W.astype('f'))
        print('Hz simulés',dict(zip(names,(center+span*z).round().astype(int).tolist())))
    # Gestes inédits, aucun ajustement sur ce lot. La moyenne est estimée sur un lot indépendant.
    probe=np.random.default_rng(744)
    def sample():
        m=probe.uniform(-1,1,(1024,2))
        return m,spike(encode(0,monde(m)),T)[0][:,:31]
    _,cal=sample(); m,z=sample()
    avg=cal.mean(0)
    forecast=pred(encode(1,m))[:,33:]
    def score(p): return 1-((z-p)**2).mean()/((z-avg)**2).mean()
    ev=np.linalg.eigvalsh(np.cov(z.T)).clip(0)
    # Planification par le JEPA. La cible est connue seulement pendant l'imitation.
    # Les essais candidats ne sont pas transmis au monde avant la décision.
    def planner(goals):
        initial=pred(encode(0,goals))[:,:2].clip(-1,1)
        candidates=(initial[:,None,:]+probe.normal(0,.15,(len(goals),32,2))).clip(-1,1)
        candidates[:,0,:]=initial
        est=pred(encode(1,candidates.reshape(-1,2)))[:,33:].reshape(len(goals),32,31)
        zgoal=spike(encode(0,goals),T)[0][:,:31]
        i=((est-zgoal[:,None,:])**2).sum(2).argmin(1)
        chosen=candidates[np.arange(len(i)),i]
        def err(act):return np.sqrt(((monde(act)-goals)**2).sum(1).mean())
        return err(initial),err(chosen)
    return start,end,correct,rec,lm,score(forecast),score(forecast[::-1]),ev.sum()**2/(ev@ev),*planner(monde(m[:256]))
if __name__=='__main__':
    for j in [True,False]:
        results=np.array([train(i,j,i==1 and j) for i in range(1,11)])
        np.savetxt('avec.csv' if j else 'sans.csv',results,delimiter=',',header='initial,final,cibles_sur_5,reconnaissance_sur_5,suivant_sur_25,gain_latent,gain_inverse,rang_participation,erreur_inverse_inedite,erreur_planification_inedite')
        print('JEPA',j,'moyennes',results.mean(0),'écart-type',results.std(0))
