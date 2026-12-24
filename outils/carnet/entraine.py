#!/usr/bin/env python3
"""« Carnet » : petit modèle français à nous, taillé pour la 1.75C, même architecture que le moteur de la carte
(transformer_step.c + orbe_engram.c) : pré-LN, ReLU, poids d'entrée et de sortie liés, Engram (trigramme haché) ajouté
avant la dernière normalisation. Seule la taille change : D 128, 4 couches, F 256, contexte 128, 2048 jetons,
table Engram 16384 lignes (2 Mio en flash). Corpus : LeCarnet (ODC-BY) puis, en fin d'entraînement, nos textes.
Mesures : bits par jeton sur la validation LeCarnet et sur nos phrases jamais vues ; bits par caractère pour comparer
avec l'ancien modèle (autre découpage) ; le tout aussi après passage en Q8 comme sur la carte."""
import argparse, json, math, time, random, sys
from pathlib import Path
import numpy as np, torch, torch.nn as nn, torch.nn.functional as F
sys.path.insert(0, "H:/memllm/projects/p4/lang-fr"); sys.dont_write_bytecode = True
import bpe
TOK = Path("H:/memllm/donnees-tiers/lecarnet/tok")
class Carnet(nn.Module):
    def __init__(s, V=2048, D=128, L=4, H=4, Fh=256, T=128, NE=16384):
        super().__init__(); s.V, s.D, s.L, s.H, s.T, s.NE = V, D, L, H, T, NE
        s.wte = nn.Parameter(torch.randn(V, D) * .02); s.wpe = nn.Parameter(torch.randn(T, D) * .01)
        s.ln1 = nn.ModuleList(nn.LayerNorm(D) for _ in range(L)); s.ln2 = nn.ModuleList(nn.LayerNorm(D) for _ in range(L))
        s.qkv = nn.ModuleList(nn.Linear(D, 3 * D, bias=False) for _ in range(L)); s.wo = nn.ModuleList(nn.Linear(D, D, bias=False) for _ in range(L))
        s.w1 = nn.ModuleList(nn.Linear(D, Fh) for _ in range(L)); s.w2 = nn.ModuleList(nn.Linear(Fh, D) for _ in range(L))
        for l in range(L): nn.init.normal_(s.wo[l].weight, std=.02 / math.sqrt(2 * L)); nn.init.normal_(s.w2[l].weight, std=.02 / math.sqrt(2 * L))
        s.table = nn.Parameter(torch.zeros(NE, D)); s.gw = nn.Linear(D, D); s.proj = nn.Linear(D, D, bias=False)
        nn.init.normal_(s.table, std=.02); nn.init.zeros_(s.proj.weight)
        s.lnf = nn.LayerNorm(D)
    def forward(s, ids, engram=True):
        B, n = ids.shape; x = s.wte[ids] + s.wpe[:n]
        for l in range(s.L):
            q, k, v = s.qkv[l](s.ln1[l](x)).view(B, n, 3, s.H, -1).permute(2, 0, 3, 1, 4)
            x = x + s.wo[l](F.scaled_dot_product_attention(q, k, v, is_causal=True).transpose(1, 2).reshape(B, n, -1))
            x = x + s.w2[l](F.relu(s.w1[l](s.ln2[l](x))))
        if engram and n > 2:
            i = ((ids[:, :-2] * 31 + ids[:, 1:-1]) * 31 + ids[:, 2:]) % s.NE; h = x[:, 2:]
            x = torch.cat([x[:, :2], h + s.proj(torch.sigmoid(s.gw(h)) * s.table[i])], 1)
        return s.lnf(x) @ s.wte.T
    def params(s): return sum(p.numel() for n_, p in s.named_parameters() if n_ != "table"), s.table.numel()
