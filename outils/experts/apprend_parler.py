#!/usr/bin/env python3
"""apprend_parler.py 24/12 — apprendre à parler, comprendre et raisonner au LLM local SANS toucher
au Transformer Q8 figé et SANS histoires pour enfants.

Socle figé : Transformer P4 327 k Q8 + Engram Q8 (mêmes poids que la carte).
Adaptateurs ajoutés APRÈS le socle (PSRAM) :
  b[V], U[D,R]xW[R,V]  : biais + correction de sortie de rang R (tournures, style, réponses apprises) ;
  C[22,Rc]xWc[Rc,V]    : conditionnement par un état 22 dims (8 JEPA + 11 faces SNN + surprise + skill + potentiel).
Corpus (français, sans TinyStories) :
  - outils/experts/savoir_philo.json : philosophie, éloquence, biais, paradoxes, raisonnement (Q/R + usage) ;
  - firmware/main/refs_annees.h : les références comiques/musique 80-90-2000 définies par le propriétaire ;
  - dialogues français CATIE (apprendre à parler) ;
  - répliques du répertoire/persona (style des deux registres).
Évaluation : bits/jeton sur chaque groupe tenu à l'écart (savoir, références, dialogues) + contexte permuté.
Sortie JSON/npz ; aucun poids dans le firmware sans validation carte.
"""
import argparse, json, math, random, re, sys, time
from pathlib import Path
import numpy as np, torch, torch.nn.functional as F

HERE = Path(__file__).resolve().parent
FW = HERE.parents[1] / 'firmware'
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import reentraine as R
import bpe, train_engram_p4 as te

CTX = 22

class Parle(torch.nn.Module):
    def __init__(self, base_p, hd, rang=16, rc=8, ctx_dim=CTX):
        super().__init__()
        self.hd = hd
        self.p = {k: v.detach().clone().requires_grad_(False) for k, v in base_p.items()}
        D = self.p['wte'].shape[1]; V = self.p['wte'].shape[0]
        self.D, self.V = D, V
        self.b = torch.nn.Parameter(torch.zeros(V))
        self.U = torch.nn.Parameter(torch.randn(D, rang, generator=torch.Generator().manual_seed(1234)) * .01)
        self.W = torch.nn.Parameter(torch.zeros(rang, V))
        self.Wctx = torch.nn.Parameter(torch.zeros(ctx_dim, V))
    def ln(self, x, g, b): return (x - x.mean(-1, keepdim=True)) * torch.rsqrt(x.var(-1, unbiased=False, keepdim=True) + 1e-5) * g + b
    def features(self, ids):
        p = self.p; B, n = ids.shape; x = p['wte'][ids] + p['wpe'][:n]
        for l in range(3):
            h = self.ln(x, p[f'ln1g_{l}'], p[f'ln1b_{l}'])
            f = lambda k: (h @ p[f'{k}_{l}']).view(B, n, -1, self.hd).transpose(1, 2)
            x = x + F.scaled_dot_product_attention(f('Wq'), f('Wk'), f('Wv'), is_causal=True).transpose(1, 2).reshape(B, n, -1) @ p[f'Wo_{l}']
            x = x + F.relu(self.ln(x, p[f'ln2g_{l}'], p[f'ln2b_{l}']) @ p[f'W1_{l}'] + p[f'b1_{l}']) @ p[f'W2_{l}'] + p[f'b2_{l}']
        if n > 2:
            i = ((ids[:, :-2] * 31 + ids[:, 1:-1]) * 31 + ids[:, 2:]) % 4096; h = x[:, 2:]
            e = (torch.sigmoid(h @ p['gate_W'] + p['gate_b']) * p['engram_table'][i]) @ p['proj']
            x = torch.cat([x[:, :2], h + e], 1)
        return self.ln(x, p['lnfg'], p['lnfb'])
    def forward(self, ids, ctx=None):
        feat = self.features(ids)
        logits = feat @ self.p['wte'].T + self.b + (feat @ self.U) @ self.W
        if ctx is not None:
            logits = logits + (ctx @ self.Wctx)[:, None, :]
        return logits

def lot(seqs):
    n = max(map(len, seqs)); a = torch.full((len(seqs), n), -100)
    for i, q in enumerate(seqs): a[i, :len(q)] = torch.tensor(q)
    return a[:, :-1].clamp_min(0), a[:, 1:]

@torch.no_grad()
def bits(m, seqs, ctxs=None):
    s = n = 0
    for i in range(0, len(seqs), 12):
        q = seqs[i:i + 12]; x, y = lot(q)
        c = None if ctxs is None else torch.tensor(np.array(ctxs[i:i + 12]), dtype=torch.float32)
        l = m.forward(x, c)
        s += F.cross_entropy(l.transpose(1, 2), y, ignore_index=-100, reduction='sum').item()
        n += (y >= 0).sum().item()
    return s / max(1, n) / math.log(2)

