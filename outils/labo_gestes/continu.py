from comparer import *
import langue as fr
def projection(T,mode):
    # Pré-activation centrée des neurones auditifs du réseau cible, carte 2 -> 31.
    B=.65*C[4:6]@T[:31].T
    if mode=='brut':return B
    if mode=='fixe':B=.65*C[4:6,:31]
    U,_,V=np.linalg.svd(B,full_matrices=False)
    return U@V # deux lignes orthonormées ; aucune nouvelle matrice ajustée
def train2(seed,mode,save=True):
    rng=np.random.default_rng(seed)
    mots=np.random.default_rng(55000+seed)
    W=rng.uniform(-.055,.055,(D,D)); T=W.copy(); init=W.copy()
    tasks=['inverse','latent','paire','rappel','ecoute','alphabet']
    if mode=='fr':tasks[5]='francais'
    changes=np.zeros((6,D,D)); absolute=np.zeros_like(changes)
    def pred(X):return act(X,W,True)[0]@W.T
    def add(dw,task):
        W[:]+=dw; changes[task]+=dw; absolute[task]+=np.abs(dw)
    def learn(X,k,target,lr,task):
        h,d=act(X,W,True); Y=h@W.T; e=np.zeros_like(Y); sl=slice(k,k+target.shape[1])
        e[:,sl]=np.clip(target-Y[:,sl],-1,1)
        add((lr/len(X))*(e.T@h+((e@W)*d).T@X),task)
    ask=encode(2,np.arange(5)); alphabet=encode(3,np.arange(25))
    for i in range(700):
        m=rng.uniform(-1,1,(12,2)); a=monde(m); hear=encode(0,a)
        target=a@projection(T,mode)
        learn(hear,0,m,.042,0)
        x=encode(1,m)
        learn(x,33,target,.008 if mode=='lent' else .036,1)
        if mode not in ['lisse','lent']:
            h,der=act(x,W,True)
            dist=((m[:,None]-m[None])**2).sum(2)+np.eye(12)*10
            j=dist.argmin(1); predp=h@W[33:].T
            dy=(target-target[j])-(predp-predp[j])
            delta=dy.copy(); np.add.at(delta,j,-dy)
            dw=((delta@W[33:])*der).T@x;dw[33:]+=delta.T@h
            add(dw*(.012/len(x)),2)
        if i>=100:
            g=pred(encode(0,goal))[:,:2].clip(-1,1)
            for _ in range(6):
                trial=(g+.18*rng.uniform(-1,1,g.shape)).clip(-1,1)
                ok=((monde(trial)-goal)**2).sum(1)<((monde(g)-goal)**2).sum(1)
                g[ok]=trial[ok]
            learn(ask,0,g,.03,3)
            learn(encode(0,goal),2,.85*np.eye(5)-.15,.02,4)
        if mode=='fr':
            idx=mots.integers(len(fr.Y),size=32);xx=fr.X[idx]
            h,d=act(xx,W,True);logits=h@W[7:33].T
            e=np.eye(26)[fr.Y[idx]]-fr.probs(logits*5)
            dw=((e@W[7:33])*d).T@xx;dw[7:33]+=e.T@h
            add(dw*(.035/len(xx)),5)
        elif mode!='muet':learn(alphabet,7,.675*np.eye(26)[1:]-.025,.06,5)
        T+=.01*(W-T)
    if save:
        Path('runs').mkdir(exist_ok=True)
        np.savez('runs/%s_%02d.npz'%(mode,seed),W=W,T=T,init=init,changes=changes,absolute=absolute,tasks=tasks,fin=True,l=31)
    return W,T
def score(w,y,c,mode):
    W,T,fin,l=w;n,k,_=c.shape
    out=go(w,1,c.reshape(-1,2)).reshape(n,k,-1)[:,:,33:]
    zgoal=y@projection(T,mode)
    return sq(out-zgoal[:,None])
def soft(c,cost,r):
    a=np.exp(-(cost-cost.min(1,keepdims=True))/(2*r*r))
    return (a[:,:,None]*c).sum(1)/a.sum(1,keepdims=True)
def pick(c,b):return c[np.arange(len(c)),b.argmin(1)]
def grid():
    rows=[]
    for seed in range(1,11):
        rng=np.random.default_rng(202612)
        y=monde(rng.uniform(-1,1,(384,2)));noise=rng.normal(0,.15,(len(y),32,2))
        ref=get('temoin',seed);c0=candidates(ref,y,noise)
        for mode in ['lent','lisse','brut','fixe','continu']:
            w=get(mode,seed)
            for pool,c in [('commun',c0),('propre',candidates(w,y,noise))]:
                z=score(w,y,c,mode)
                real=sq(monde(c.reshape(-1,2)).reshape(c.shape)-y[:,None]);near=real<.12**2
                d=sq(c-c[:,:1])
                rec=(go(w,0,goal)[:,2:7].argmax(1)==np.arange(5)).sum()
                abc=(go(w,3,np.arange(25))[:,7:33].argmax(1)==np.arange(1,26)).sum()
                a=go(w,2,np.arange(5))[:,:2].clip(-1,1)
                r=dict(seed=seed,mode=mode,pool=pool,rappel=rm(sq(monde(a)-goal)),rec=rec,abc=abc,corr_lat=np.corrcoef(z[near],real[near])[0,1])
                p={'direct':c[:,0],'brut':pick(c,z)}
                for t in [.1,.3,.5,1.]:p['cout'+str(t)]=pick(c,z+t*d)
                for radius in [.025,.04,.06,.08,.10,.12]:p['souple'+str(radius)]=soft(c,z,radius)
                for k,gest in p.items():r[k]=rm(sq(monde(gest)-y))
                rows.append(r)
    write('validation2',rows)
    for pool in ['commun','propre']:
        for mode in ['lent','lisse','brut','fixe','continu']:
            rr=[r for r in rows if r['mode']==mode and r['pool']==pool]
            print(pool,mode, ' '.join(f'{k}={mean(rr,k):.4f}' for k in list(rr[0])[3:]))
if __name__=='__main__':
    if len(sys.argv)==1:grid()
    for s in sys.argv[1:]:
        for name in ['lent','lisse','brut','fixe','continu']:train2(int(s),name)