def q8(m):
    """comme l'export : une échelle par ligne pour les matrices, une seule pour les vecteurs et la table"""
    q = Carnet(m.V, m.D, m.L, m.H, m.w1[0].out_features, m.T, m.NE).to(next(m.parameters()).device); q.load_state_dict(m.state_dict())
    with torch.no_grad():
        for n_, p in q.named_parameters():
            if p.ndim == 2 and n_ not in ("table",): sc = p.abs().amax(1, keepdim=True).clamp_min(1e-12) / 127
            else: sc = p.abs().max().clamp_min(1e-12) / 127
            p.copy_(torch.round(p / sc).clamp(-127, 127) * sc)
    return q
def lot(a, B, T, g):
    i = torch.randint(0, len(a) - T - 1, (B,), generator=g)
    x = torch.stack([torch.from_numpy(a[j:j + T + 1].astype(np.int64)) for j in i.tolist()]); return x[:, :-1], x[:, 1:]
@torch.no_grad()
def mesure(m, a, T, dev, maxtok=300000):
    m.eval(); s = n = 0
    a = a[:maxtok]
    for j in range(0, len(a) - T - 1, T):
        x = torch.from_numpy(a[j:j + T + 1].astype(np.int64))[None].to(dev)
        with torch.autocast("cuda", torch.bfloat16, enabled=dev == "cuda"): l = m(x[:, :-1]).float()
        s += F.cross_entropy(l[0], x[0, 1:], reduction="sum").item(); n += T
    m.train(); return s / n / math.log(2)
@torch.no_grad()
def par_phrase(m, textes, tok, eos, dev):
    """bits par caractère, chaque phrase seule (début de contexte), comme sur la carte"""
    m.eval(); s = c = 0
    for t in textes:
        ids = eos + bpe.encode(t, tok)
        x = torch.tensor(ids[:m.T + 1])[None].to(dev); l = m(x[:, :-1]).float()
        s += F.cross_entropy(l[0], x[0, 1:], reduction="sum").item(); c += len(t)
    m.train(); return s / c / math.log(2)