def etat_texte(t, groupe, cat=''):
    """État 22 dims DÉTERMINISTE dérivé de la catégorie et du texte (DÉMONSTRATEUR du format).
    Sur carte : 8 dims = latent JEPA (bleu_jepa), 11 = taux des faces SNN, 3 = surprise, skill, potentiel.
    À remplacer par les mesures réelles (logs carte) quand elles seront collectées."""
    import hashlib
    low = t.lower(); words = low.replace('\n', ' ').split(); L = max(1, len(t))
    q = low.count('?') / max(1, low.count('?') + low.count('.') + low.count('!')) if any(c in low for c in '?!.') else 0
    ex = min(1., low.count('!') / max(1, len(words)) * 8)
    wl = min(1., sum(len(w) for w in words) / max(1, len(words)) / 8)
    h = hashlib.md5((cat or groupe).encode('utf-8')).digest()
    j = np.array([((h[k] / 255.0) * 2 - 1) for k in range(8)], dtype=np.float32)
    face = np.array([(h[8 + (k % 8)] / 255.0) for k in range(11)], dtype=np.float32); face = face / max(1e-6, face.sum())
    return np.concatenate([j, face.astype(np.float32), [min(1., len(words) / 40), 0.5, min(1., len(t) / 400)]]).astype(np.float32)

def chunks(t, tok, T=48):
    ids = bpe.encode(t, tok)
    if len(ids) < 4: return []
    if len(ids) <= T + 1: return [ids]
    return [ids[i:i + T + 1] for i in range(0, len(ids) - 1, T) if len(ids[i:i + T + 1]) > 3]

