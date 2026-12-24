"""Essai supplémentaire. Une autoécoute du centre, aucune écoute des candidats."""
from continu import *
import csv
def test_retour(rotation=False,confirm=False):
    import continu as ct
    global monde
    old=ct.monde
    base=ct.goal.copy()
    R=np.array([[.6,.8],[-.8,.6]])
    if rotation:
        monde=ct.monde=lambda v:old(v)@R
        ct.goal=base@R
    tag='rotation' if rotation else 'retour'
    if confirm:tag='confirmation'
    rows=[];group=[]
    for s in (range(31,51) if confirm else range(11,31)):
        rng=np.random.default_rng(998311+s)
        w=(*train2(s,'fr',save=False),True,31) if rotation or confirm else get('fr',s);W,T,_,_=w;Q=projection(T,'fr')
        y=monde(rng.uniform(-1,1,(1024,2)))
        noise=rng.normal(0,.15,(1024,32,2))
        c=candidates(w,y,noise);m=c[:,0];y0=monde(m)
        pred=go(w,1,c.reshape(-1,2)).reshape(1024,32,64)[:,:,33:]
        b=sq(pred-(y@Q)[:,None])
        d=sq(c-m[:,None])
        raw=pick(c,b); soft0=soft(c,b,.08)
        true=sq(monde(c.reshape(-1,2)).reshape(c.shape)-y[:,None])
        e=true[:,0]
        u=rng.normal(size=y.shape)
        dm=c-m[:,None]
        # Ajuster localement les variations prédites, jamais les résultats des candidats.
        dt=dm.transpose(0,2,1)
        J=np.linalg.solve(dt@dm+.001*np.eye(2),dt@((pred-pred[:,:1])@Q.T))
        predloc=dm@J
        for sigma in [0,.01,.03,.06]:
            obs=y0+sigma*u
            # Recentrage du modèle autour de la conséquence observée du geste initial
            bz=sq(pred-pred[:,:1]+((obs-y)@Q)[:,None])
            bl=sq(c-m[:,None]+(obs-y)[:,None])
            idx=np.arange(len(y))
            bj=sq(predloc+(obs-y)[:,None])
            measures=dict(garde=pick(c,bj+.5*d+4*sigma*np.sqrt(sq(predloc))),jac=pick(c,bj),jac_pen=pick(c,bj+.5*d),simple=(m+y-obs).clip(-1,1),direct=m,brut=raw,souple=soft0,penalite=pick(c,b+.5*d),oracle=pick(c,true),
                retour=pick(c,bz),retour_pen=pick(c,bz+.5*d),retour_souple=soft(c,bz,.08),
                identite=pick(c,bl),inverse_delta=(m+inv(w,y)-inv(w,obs)).clip(-1,1))
            for k,v in measures.items():
                err=sq(monde(v)-y);diff=err-e
                for level,mask in [('tous',e>=0),('0_02',e<.02**2),('02_05',(e>=.02**2)&(e<.05**2)),('05_12',(e>=.05**2)&(e<.12**2)),('12_inf',e>=.12**2)]:
                    if level not in ('tous','0_02') and sigma!=0:continue
                    rows.append(dict(seed=s,sigma=sigma,action=k,niveau=level,n=mask.sum(),sse=err[mask].sum(),mieux=(diff[mask]<-1e-14).sum(),pire=(diff[mask]>1e-14).sum()))
    write(tag+'_detail',rows)
    for k in dict.fromkeys((r['sigma'],r['niveau'],r['action']) for r in rows):
        rr=[r for r in rows if (r['sigma'],r['niveau'],r['action'])==k]
        n=sum(i['n'] for i in rr)
        if not n:continue
        group.append(dict(sigma=k[0],niveau=k[1],action=k[2],n=n,rmse=np.sqrt(sum(r['sse'] for r in rr)/n),mieux=sum(r['mieux'] for r in rr)/n,pire=sum(r['pire'] for r in rr)/n))
    write(tag,group)
    ct.monde=monde=old;ct.goal=base
if __name__=='__main__':
    test_retour()
    test_retour(True)
    test_retour(confirm=True)
