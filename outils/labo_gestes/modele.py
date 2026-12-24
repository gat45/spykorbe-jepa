"""Rejeu fidèle et variantes à 4096 poids. Aucune entrée audio brute."""
from imitation import *
from pathlib import Path
import sys
EXPS=['temoin','fin','phys','mixte','local','sanslatent']
# fin, mixte et local récupèrent une fraction du potentiel non émis.
def act(X,W,fin):
    if not fin:return spike(X,W)
    b=.35+X@W.T; v=np.zeros_like(b);h=np.zeros_like(b)
    for _ in range(6):
        v=.85*v+b; s=v>=1; v-=s; h+=s
    return ((h+v.clip(0,1)-.5)/6).clip(0,1)-.25,1/(1+5*(b-.48)**2)
def entrainer(seed,mode,save=True):
    rng=np.random.default_rng(seed)
    W=rng.uniform(-.055,.055,(D,D)); T=W.copy(); init=W.copy()
    rich=mode in ['fin','mixte','local','sanslatent']
    phys=mode in ['phys','mixte','local','sanslatent']
    l=29 if phys else 31
    tasks=['inverse','latent','physique','rappel','ecoute','alphabet']
    changes=np.zeros((6,D,D)); absolute=np.zeros_like(changes)
    def pred(X):return act(X,W,rich)[0]@W.T
    def learn(X,k,target,lr,task):
        h,d=act(X,W,rich); Y=h@W.T; e=np.zeros_like(Y); sl=slice(k,k+target.shape[1])
        e[:,sl]=np.clip(target-Y[:,sl],-1,1)
        dw=(lr/len(X))*(e.T@h+((e@W)*d).T@X)
        W[:]+=dw; changes[task]+=dw; absolute[task]+=np.abs(dw)
    ask=encode(2,np.arange(5)); alphabet=encode(3,np.arange(25))
    for i in range(700):
        m=rng.uniform(-1,1,(12,2)); a=monde(m); hear=encode(0,a)
        target=act(hear,T,rich)[0][:,:l]
        learn(hear,0,m,.042,0)
        if mode!='sanslatent':learn(encode(1,m),33,target,.008,1)
        if phys:learn(encode(1,m),62,a,.036,2)
        if mode=='local':
            # Priorité aux variations locales, à partir des 12 essais déjà observés.
            x=encode(1,m);h,der=act(x,W,rich)
            dist=((m[:,None]-m[None])**2).sum(2)+np.eye(12)*10
            j=dist.argmin(1); predp=h@W[62:].T
            dy=(a-a[j])-(predp-predp[j])
            delta=dy.copy(); np.add.at(delta,j,-dy)
            dw=((delta@W[62:])*der).T@x;dw[62:]+=delta.T@h
            dw*=.012/len(x);W+=dw;changes[2]+=dw;absolute[2]+=abs(dw)
        if i>=100:
            g=pred(encode(0,goal))[:,:2].clip(-1,1)
            for _ in range(6):
                trial=(g+.18*rng.uniform(-1,1,g.shape)).clip(-1,1)
                ok=((monde(trial)-goal)**2).sum(1)<((monde(g)-goal)**2).sum(1)
                g[ok]=trial[ok]
            learn(ask,0,g,.03,3)
            learn(encode(0,goal),2,.85*np.eye(5)-.15,.02,4)
        learn(alphabet,7,.675*np.eye(26)[1:]-.025,.06,5)
        T+=.01*(W-T)
    assert np.max(abs(W-init-changes.sum(0)))<1e-10
    if mode=='temoin' and Path('modele_%02d_1.npz'%seed).exists():
        assert np.array_equal(W,np.load('modele_%02d_1.npz'%seed)['W'])
    if save:
        Path('runs').mkdir(exist_ok=True)
        np.savez('runs/%s_%02d.npz'%(mode,seed),W=W,T=T,init=init,changes=changes,absolute=absolute,tasks=tasks,fin=rich,l=l)
    return W,T
if __name__=='__main__':
    for s in sys.argv[1:]:
        for name in EXPS:entrainer(int(s),name)