def corpus():
    """Texte français : savoir (philo/éloquence/biais/paradoxes/raisonnement), références définies, dialogues, répliques.
    Chaque entrée = (texte, groupe, item_id, catégorie) ; le split se fait par item_id (pas de fuite entre paraphrases)."""
    out = []
    H = json.loads((HERE / 'savoir_philo.json').read_text(encoding='utf-8'))
    for i, x in enumerate(H):
        item = f"savoir:{i}"
        # même question, deux registres conditionnés par l'état (8 dims JEPA factices encodent le registre)
        for reg, rtxt in (('bleu', f"Réponse : {x['terme']} ? Facile : {x['definition']} Exemple : {x['exemple']}. Et pour t'en servir : {x['usage']}"),
                          ('spykorbe', f"Réponse : {x['categorie']} — {x['terme']} : {x['definition']} Exemple : {x['exemple']} Usage : {x['usage']}")):
            cat = f"{x['categorie']}|{reg}"
            out.append((f"Question : {x['terme']}\n{rtxt}", 'savoir', item, cat))
    try:
        src = (FW / 'main/refs_annees.h').read_text(encoding='utf-8')
        pat = re.compile(r'\{(\d+),\s*(\d+),\s*AIG_(\w+),\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\}')
        for i, (g, d, hum, fait, vanne) in enumerate(pat.findall(src)):
            fam = ('comiques' if g == '0' else 'musique') + ' ' + ('2000' if d == '0' else d)
            item = f"ref:{i}"; cat = f"ref-{fam}"
            out.append((f"Question : une référence {fam} ?\nRéponse : {fait} {vanne}", 'refs', item, cat))
            out.append((f"Référence {fam} ({hum.lower()}) : {fait}\nVanne : {vanne}", 'refs', item, cat))
    except Exception as ex:
        print('refs non lues:', ex, flush=True)
    try:
        for fn in ('main/repertoire.h', 'main/persona.h'):
            src = (FW / fn).read_text(encoding='utf-8')
            for i, m in enumerate(re.finditer(r'"((?:[^"\\]|\\.)*)"', src)):
                t = m.group(1).replace('\\"', '"').replace("\\'", "'")
                if len(t) >= 28 and ' ' in t and '%' not in t and '{' not in t:
                    out.append(('Réplique : ' + t, 'style', f"style:{fn}:{i}", 'style'))
    except Exception as ex:
        print('répliques non lues:', ex, flush=True)
    try:
        sys.path.insert(0, str(R.P4))
        import corpus_dialogue as cd
        dial, _ = cd.load_dialogues()
        for i, t in enumerate(dial): out.append((t, 'dialogue', f"dialogue:{i}", 'dialogue'))
    except Exception as ex:
        print('dialogues CATIE indisponibles:', ex, flush=True)
    return out

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pas', type=int, default=120); ap.add_argument('--lr', type=float, default=1e-3)
    ap.add_argument('--rang', type=int, default=16); ap.add_argument('--ctx', choices=['on', 'off'], default='on')
    ap.add_argument('--graine', type=int, default=0); ap.add_argument('--sortie', type=Path, default=None)
    ap.add_argument('--poids', type=Path, default=None); ap.add_argument('--eval', type=int, default=80)
    a = ap.parse_args()
    torch.manual_seed(a.graine); np.random.seed(a.graine); random.seed(a.graine); torch.set_num_threads(2)
    P, meta, _ = te.load_transformer_header(HERE / 'transformer_q8.h')
    d = np.load(R.P4 / 'artifacts/engram_p4.npz', allow_pickle=True)
    E = {k: d[k] for k in ('engram_table', 'gate_W', 'gate_b', 'proj')}
    tok = bpe.load(te.TOKENIZER)
    base = R.M(P, E, meta['HD']).q8()
    m = Parle(base.p, meta['HD'], rang=a.rang)
    print('socle Q8', sum(v.numel() for v in m.p.values()), 'figés +', sum(x.numel() for x in (m.U, m.W, m.b, m.Wctx)), 'adaptateur', flush=True)
    data = corpus()
    rnd = random.Random(7)
    by = {}
    for t, g, item, cat in data: by.setdefault(g, []).append((t, item, cat))
    tr, tests_by, n_items = [], {}, {}
    for g, arr in by.items():
        items = sorted(set(x[1] for x in arr)); rnd.shuffle(items); nt = max(6, len(items) // 6)
        te_items = set(items[:nt]); n_items[g] = (len(items), len(te_items))
        tests_by[g] = []
        for t, item, cat in arr:
            cs = chunks(t, tok)
            if item in te_items:
                tests_by[g] += [(c, etat_texte(t, g, cat)) for c in cs]
            else:
                for c in cs: tr.append((c, etat_texte(t, g, cat), g))
        tests_by[g] = tests_by[g][:a.eval]
    print('items (total/test):', n_items, 'séquences train', len(tr), 'test', {g: len(v) for g, v in tests_by.items()}, flush=True)
    # équilibre : un peu de chaque groupe à chaque pas
    pools = {}
    for c, e, g in tr: pools.setdefault(g, []).append((c, e))
    def echantillon(k):
        gs = list(pools); qs = []
        for i in range(k):
            g = gs[i % len(gs)]; qs.append(rnd.choice(pools[g]))
        return qs
    m.eval(); hist = []
    def eval_all(tag=''):
        r = {}
        for g, arr in tests_by.items():
            if not arr: continue
            r[g] = bits(m, [x[0] for x in arr], [x[1] for x in arr])
        if 'savoir' in tests_by and tests_by['savoir'] and a.ctx == 'on':
            arr = tests_by['savoir']
            if len(arr) > 1:
                order = list(range(len(arr)))
                random.Random(719).shuffle(order)
                perm = dict(zip(order, order[1:] + order[:1]))
                sh = [arr[perm[i]][1] for i in range(len(arr))]
                r['savoir_ctx_permute'] = bits(m, [x[0] for x in arr], sh)
        return r
    r0 = eval_all('avant'); print('avant', {k: round(v, 3) for k, v in r0.items()}, flush=True)
    if a.ctx == 'off': m.Wctx.requires_grad_(False)
    params = [x for x in (m.b, m.U, m.W, m.Wctx) if x.requires_grad]
    opt = torch.optim.AdamW(params, lr=a.lr, weight_decay=.01)
    t0 = time.time()
    for pas in range(a.pas + 1):
        if pas % 20 == 0:
            m.eval(); r = eval_all(); hist.append({'pas': pas, **{k: round(v, 4) for k, v in r.items()}})
            print(f'pas {pas:3d} ' + ' '.join(f'{k}={v:.3f}' for k, v in r.items()) + f' | {time.time()-t0:.0f}s', flush=True)
        if pas == a.pas: break
        m.train(); qs = echantillon(8)
        x, y = lot([q[0] for q in qs])
        ctxs = torch.tensor(np.array([q[1] for q in qs]), dtype=torch.float32) if a.ctx == 'on' else None
        l = m.forward(x, ctxs)
        loss = F.cross_entropy(l.transpose(1, 2), y, ignore_index=-100)
        opt.zero_grad(); loss.backward(); torch.nn.utils.clip_grad_norm_(params, 1.0); opt.step()
    res = {'graine': a.graine, 'pas': a.pas, 'lr': a.lr, 'rang': a.rang, 'ctx': a.ctx, 'groupes': {g: len(v) for g, v in by.items()},
           'avant': {k: round(v, 4) for k, v in r0.items()}, 'items': n_items, 'norme_Wctx': round(float(m.Wctx.detach().norm()), 4), 'historique': hist, 'secondes': round(time.time() - t0, 1)}
    if a.sortie: a.sortie.write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding='utf-8')
    if a.poids:
        np.savez(a.poids, b=m.b.detach().numpy(), U=m.U.detach().numpy(), W=m.W.detach().numpy(), Wctx=m.Wctx.detach().numpy())
    print('fini', res['secondes'], 's', flush=True)

if __name__ == '__main__': main()
