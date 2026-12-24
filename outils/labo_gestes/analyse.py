from continu import *
import csv
from itertools import combinations
def read(n):return list(csv.DictReader(open(n+'.csv')))
def stats():
    rng=np.random.default_rng(907)
    ix=rng.integers(20,size=(20000,20))
    rows=[]
    def pair(name,a,b,pooled=False):
        a,b=np.array(a),np.array(b)
        assert a.size==b.size==20
        def avg(z):return np.sqrt(z.mean(-1)) if pooled else z.mean(-1)
        delta=100*(1-avg(b[ix])/avg(a[ix]))
        low,high=np.quantile(delta,[.025,.975])
        rows.append(dict(comparaison=name,ref=avg(a),essai=avg(b),gain=100*(1-avg(b)/avg(a)),bas=low,haut=high,gagnes=(b<a).sum()))
    data=read('test_final')
    for pool in ['commun','propre']:
        def select(k):return [float(r['rmse']) for r in data if r['pool']==pool and k==r['mode']+'_'+r['action']]
        for base in ['temoin_brut','temoin_direct','continu_direct','fr_direct','muet_souple','fixe_souple','lisse_souple','lisse_brut','continu_souple','fr_souple']:
            for cand in ['temoin_brut','fin_brut','continu_brut','continu_penalite','continu_souple','fr_brut','fr_penalite','fr_souple','fr_q8','fr_souple16']:
                if base!=cand:pair(pool+' '+base+' -> '+cand,select(base),select(cand))
    for f in ['retour','rotation','confirmation']:
        data=read(f+'_detail')
        def val(k):return [float(r['sse'])/1024 for r in data if r['niveau']=='tous' and r['sigma']=='0' and r['action']==k]
        for cand in ['brut','penalite','retour','jac','jac_pen','inverse_delta','simple','identite','souple','oracle','retour_souple']:
            pair(f+' direct -> '+cand,val('direct'),val(cand),True)
    write('gains',rows)
def audit():
    rows=[];cross=[]
    np.savetxt('code_C.csv',C,fmt='%i',delimiter=',')
    for mode in ['fr','continu']:
        pack={}
        for s in range(11,31):
            with np.load(f'runs/{mode}_{s:02d}.npz') as f:
                W,T,init,changes,A,tasks=[f[k] for k in ('W','T','init','changes','absolute','tasks')]
            Q=projection(T,mode)
            assert np.allclose(Q@Q.T,np.eye(2),atol=1e-12,rtol=0)
            assert np.isfinite(W).all() and np.max(abs(W-init-changes.sum(0)))<1e-12
            pack[f'W_{s}']=W;pack[f'T_{s}']=T
            rows.append(dict(mode=mode,seed=s,partages=((A>1e-8).all(0)).sum(),min=W.min(),max=W.max(),rms=np.sqrt(np.mean(W*W)),**dict(zip(tasks,A.sum((1,2))/A.sum()))))
            for i,j in combinations(range(6),2):
                a,b=changes[i],changes[j]
                cross.append(dict(mode=mode,seed=s,t1=tasks[i],t2=tasks[j],cos_net=(a*b).sum()/np.linalg.norm(a)/np.linalg.norm(b)))
            if s==11:
                np.savetxt('projection_'+mode+'_11.csv',Q,delimiter=',')
                labels=['p','q']+['reconnaitre_'+a for a in names]+['suivant_'+(a if a!=' ' else 'espace') for a in (fr.chars if mode=='fr' else 'ABCDEFGHIJKLMNOPQRSTUVWXYZ')]+[f'latent_{i}' for i in range(31)]
                cells=[]
                for i,j in np.ndindex(W.shape):
                    cells.append(dict(i=i,j=j,sortie=labels[i],neurone=i,entree=j,initial=init[i,j],W=W[i,j],T=T[i,j],**{'delta_'+t:changes[k,i,j] for k,t in enumerate(tasks)},**{'abs_'+t:A[k,i,j] for k,t in enumerate(tasks)}))
                write('poids_'+mode+'_11',cells)
                print(mode,rows[-1]);print(cells[0])
        np.savez_compressed('matrices_'+mode,**pack)
        r=[x for x in rows if x['mode']==mode]
        print(mode,'shared',min(x['partages'] for x in r),'mean shares',[round(np.mean([x[t] for x in r])*100,3) for t in tasks])
        print([round(np.mean([x['cos_net'] for x in cross if x['mode']==mode and x['t1']==t and x['t2']==tasks[-1]]),3) for t in tasks[:-1]])
    for r in rows:r.setdefault('francais','');r.setdefault('alphabet','')
    write('partage',rows);write('directions',cross)
if __name__=='__main__':audit();stats()
