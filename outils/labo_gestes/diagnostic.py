from imitation import *
from pathlib import Path
import csv
def write(name,rows):
    with open(name+'.csv','w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
def original(s):
    f=np.load('runs/temoin_%02d.npz'%s)
    return f['W'],f['T']
def data(W,T,seed=744,n=256,rad=.15):
    rng=np.random.default_rng(seed)
    cal=monde(rng.uniform(-1,1,(1024,2)))
    m=rng.uniform(-1,1,(max(1024,n),2))
    def lat(y):return spike(encode(0,y),T)[0][:,:31]
    def out(a):return spike(encode(1,a),W)[0]@W[33:].T
    z=lat(monde(m)); gain=1-np.mean((out(m)-z)**2)/np.mean((z-lat(cal).mean(0))**2)
    y=monde(m[:n]); initial=(spike(encode(0,y),W)[0]@W[:2].T).clip(-1,1)
    cand=(initial[:,None,:]+rng.normal(0,rad,(n,32,2))).clip(-1,1)
    cand[:,0]=initial
    return y,cand,gain
def sq(a):return (a*a).sum(-1)
def rm(a):return np.sqrt(np.mean(a))
def diag(s):
    W,T=original(s)
    y,cand,gain=data(W,T)
    p=cand.reshape(-1,2); a=monde(p).reshape(-1,32,2)
    z=spike(encode(0,a.reshape(-1,2)),T)[0][:,:31].reshape(-1,32,31)
    zg=spike(encode(0,y),T)[0][:,:31,None].transpose(0,2,1)
    pred=(spike(encode(1,p),W)[0]@W[33:].T).reshape(-1,32,31)
    d=sq(a-y[:,None]); truez=sq(z-zg); est=sq(pred-zg)
    i=np.arange(len(y)); j=est.argmin(1); ix=(i,j)
    def pick(metric):return d[i,metric.argmin(1)]
    def corr(x,t): return np.corrcoef(x.ravel(),t.ravel())[0,1]
    near=np.sqrt(d)<.12
    # Compare la distance du meilleur choix apparent à la vraie distance dans le même espace.
    result=dict(seed=s,gain=gain,direct=rm(d[:,0]),plan=rm(d[ix]),ideal_z=rm(pick(truez)),ideal=rm(d.min(1)),change=(j!=0).mean(),worse=(d[ix]>d[:,0]+1e-14).mean(),better=(d[ix]<d[:,0]-1e-14).mean(),possible=(d.min(1)<d[:,0]-1e-14).mean(),hit=(d[ix]<=d.min(1)+1e-14).mean(),truez_direct=truez[:,0].mean(),pred_direct=est[:,0].mean(),truez_chosen=truez[ix].mean(),pred_chosen=est[ix].mean(),corr_near=corr(est[near],d[near]),corr_all=corr(est,d),corr_ideal_near=corr(truez[near],d[near]),latent_noise=rm(sq(pred[:,0]-z[:,0])),latent_signal=rm(truez[:,0]),pred_min=rm(pick(sq(pred-zg)+20*sq(cand-cand[:,:1]))))
    for k in [2,4,8,16,32]:
        result['k%d'%k]=rm(pick(est[:,:k]))
    for alpha in [.1,.25,.5,.75]:
        result['step'+str(alpha)]=rm(sq(monde((1-alpha)*cand[:,0]+alpha*cand[ix])-y))
    chk=np.loadtxt('avec.csv',delimiter=',')[s-1]
    assert np.allclose([gain,result['direct'],result['plan']],chk[[5,8,9]],atol=1e-12,rtol=0)
    return result
if __name__=='__main__':
    r=[diag(i) for i in range(1,11)];write('diagnostic',r)
    for k in r[0]:print(k,round(np.mean([x[k] for x in r]),6))
