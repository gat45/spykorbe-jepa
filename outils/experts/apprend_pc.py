"""Apprentissage en ligne, une phrase à la fois, comme sur la carte : le transformer reste figé (Q8), seules changent des pièces
placées APRES lui (lignes Engram, biais de sortie, petit adaptateur) : pas de rétropropagation dans les couches."""
import sys,random,math,time,re
sys.dont_write_bytecode=True
O='H:/memllm/spykorbe-orbe-s3/orbe-muse-s3-claude/outils/experts/'; sys.path.insert(0,O)
import reentraine as R, numpy as np, torch, torch.nn.functional as F
from pathlib import Path
import bpe, train_engram_p4 as te, corpus_full as cf
torch.set_num_threads(2)
FW=R.FW
def chaines(f,mini=25):
    s=(FW/f).read_text(encoding='utf-8'); v=[x.replace('\\"','"') for x in re.findall(r'"((?:[^"\\]|\\.)*)"',s)]
    return [x.replace('’',"'") for x in v if len(x)>=mini and ' ' in x and '%' not in x]
P,meta,_=te.load_transformer_header(R.ICI/'transformer_q8.h'); d=np.load(R.P4/'artifacts/engram_p4.npz',allow_pickle=True)
E={k:d[k] for k in('engram_table','gate_W','gate_b','proj')}; tok=bpe.load(te.TOKENIZER)
base=R.M(P,E,meta['HD']).q8(); D=base.p['wte'].shape[1]; V=base.p['wte'].shape[0]
print('dims',{k:tuple(v.shape) for k,v in base.p.items() if k in('wte','wpe','engram_table','proj','lnfg')},'parametres',sum(v.numel() for v in base.p.values()))
refs=chaines('refs_annees.h'); pairs=[a+' '+b for a,b in zip(refs[:144:2],refs[1:144:2])]
txt=list(dict.fromkeys(pairs+chaines('repertoire.h')+chaines('cult_jokes.h')+R.repliques()))
print(len(pairs),'references,',len(txt),'phrases en tout,',sum(len(bpe.encode(t,tok)) for t in txt),'jetons')
rec,_=cf.load_full(); rte=R.morceaux(cf.split_full(rec)[1][:40],tok)
@torch.no_grad()
def avant_engram(ids):
    p=base.p;n=ids.shape[1];x=p['wte'][ids]+p['wpe'][:n]
    for l in range(3):
        h=base.ln(x,p[f'ln1g_{l}'],p[f'ln1b_{l}']);f=lambda k:(h@p[f'{k}_{l}']).view(1,n,-1,base.hd).transpose(1,2)
        x=x+F.scaled_dot_product_attention(f('Wq'),f('Wk'),f('Wv'),is_causal=True).transpose(1,2).reshape(1,n,-1)@p[f'Wo_{l}']
        x=x+F.relu(base.ln(x,p[f'ln2g_{l}'],p[f'ln2b_{l}'])@p[f'W1_{l}']+p[f'b1_{l}'])@p[f'W2_{l}']+p[f'b2_{l}']
    return x[0]
def idx(i): return ((i[:-2]*31+i[1:-1])*31+i[2:])%4096
class A:
    def __init__(s,mode,r=8):
        s.mode=mode; g=torch.Generator().manual_seed(0)
        s.t=torch.zeros_like(base.p['engram_table']).requires_grad_('E' in mode); s.b=torch.zeros(V,requires_grad='b' in mode)
        s.U=(torch.randn(D,r,generator=g)*.05).requires_grad_('L' in mode); s.W=torch.zeros(r,V,requires_grad='L' in mode)
    def par(s): return [x for x in(s.t,s.b,s.U,s.W) if x.requires_grad]
    def __call__(s,ids,x):
        p=base.p;n=len(ids)
        if n>2:
            h=x[2:]; e=(torch.sigmoid(h@p['gate_W']+p['gate_b'])*(p['engram_table']+s.t)[idx(ids)])@p['proj']; x=torch.cat([x[:2],h+e])
        f=base.ln(x,p['lnfg'],p['lnfb']); return f@p['wte'].T+s.b+(f@s.U)@s.W
def prep(T): return [(i,avant_engram(i[None,:-1])) for i in (torch.tensor(q) for q in R.morceaux(T,tok) if len(q)>=4)]
@torch.no_grad()
def bits(m,S): 
    s=n=0
    for i,x in S: s+=F.cross_entropy(m(i[:-1],x),i[1:],reduction='sum').item(); n+=len(i)-1
    return s/n/math.log(2)
def dit(m,deb,g=None,temp=0.):
    ids=bpe.encode(deb,tok)
    with torch.no_grad():
        while len(ids)<56:
            i=torch.tensor(ids); l=m(i,avant_engram(i[None]))[-1]
            j=int(l.argmax()) if not temp else int(torch.multinomial(torch.softmax(l/temp,0),1,generator=g)); ids.append(j)
            if bpe.decode(ids,tok,errors='replace')[-1] in '.!?' and len(ids)>14: break
    return bpe.decode(ids,tok,errors='replace')
if __name__=='__main__':
    SR=[(torch.tensor(q),avant_engram(torch.tensor(q)[None,:-1])) for q in rte[:80]]
    for mode,lr in((sys.argv[1],float(x)) for x in sys.argv[2:]):
        res=[];t0=time.time()
        for seed in range(3):
            tr,_,ho=R.coupe(txt,seed); m=A(mode); a0=(bits(m,prep(ho)),bits(m,SR)); Tr=prep(tr); rnd=random.Random(seed); rnd.shuffle(Tr)
            opt=torch.optim.Adagrad(m.par(),lr=lr); vus=[]; av=[]   # en ligne : mesurée avant d'être apprise, puis 4 pas + 2 rappels
            for q in Tr:
                av.append(bits(m,[q])); vus.append(q)
                for i,x in [q]*4+rnd.choices(vus,k=2):
                    loss=F.cross_entropy(m(i[:-1],x),i[1:]); opt.zero_grad(); loss.backward(); opt.step()
            k=len(av)//4; res.append((a0[0],bits(m,prep(ho)),a0[1],bits(m,SR),bits(m,Tr),sum(av[:k])/k,sum(av[-k:])/k))
        r=np.mean(res,0); print(f"{mode:4} lr={lr}: jamais vues {r[0]:.2f}->{r[1]:.2f} | recits {r[2]:.2f}->{r[3]:.2f} | apprises ->{r[4]:.2f} | avant lecon, 1er quart {r[5]:.2f} dernier {r[6]:.2f}  ({time.time()-t0:.0f}s) gains {[round(x[0]-x[1],2) for x in res]}",flush=True)
        if 1:
            for deb in('En 1985,','La musique','Hé le Bleu','Toi,'): print('    ',repr(dit(m,deb)),flush=True)
