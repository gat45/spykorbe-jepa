"""Test hors carte : la reconstruction du geste PRECEDENT aide-t-elle a choisir le geste futur ?
Trois conditions (meme budget, memes graines) :
  base    : taches du banc francais, lecture liee (W^T)
  controle: + une 2e tache inverse sur gestes independants (meme calcul en plus, aucune information sur le passe)
  passe   : + reconstruire le geste precedent depuis le geste courant (trajectoire lisse m_t = clip(m_{t-1} + bruit))
Sortie : erreur de selection penalisee (0,5||d||^2), erreur de reconstruction du passe, et effet de l'arrondi int8 par ligne.
"""
import sys, time, json, numpy as np
sys.path.insert(0, '/mnt/e/temp/opencode/spykorbe_essais_jepa')
import continu as co
from continu import *
import langue as fr

def entrainer(seed, cond='base', steps=700, tied=True):
    rng=np.random.default_rng(seed); mots=np.random.default_rng(55000+seed)
    W=rng.uniform(-.055,.055,(D,D)); T=W.copy()
    m_prev=rng.uniform(-1,1,(12,2))
    def learn(X,k,target,lr):
        h,d=act(X,W,True); Y=h@W.T; e=np.zeros_like(Y); sl=slice(k,k+target.shape[1])
        e[:,sl]=np.clip(target-Y[:,sl],-1,1)
        W[:]+=(lr/len(X))*(e.T@h+((e@W)*d).T@X)
    ask=encode(2,np.arange(5))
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
            g=(act(encode(0,goal),W,True)[0]@W.T)[:,:2].clip(-1,1)
            for _ in range(6):
                trial=(g+.18*rng.uniform(-1,1,g.shape)).clip(-1,1)
                ok=((monde(trial)-goal)**2).sum(1)<((monde(g)-goal)**2).sum(1)
                g[ok]=trial[ok]
            learn(ask,0,g,.03); learn(encode(0,goal),2,.85*np.eye(5)-.15,.02)
        if cond=='passe':
            m_new=np.clip(m_prev+rng.normal(0,.18,(12,2)),-1,1)
            learn(encode(1,m_new),0,m_prev,.03)      # ce que j'observe maintenant me dit ce que je viens de faire
            m_prev=m_new
        elif cond=='controle':
            m2=rng.uniform(-1,1,(12,2)); learn(encode(1,m2),0,m2,.03)   # meme calcul, cible independante
        idx=mots.integers(len(fr.Y),size=32); xx=fr.X[idx]
        h,d=act(xx,W,True)
        R=W[:,7:33] if tied else W[7:33].T
        logits=h@R
        e=np.eye(26)[fr.Y[idx]]-fr.probs(logits*5)
        if tied:
            dh=e@R.T; dW=(dh*d).T@xx; dW[:,7:33]+=h.T@e
        else:
            dW=((e@W[7:33])*d).T@xx; dW[7:33]+=e.T@h
        W+=dW*(.035/len(xx))
        T+=.01*(W-T)
    return W,T

def candidates(w,y,noise):
    ini=co.go(w,0,y)[:,:2].clip(-1,1)
    a=(ini[:,None]+noise).clip(-1,1); a[:,0]=ini
    return a

def evaluer(W, seed, n=512):
    w=(W,W,True,31)
    rng=np.random.default_rng(91000+seed)
    m=rng.uniform(-1,1,(n,2)); y=monde(m); noise=rng.normal(0,.15,(n,32,2))
    c=candidates(w,y,noise)
    out=co.go(w,1,c.reshape(-1,2)).reshape(n,32,-1)
    zg=y@co.projection(W,'fr')
    z=sq(out[:,:,33:64]-zg[:,None]); d=sq(c-c[:,:1])
    b=z+.5*d; k=b.argmin(1); chosen=c[np.arange(n),k]
    err=float(np.sqrt(sq(monde(chosen)-y).mean()))
    err_direct=float(np.sqrt(sq(monde(c[:,0])-y).mean()))
    # reconstruction du geste precedent sur trajectoire lisse inedite
    m0=rng.uniform(-1,1,(n,2)); prev=np.zeros((n,2)); cur=np.zeros((n,2))
    for t in range(4):
        prev, cur = (m0 if t==0 else cur), np.clip((m0 if t==0 else cur)+rng.normal(0,.18,(n,2)),-1,1)
    rec=(act(encode(1,cur),W,True)[0]@W.T)[:,:2]-prev
    rec_err=float(np.sqrt(sq(rec).mean()))
    return err, err_direct, rec_err

if __name__=='__main__':
    seeds=list(range(11,21))
    res={c:[] for c in ('base','controle','passe')}
    t0=time.time()
    for s in seeds:
        for cond in res:
            W,T=entrainer(s,cond)
            res[cond].append(evaluer(W,s))
        print(seeds.index(s)+1,'/',len(seeds), {c: tuple(round(x,4) for x in res[c][-1]) for c in res}, '%.0fs'%(time.time()-t0), flush=True)
    out={}
    for c in res:
        a=np.array(res[c]); out[c]={'selection_penalisee':a[:,0].tolist(),'direct':a[:,1].tolist(),'reconstruction_passe':a[:,2].tolist()}
    json.dump({'seeds':seeds,'resultats':out}, open('/mnt/e/temp/opencode/spykorbe-jepa-pub/reports/noyau_commun_passe.json','w'), indent=1)
    ix=np.random.default_rng(3).integers(0,len(seeds),size=(20000,len(seeds)))
    for c in res:
        a=np.array(res[c]); print('%-9s selection %.4f direct %.4f reconstruction %.4f'%(c,a[:,0].mean(),a[:,1].mean(),a[:,2].mean()))
    for a_,b_,lab in [('passe','base','passe vs base'),('passe','controle','passe vs controle'),('controle','base','controle vs base')]:
        A=np.array(res[a_]); B=np.array(res[b_])
        for col,nom in [(0,'selection'),(2,'reconstruction')]:
            d=100*(A[ix,col].mean(1)/B[ix,col].mean(1)-1)
            print('%s %s : %.2f%% IC95 [%.2f, %.2f]'%(lab,nom,100*(A[:,col].mean()/B[:,col].mean()-1),np.quantile(d,.025),np.quantile(d,.975)))
    # arrondi int8 par ligne sur W (comme un stockage), une graine
    W,T=entrainer(11,'passe')
    scale=np.abs(W).max(1,keepdims=True)/127; Wq=np.round(W/scale)*scale
    print('int8 par ligne (graine 11) :', tuple(round(float(x),4) for x in evaluer(W,11)), '->', tuple(round(float(x),4) for x in evaluer(Wq,11)))

