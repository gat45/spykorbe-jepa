from modele import *
from diagnostic import write,rm,sq
# Le banc de validation est distinct du lot 744 de découverte.
def get(mode,s):
    with np.load(f'runs/{mode}_{s:02d}.npz') as f:return f['W'],f['T'],bool(f['fin']),int(f['l'])
def go(weights,k,x):
    W,T,fin,l=weights
    return act(encode(k,x),W,fin)[0]@W.T
def inv(weights,y):return go(weights,0,y)[:,:2].clip(-1,1)
def candidates(weights,y,noise):
    ini=inv(weights,y)
    a=(ini[:,None]+noise).clip(-1,1);a[:,0]=ini
    return a
def metrics(weights,y,c):
    W,T,fin,l=weights; n,k,_=c.shape
    out=go(weights,1,c.reshape(-1,2)).reshape(n,k,-1)
    target=act(encode(0,y),T,fin)[0][:,:l]
    z=sq(out[:,:,33:33+l]-target[:,None])
    v=sq(out[:,:,62:]-y[:,None]) if l==29 else None
    d=sq(c-c[:,:1])
    return z,v,d
def policies(weights,y,c):
    z,v,d=metrics(weights,y,c);idx=np.arange(len(y))
    def choose(b):return c[idx,b.argmin(1)]
    p={'direct':c[:,0],'latent':choose(z),'quart':.75*c[:,0]+.25*choose(z)}
    if v is not None:
        p['phys']=choose(v)
        for t in [.1,.3,1.]:p['cout'+str(t)]=choose(v+t*d)
        for t in [.01,.03,.1,.3,1.]:p['fusion'+str(t)]=choose(v+t*z)
        for r in [.02,.04,.08]:
            p['souple'+str(r)]=(c*(np.exp(-(v-v.min(1,keepdims=True))/(2*r*r))[:,:,None])).sum(1)/np.exp(-(v-v.min(1,keepdims=True))/(2*r*r)).sum(1,keepdims=True)
    return p
def mean(rows,k):return np.mean([r[k] for r in rows])
def dev():
    rows=[]
    for seed in range(1,11):
        rng=np.random.default_rng(202612)
        y=monde(rng.uniform(-1,1,(384,2)));noise=rng.normal(0,.15,(len(y),32,2))
        ref=get('temoin',seed);c0=candidates(ref,y,noise)
        for mode in EXPS:
            w=get(mode,seed)
            for pool,c in [('commun',c0),('propre',candidates(w,y,noise))]:
                p=policies(w,y,c); a=go(w,2,np.arange(5))[:,:2].clip(-1,1)
                z,v,d=metrics(w,y,c);real=sq(monde(c.reshape(-1,2)).reshape(c.shape)-y[:,None]);near=real<.12**2
                rec=(go(w,0,goal)[:,2:7].argmax(1)==np.arange(5)).sum()
                abc=(go(w,3,np.arange(25))[:,7:33].argmax(1)==np.arange(1,26)).sum()
                r=dict(seed=seed,mode=mode,pool=pool,rappel=rm(sq(monde(a)-goal)),rec=rec,abc=abc,corr_lat=np.corrcoef(z[near],real[near])[0,1],corr_phys=np.corrcoef(v[near],real[near])[0,1] if v is not None else 0)
                for k,gest in p.items():r[k]=rm(sq(monde(gest)-y))
                rows.append(r)
    for pool in ['commun','propre']:
        for mode in EXPS:
            rr=[r for r in rows if r['mode']==mode and r['pool']==pool]
            print(pool,mode, ' '.join(f'{k}={mean(rr,k):.4f}' for k in list(rr[0])[3:]))
    for r in rows:
        for k in max(rows,key=len):r.setdefault(k,'')
    write('validation',rows)
if __name__=='__main__':dev()
