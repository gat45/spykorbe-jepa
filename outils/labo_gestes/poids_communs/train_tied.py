import sys, time, numpy as np
import continu as co
from continu import *
import langue as fr

def entrainer(seed, tied, steps=700):
    rng=np.random.default_rng(seed); mots=np.random.default_rng(55000+seed)
    W=rng.uniform(-.055,.055,(D,D)); T=W.copy()
    def pred(X): return act(X,W,True)[0]@W.T
    def learn(X,k,target,lr):
        h,d=act(X,W,True); Y=h@W.T; e=np.zeros_like(Y); sl=slice(k,k+target.shape[1])
        e[:,sl]=np.clip(target-Y[:,sl],-1,1)
        W[:]+=(lr/len(X))*(e.T@h+((e@W)*d).T@X)
    ask=encode(2,np.arange(5)); alphabet=encode(3,np.arange(25))
    for i in range(steps):
        m=rng.uniform(-1,1,(12,2)); a=monde(m); hear=encode(0,a)
        target=a@co.projection(T,'fr')
        learn(hear,0,m,.042)
        x=encode(1,m); learn(x,33,target,.036)
        h,d=act(x,W,True)
        dist=((m[:,None]-m[None])**2).sum(2)+np.eye(12)*10
        j=dist.argmin(1); predp=h@W[33:].T
        dy=(target-target[j])-(predp-predp[j]); delta=dy.copy(); np.add.at(delta,j,-dy)
        dw=((delta@W[33:])*d).T@x; dw[33:]+=delta.T@h; W+=dw*(.012/len(x))
        if i>=100:
            g=pred(encode(0,goal))[:,:2].clip(-1,1)
            for _ in range(6):
                trial=(g+.18*rng.uniform(-1,1,g.shape)).clip(-1,1)
                ok=((monde(trial)-goal)**2).sum(1)<((monde(g)-goal)**2).sum(1)
                g[ok]=trial[ok]
            learn(ask,0,g,.03); learn(encode(0,goal),2,.85*np.eye(5)-.15,.02)
        idx=mots.integers(len(fr.Y),size=32); xx=fr.X[idx]
        h,d=act(xx,W,True)
        if not tied:
            logits=h@W[7:33].T
            e=np.eye(26)[fr.Y[idx]]-fr.probs(logits*5)
            dw=((e@W[7:33])*d).T@xx; dw[7:33]+=e.T@h
            W+=dw*(.035/len(xx))
        else:
            R=W[:,7:33]                     # MEMES poids : colonnes 7..32 de W servent de lecture
            p=fr.probs((h@R)*5)
            g_=(np.eye(26)[fr.Y[idx]]-p)    # B x 26
            dh=g_@R.T
            dW=(dh*d).T@xx
            dW[:,7:33]+=h.T@g_
            W+=dW*(.035/len(xx))
        T+=.01*(W-T)
    return W,T

def eval_fr(W, tied, gain=5):
    h,d=act(fr.XT,W,True)
    out=h@W[:,7:33] if tied else h@W[7:33].T
    p=fr.probs(out*gain)
    base=(np.bincount(fr.Y,minlength=26)+1)/(len(fr.Y)+26)
    bitsfreq=-np.log2(base[fr.YT]).mean()
    return float((p.argmax(1)==fr.YT).mean()), float(-np.log2(p[np.arange(len(fr.YT)),fr.YT]).mean()), float(bitsfreq)

if __name__ == '__main__':
    seeds=list(range(11,17))
    for tied in (False,True):
        res=[]; t0=time.time()
        for s in seeds:
            W,T=entrainer(s,tied)
            pr,bits,bf=eval_fr(W,tied)
            # gain optimal sur la grille (test)
            h,_=act(fr.XT,W,True); out=h@W[:,7:33] if tied else h@W[7:33].T
            best=max((float((fr.probs(out*k).argmax(1)==fr.YT).mean()),k,float(-np.log2(fr.probs(out*k)[np.arange(len(fr.YT)),fr.YT]).mean())) for k in (1,2,3,4,5,6,8,10,14))
            res.append((pr,bits,best))
            print(('TIE ' if tied else 'BASE'),s,'prec %.3f bits %.3f | meilleur gain %d prec %.3f bits %.3f'%(pr,bits,best[1],best[0],best[2]),flush=True)
        print('==',('TIE ' if tied else 'BASE'),'moy prec %.3f bits %.3f bits_freq %.3f temps %.1fs'%(np.mean([r[0] for r in res]),np.mean([r[1] for r in res]),bf,time.time()-t0),flush=True)