@torch.no_grad()
def dit(m, tok, debut, dev, g, n=80):
    m.eval(); ids = bpe.encode(debut, tok)
    for _ in range(n):
        l = m(torch.tensor(ids[-m.T:])[None].to(dev))[0, -1].float()
        for j in set(ids[-24:]): l[j] -= .6
        v, c = l.topk(4); p = torch.softmax(v / .4, 0); ids.append(int(c[torch.multinomial(p.cpu(), 1, generator=g)]))
        t = bpe.decode(ids, tok, errors="replace")
        if "\n\n" in t[len(debut):] or t.count(".") - debut.count(".") >= 3: break
    m.train(); return bpe.decode(ids, tok, errors="replace").split("\n\n")[0].replace("\n", " ")
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--minutes", type=float, default=30); ap.add_argument("--lot", type=int, default=64)
    ap.add_argument("--lr", type=float, default=2e-3); ap.add_argument("--fin_nous", type=float, default=.15); ap.add_argument("--sortie", default="carnet")
    ap.add_argument("--D", type=int, default=128); ap.add_argument("--L", type=int, default=4); ap.add_argument("--F", type=int, default=256)
    a = ap.parse_args(); dev = "cuda" if torch.cuda.is_available() else "cpu"; torch.manual_seed(0); g = torch.Generator().manual_seed(0)
    tok = bpe.load(TOK / "carnet_bpe2048.json"); meta = json.load(open(TOK / "meta.json", encoding="utf-8")); eos = meta["eos"]
    tr = np.memmap(TOK / "train.u16", np.uint16, "r"); va = np.fromfile(TOK / "val.u16", np.uint16); nt = np.fromfile(TOK / "nous_tr.u16", np.uint16)
    m = Carnet(D=a.D, L=a.L, Fh=a.F).to(dev); P, E = m.params(); T = m.T
    print(f"{dev} {torch.cuda.get_device_name(0) if dev=='cuda' else ''} : {P} paramètres denses + {E} dans la table Engram ; {len(tr)/1e6:.0f} M jetons", flush=True)
    dec = [p for n_, p in m.named_parameters() if p.ndim == 2 and n_ not in ("wpe",)]; nodec = [p for n_, p in m.named_parameters() if p.ndim < 2 or n_ == "wpe"]
    opt = torch.optim.AdamW([{"params": dec, "weight_decay": .1}, {"params": nodec, "weight_decay": 0}], lr=a.lr, betas=(.9, .95), fused=dev == "cuda")
    t0 = time.time(); fin = t0 + a.minutes * 60; pas = 0; vu = 0; log = []; dernier = 0
    while True:
        r = (time.time() - t0) / (fin - t0)
        if r >= 1: break
        lr = a.lr * min(1, (pas + 1) / 300) * (.1 + .9 * .5 * (1 + math.cos(math.pi * min(r, 1))))
        for gr in opt.param_groups: gr["lr"] = lr
        x, y = lot(tr, a.lot, T, g)
        if r > 1 - a.fin_nous:   # fin : un quart du lot vient de nos textes
            k = a.lot // 4; xn, yn = lot(nt, k, T, g); x[:k], y[:k] = xn, yn
        x, y = x.to(dev, non_blocking=True), y.to(dev, non_blocking=True)
        with torch.autocast("cuda", torch.bfloat16, enabled=dev == "cuda"): loss = F.cross_entropy(m(x).float().view(-1, m.V), y.reshape(-1))
        opt.zero_grad(set_to_none=True); loss.backward(); torch.nn.utils.clip_grad_norm_(m.parameters(), 1.); opt.step(); pas += 1; vu += x.numel()
        if time.time() - dernier > 120 or pas == 1:
            dernier = time.time(); v = mesure(m, va, T, dev, 100000)
            e = dict(pas=pas, minutes=round((time.time() - t0) / 60, 1), jetons_M=round(vu / 1e6, 1), perte=round(loss.item() / math.log(2), 3), val_bits=round(v, 3), lr=round(lr, 5))
            log.append(e); print(e, flush=True)
    out = Path(__file__).resolve().parent / "resultats"; out.mkdir(exist_ok=True)
    torch.save(m.state_dict(), TOK / f"{a.sortie}.pt")
    q = q8(m); test = meta["nous_test"]; g2 = torch.Generator().manual_seed(1)
    res = dict(parametres_denses=P, table_engram=E, pas=pas, jetons_vus_M=round(vu / 1e6), minutes=a.minutes, lot=a.lot, lr=a.lr, D=a.D, L=a.L, F=a.F,
               val_bits_jeton=round(mesure(m, va, T, dev), 3), val_bits_jeton_q8=round(mesure(q, va, T, dev), 3),
               val_sans_engram=round(mesure(m, va, T, dev) if False else 0, 3),
               nous_jamais_vues_bits_car=round(par_phrase(m, test, tok, eos, dev), 3), nous_jamais_vues_bits_car_q8=round(par_phrase(q, test, tok, eos, dev), 3),
               nous_apprises_bits_car=round(par_phrase(m, meta["nous_tr"][:80], tok, eos, dev), 3), journal=log)
    with torch.no_grad():   # l'Engram sert-il ? même modèle, Engram coupé
        mm = m.eval(); s = n = 0
        for j in range(0, 100000 - T - 1, T):
            xx = torch.from_numpy(va[j:j + T + 1].astype(np.int64))[None].to(dev); s += F.cross_entropy(mm(xx[:, :-1], engram=False).float()[0], xx[0, 1:], reduction="sum").item(); n += T
        res["val_sans_engram"] = round(s / n / math.log(2), 3); m.train()
    res["dit"] = [dit(q, tok, d, dev, g2) for d in ("Il était une fois", "Le Bleu", "En 1985,", "La musique", "Moi, je", "Toi, tu", "Un jour, un petit robot", "Daft Punk")]
    json.dump(res, open(out / f"{a.sortie}.json", "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    print(json.dumps({k: v for k, v in res.items() if k != "journal"}, ensure_ascii=False, indent=1))
if __name__ == "__main__": main()
