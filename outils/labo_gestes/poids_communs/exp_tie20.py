import sys, time, csv, numpy as np
import continu as co
import langue as fr
from train_tied import entrainer, eval_fr

# 1) 20 graines : lecture apprise vs lecture transposee (memes poids)
seeds=list(range(11,31))
allr={}
for tied in (False,True):
    pr=[]; bits=[]; t0=time.time()
    for s in seeds:
        W,T=entrainer(s,tied)
        a,b,_=eval_fr(W,tied,gain=5)
        pr.append(a); bits.append(b)
    allr[tied]=(np.array(pr),np.array(bits))
    print(('TIE ' if tied else 'BASE'),'20 graines : prec %.4f +/- %.4f  bits %.3f +/- %.3f  (%.1fs)'%(np.mean(pr),np.std(pr,ddof=1)/np.sqrt(20),np.mean(bits),np.std(bits,ddof=1)/np.sqrt(20),time.time()-t0),flush=True)
# bootstrap apparie de la difference
rng=np.random.default_rng(7); ix=rng.integers(0,20,size=(20000,20))
d=100*(allr[True][0][ix].mean(1)/allr[False][0][ix].mean(1)-1)
print('ecart relatif de precision TIE/BASE : %.1f%% IC95 [%.1f, %.1f]'%(100*(allr[True][0].mean()/allr[False][0].mean()-1),np.quantile(d,.025),np.quantile(d,.975)))
d=allr[True][1][ix].mean(1)-allr[False][1][ix].mean(1)
print('ecart de bits TIE-BASE : %+.3f IC95 [%+.3f, %+.3f]'%(allr[True][1].mean()-allr[False][1].mean(),np.quantile(d,.025),np.quantile(d,.975)))

# 2) ablation : sans francais (muet) vs francais sur la tache motrice (diag_final.csv)
d=list(csv.DictReader(open('diag_final.csv')))
for mode in ['fr','muet','continu','alphabet']:
    rr=[r for r in d if r['mode']==mode]
    if not rr: continue
    rec=[float(r['recall']) for r in rr if r['recall']]; ec=[float(r['ecoute']) for r in rr if r['ecoute']]
    print('mode %-8s recall(motricite) %.4f  ecoute %.4f  (n=%d)'%(mode,np.mean(rec),np.mean(ec),len(rr)))
