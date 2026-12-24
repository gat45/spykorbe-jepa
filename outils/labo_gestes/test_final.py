import csv
from continu import *
def lang(w):
    from langue import XT,YT,Y,probs
    out=act(XT,w[0],True)[0]@w[0][7:33].T
    p=probs(out*5);base=(np.bincount(Y,minlength=26)+1)/(len(Y)+26)
    return dict(precision=(p.argmax(1)==YT).mean(),bits=-np.log2(p[np.arange(len(YT)),YT]).mean(),bits_freq=-np.log2(base[YT]).mean(),precision_freq=(YT==base.argmax()).mean(),ntrain=len(Y),ntest=len(YT))
def test(s):
    rng=np.random.default_rng(774411+s)
    n=1024
    m=rng.uniform(-1,1,(n,2));y=monde(m);noise=rng.normal(0,.15,(n,32,2))
    w0=get('temoin',s); c0=candidates(w0,y,noise)
    rows=[];diagrows=[]
    for mode in ['temoin','fin','local','sanslatent','lisse','fixe','continu','fr','muet']:
        w=get(mode,s);W,T,rich,l=w
        recall=rm(sq(monde(go(w,2,np.arange(5))[:,:2].clip(-1,1))-goal))
        heard=(go(w,0,goal)[:,2:7].argmax(1)==np.arange(5)).sum()
        abc=(go(w,3,np.arange(25))[:,7:33].argmax(1)==np.arange(1,26)).sum() if mode not in ('fr','muet') else None
        if mode=='fr':write('runs/langue_%02d'%s,[lang(w)])
        for pool,c in [('commun',c0),('propre',candidates(w,y,noise))]:
            if mode in ['temoin','fin','local','sanslatent']:
                z,v,d=metrics(w,y,c); b=v if v is not None else z
            else:
                d=sq(c-c[:,:1]);b=score(w,y,c,mode)
            true=sq(monde(c.reshape(-1,2)).reshape(c.shape)-y[:,None]);near=true<.12**2
            corr=np.corrcoef(b[near],true[near])[0,1]
            j=b.argmin(1);idx=np.arange(n)
            # Paires locales, les deux gestes sont à moins de 0,12 de la cible.
            r,t=np.triu_indices(32,k=1)
            mask=near[:,r]&near[:,t]&(np.abs(true[:,r]-true[:,t])>1e-14)
            prod=(true[:,r]-true[:,t])*(b[:,r]-b[:,t])
            acc=((prod[mask]>0)+.5*(prod[mask]==0)).mean()
            diagrows.append(dict(seed=s,mode=mode,pool=pool,corr=corr,local_acc=acc,n_pairs=mask.sum(),recall=recall,ecoute=heard,alphabet=abc,top1=np.mean(true[idx,j]<=true.min(1)+1e-14)))
            p={'direct':c[:,0],'brut':pick(c,b),'quart':.75*c[:,0]+.25*pick(c,b),'penalite':pick(c,b+.5*d),'souple':soft(c,b,.08),'oracle':pick(c,true)}
            if mode in ['continu','fr','temoin']:
                p['centre']=c.mean(1)
                for k in [4,8,16]:
                    p['souple'+str(k)]=soft(c[:,:k],b[:,:k],.08)
                # Arrondi stockage uniquement. Recalcul du même pool, pas d'arithmétique fixe.
                for bits in (8,16):
                    def quant(u):
                        scale=np.max(np.abs(u),axis=1,keepdims=True)/(2**(bits-1)-1)
                        return np.round(u/scale)*scale
                    q=(quant(W),quant(T),rich,l)
                    if mode!='temoin':p['q'+str(bits)]=soft(c,score(q,y,c,mode),.08)
            for name,a in p.items():
                err=monde(a)-y;e=sq(err);delta=e-true[:,0]
                rows.append(dict(seed=s,mode=mode,pool=pool,action=name,rmse=rm(e),p95=np.quantile(np.sqrt(e),.95),f1=np.mean(abs(err[:,0]))*350,f2=np.mean(abs(err[:,1]))*950,mieux=np.mean(delta< -1e-14),pire=np.mean(delta>1e-14),egal=np.mean(abs(delta)<=1e-14)))
    write('runs/test_%02d'%s,rows);write('runs/diag_%02d'%s,diagrows)
def summary():
    for k in ('test','diag','langue'):
        data=[]
        for i in range(11,31):
            with open(f'runs/{k}_{i:02d}.csv') as f:data.extend([dict(r,seed=i) for r in csv.DictReader(f)])
        write(k+'_final',data)
    def read(name):
        return list(csv.DictReader(open(name+'_final.csv')))
    for name in ['test','diag','langue']:
        data=read(name)
        keys={'test':4,'diag':3,'langue':0}[name];r=[]
        for key in dict.fromkeys(tuple(list(row.values())[1:keys]) for row in data):
            batch=[row for row in data if tuple(list(row.values())[1:keys])==key]
            rr=dict(zip(list(data[0])[1:keys],key))
            for col in list(data[0])[keys:]:
                if col=='seed':continue
                if batch[0][col]=='':rr[col]='';continue
                rr[col]=float(np.mean([float(row[col]) for row in batch]))
            r.append(rr)
        write('moy_'+name,r)
if __name__=='__main__':
    if len(sys.argv)==1:summary()
    for i in sys.argv[1:]:test(int(i))
