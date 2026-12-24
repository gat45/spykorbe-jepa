import sys, os, numpy as np
os.environ.setdefault('OPENBLAS_NUM_THREADS','1')
sys.path.insert(0, '..')
import continu as co
from continu import *

# ---------- 1. similarite des matrices et des commandes motrices (20 runs fr) ----------
Ws=[]; cmds=[]; cmds_all=[]
for s in range(11,31):
    w=co.get('fr',s)
    Ws.append(w[0].copy())
    g=co.go(w,2,np.arange(5))[:,:2].clip(-1,1)
    cmds.append(g.ravel())
    # sortie complete de la tete "ecoute/rappel" sur des sondes
    cmds_all.append(co.go(w,2,np.arange(5)).ravel())
Ws=np.array(Ws)
def cos(a,b): return float(a@b/np.linalg.norm(a)/np.linalg.norm(b))
def paire_cos(V):
    n=len(V); r=[]
    for i in range(n):
        for j in range(i+1,n): r.append(cos(V[i],V[j]))
    return np.mean(r)
print('=== 1. convergence ===')
print('matrices W : cos moyen paire %.4f (centre %.4f)'%(paire_cos(Ws.reshape(20,-1)), paire_cos((Ws-Ws.mean(1,keepdims=True)).reshape(20,-1))))
print('commandes motrices 5 cibles (10 valeurs) : cos moyen %.4f'%paire_cos(np.array(cmds)))
print('sortie complete tete 2 : cos moyen %.4f'%paire_cos(np.array(cmds_all)))
# signe constant sur les 20 runs ?
W0=Ws
same=((W0>0).all(0)|(W0<0).all(0)).sum()
print('coefficients de signe constant sur 20 runs : %d / 4096 (%.1f%%)'%(same,100*same/4096))
# norme des commandes
print('norme moyenne des commandes (10 vals) %.4f, ecart-type inter-run %.4f'%(np.linalg.norm(np.array(cmds),axis=1).mean(), np.array(cmds).std(0).mean()))

# ---------- 2. chemin indirect W[56,11] -> neurone 56 -> W[12,56] (lettre e) ----------
import csv
rows=list(csv.DictReader(open('../Spykorbe_Poids_4096.csv')))
def g(i,j): return float(rows[i*64+j]['W'])
def lab(i): return rows[i*64]['sortie']
print('=== 2. chemin indirect (graine 11) ===')
for (i,j) in [(56,11),(12,56),(56,12),(57,11),(12,57)]:
    print('  W[%d,%d] = %+.5f   (ligne %s, entree %d)'%(i,j,g(i,j),lab(i),j))
print('  W[56,11] * W[12,56] = %+.5f'%(g(56,11)*g(12,56)))
# contribution effective du neurone 56 a la sortie 'e' (ligne 12) sur le corpus francais
import langue as fr
w=co.get('fr',11); W=w[0]
h,d=act(fr.XT,W,True)
logits=h@W[7:33].T
contrib=h[:,56]*W[12,56]
print('  test fr : |contrib neurone 56 -> e| moyenne %.4f ; max %.4f ; |logit e| moyen %.4f'%(np.abs(contrib).mean(),np.abs(contrib).max(),np.abs(logits[:,5]).mean()))
# activite du neurone 56 pour l'entree 11
x11=fr.XT.copy(); pre=x11@W.T
print('  contribution de x[:,11] a la pre-activation du neurone 56 : %.4f (moyenne |.|)'%np.abs(x11[:,11]*W[56,11]).mean())

# ---------- 3. memes poids pour lire et predire : lecture transposee (W^T) ----------
def eval_lang(W, tied=False, gains=(1,2,3,4,5,6,8,10)):
    h,d=act(fr.XT,W,True)
    if tied:
        out=h@W[:,7:33]          # lit avec les colonnes de W (W^T), pas les lignes 7..32
    else:
        out=h@W[7:33].T
    base=(np.bincount(fr.Y,minlength=26)+1)/(len(fr.Y)+26)
    res={}
    for k in gains:
        p=fr.probs(out*k); pr=(p.argmax(1)==fr.YT).mean(); bits=-np.log2(p[np.arange(len(fr.YT)),fr.YT]).mean()
        res[k]=(float(pr),float(bits))
    return res
print('=== 3. lecture apprise (lignes 7..32) vs lecture transposee (colonnes 7..32) — 20 runs fr ===')
for tied in (False,True):
    accs=[]; bits=[]
    for s in range(11,31):
        W=co.get('fr',s)[0]; r=eval_lang(W,tied=tied,gains=(5,))
        accs.append(r[5][0]); bits.append(r[5][1])
    print(('  transposes (W^T)' if tied else '  apprises (W[7:33])'), 'a gain 5 : precision %.3f  bits %.3f'%(np.mean(accs),np.mean(bits)))
# meilleur gain pour la version transposee
for tied in (False,True):
    best=None
    for k in (1,2,3,4,5,6,8,10,14,20):
        acc=[]; bits=[]
        for s in range(11,31):
            r=eval_lang(co.get('fr',s)[0],tied=tied,gains=(k,)); acc.append(r[k][0]); bits.append(r[k][1])
        if best is None or np.mean(acc)>best[1]: best=(k,np.mean(acc),np.mean(bits))
    print(('  W^T' if tied else '  W[7:33]'), 'meilleur gain %d : precision %.3f bits %.3f'%best)
# symetrie de W
W=co.get('fr',11)[0]
print('  symetrie ||W-W^T||/||W|| = %.4f ; cos(W, W^T) = %.4f'%(np.linalg.norm(W-W.T)/np.linalg.norm(W), cos(W.ravel(), W.T.ravel())))
