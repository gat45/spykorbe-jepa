#!/usr/bin/env python3
"""lettres_moe.py 24/12 — le modèle « par lettres » du Bleu : il lit et écrit lettre par lettre (pas de mots en
réserve, pas de table Engram), avec des experts (MoE, un expert par lettre et par couche) faits pour rester en flash
sur la carte et n'être lus que quand le routeur les choisit.

Lien JEPA : en plus de prévoir la lettre suivante, chaque position prévoit le SENS de la suite — la représentation,
par un encodeur cible lent (EMA, sans gradient), des 32 lettres qui viennent (perte cosinus), comme la base JEPA de la
carte prévoit son prochain état latent. Ce qui est appris là, c'est le sens d'un morceau, pas son orthographe.

Lien carte (SNN/JEPA) : une entrée « état » (8 axes latents JEPA + 11 faces + registre + 2 libres = 22) entre par une
porte initialisée à zéro. À l'entraînement ici seul le registre est connu (0 histoires, 1 nos phrases) ; le reste est
à zéro. La carte pourra la remplir ; tant qu'on ne l'a pas appris sur de vrais états, elle ne change rien.

Contre la récitation : nos phrases ne sont vues qu'une fois par passage (pas x 3), mêlées à 2 % ; mesure à la fin de
l'écart entre nos phrases apprises et jamais vues (bits/lettre).

Données : LeCarnet (ODC-BY, déjà téléchargé) + nos textes (prepare.py, même partage apprises/jamais vues que meta.json).
Usage :  python lettres_moe.py --prep            (une fois : écrit H:/memllm/donnees-tiers/lecarnet/tok/lettres_*.u8)
         python lettres_moe.py --minutes 30 --sortie lettres_moe_d192"""
import sys, os, json, math, time, argparse, random
from pathlib import Path
import numpy as np
ICI = Path(__file__).resolve().parent
LC = Path("H:/memllm/donnees-tiers/lecarnet"); TOK = LC / "tok"

def alphabet():
    a = list("abcdefghijklmnopqrstuvwxyz" "ABCDEFGHIJKLMNOPQRSTUVWXYZ" "àâäæçéèêëîïôœùûüÿ" "ÀÂÄÆÇÉÈÊËÎÏÔŒÙÛÜŸ" "0123456789"
             " .,;:!?'\"-()«»…/%&+=*\n")
    return ["\x00"] + a   # 0 : fin de texte ; tout autre signe -> espace
def code(t, idx):
    t = t.replace("’", "'").replace("“", '"').replace("”", '"').replace("—", "-").replace("–", "-").replace("\u00a0", " ")
    return bytes(idx.get(ch, idx[" "]) for ch in t)

def prep(max_lettres=600_000_000, nous_seul=False):
    import pyarrow.parquet as pq
    A = alphabet(); idx = {c: i for i, c in enumerate(A)}
    m = json.load(open(TOK / "meta.json", encoding="utf-8"))
    n = 0
    out = open(TOK / "lettres_train.u8", "wb") if not nous_seul else None
    for f in ([] if nous_seul else  sorted((LC / "data").glob("train-*.parquet"))):
        for b in pq.ParquetFile(f).iter_batches(batch_size=4000, columns=["text"]):
            for t in b.column(0).to_pylist():
                s = code(t, idx) + b"\x00"; out.write(s); n += len(s)
            if n >= max_lettres: break
        if n >= max_lettres: break
    if out: out.close()
    val = pq.read_table(LC / "data/validation-00000-of-00001.parquet").column("text").to_pylist()[:3000]
    open(TOK / "lettres_val.u8", "wb").write(b"".join(code(t, idx) + b"\x00" for t in val))
    # culture du projet : nos phrases (références 80-90-2000, humour, persona) + les 71 fiches de savoir
    # (philosophie, éloquence, biais, paradoxes, raisonnement), une fiche sur cinq tenue à l'écart pour mesurer la récitation
    cartes = json.load(open(ICI.parent / "experts/savoir_philo.json", encoding="utf-8")); random.Random(7).shuffle(cartes)
    fiche = lambda c: f"{c['terme']} : {c['definition']} Par exemple, {c['exemple'][0].lower() + c['exemple'][1:]} {c['usage']}"
    m["nous_tr"] = m["nous_tr"] + [fiche(c) for c in cartes[len(cartes) // 5:]]
    m["nous_test"] = m["nous_test"] + [fiche(c) for c in cartes[:len(cartes) // 5]]
    for k in ("nous_tr", "nous_test"):
        open(TOK / f"lettres_{k}.u8", "wb").write(b"".join(code(t, idx) + b"\x00" for t in m[k]))
    json.dump({"tr": len(m["nous_tr"]), "test": len(m["nous_test"]), "fiches_test": [c["terme"] for c in cartes[:len(cartes) // 5]]},
              open(TOK / "lettres_nous.json", "w", encoding="utf-8"), ensure_ascii=False)
    json.dump({"alphabet": A}, open(TOK / "lettres_meta.json", "w", encoding="utf-8"), ensure_ascii=False)
    print("lettres", n, "alphabet", len(A), flush=True)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--prep", action="store_true"); ap.add_argument("--nous_seul", action="store_true"); ap.add_argument("--minutes", type=float, default=30)
    ap.add_argument("--sortie", default="lettres_moe"); ap.add_argument("--D", type=int, default=192)
    ap.add_argument("--L", type=int, default=4); ap.add_argument("--E", type=int, default=8); ap.add_argument("--F", type=int, default=384)
    ap.add_argument("--T", type=int, default=256); ap.add_argument("--lot", type=int, default=64); ap.add_argument("--lr", type=float, default=2e-3); ap.add_argument("--part_nous", type=float, default=.02)
    a = ap.parse_args()
    if a.prep: return prep(nous_seul=a.nous_seul)
    import torch, torch.nn as nn, torch.nn.functional as Fn
    torch.manual_seed(0); dev = "cuda"
    A = json.load(open(TOK / "lettres_meta.json", encoding="utf-8"))["alphabet"]; V = len(A)
    tr = np.memmap(TOK / "lettres_train.u8", np.uint8, "r"); va = np.fromfile(TOK / "lettres_val.u8", np.uint8)
    ntr = np.fromfile(TOK / "lettres_nous_tr.u8", np.uint8); nte = np.fromfile(TOK / "lettres_nous_test.u8", np.uint8)
    D, L, E, F, T, H, J = a.D, a.L, a.E, a.F, a.T, a.D // 32, 32

    class Moe(nn.Module):   # un expert par lettre (top-1, Switch) ; les experts iront en flash
        def __init__(s):
            super().__init__(); s.r = nn.Linear(D, E, bias=False)
            s.w1 = nn.Parameter(torch.randn(E, D, F) * D ** -.5); s.w2 = nn.Parameter(torch.randn(E, F, D) * F ** -.5 / math.sqrt(2 * L))
        def forward(s, x):
            B, T_, _ = x.shape; xf = x.reshape(-1, D); p = s.r(xf).softmax(-1); g, e = p.max(-1)
            y = torch.zeros_like(xf)
            for k in range(E):
                m = e == k
                if m.any(): y[m] = (Fn.gelu(xf[m] @ s.w1[k]) @ s.w2[k]) * g[m, None]
            frac = torch.bincount(e, minlength=E).float() / e.numel()
            return y.view(B, T_, D), E * (frac * p.mean(0)).sum(), frac
    class Bloc(nn.Module):
        def __init__(s):
            super().__init__(); s.n1 = nn.LayerNorm(D); s.qkv = nn.Linear(D, 3 * D, bias=False); s.o = nn.Linear(D, D, bias=False)
            s.n2 = nn.LayerNorm(D); s.moe = Moe()
        def forward(s, x):
            B, T_, _ = x.shape; q, k, v = s.qkv(s.n1(x)).view(B, T_, 3, H, D // H).permute(2, 0, 3, 1, 4)
            x = x + s.o(Fn.scaled_dot_product_attention(q, k, v, is_causal=True).transpose(1, 2).reshape(B, T_, D))
            y, aux, frac = s.moe(s.n2(x)); return x + y, aux, frac
    class Lettres(nn.Module):
        def __init__(s):
            super().__init__(); s.emb = nn.Embedding(V, D); s.pos = nn.Parameter(torch.zeros(T + J, D))
            s.etat = nn.Linear(22, D, bias=False); s.porte = nn.Parameter(torch.zeros(1))   # carte : JEPA + faces + registre
            s.blocs = nn.ModuleList(Bloc() for _ in range(L)); s.nf = nn.LayerNorm(D); s.sens = nn.Linear(D, D, bias=False)
            nn.init.normal_(s.emb.weight, std=.02)   # sorties liées à l'entrée : sans cela, logits énormes au départ
        def forward(s, x, etat):
            h = s.emb(x) + s.pos[: x.shape[1]] + s.porte * s.etat(etat)[:, None]
            aux = 0; fr = []
            for b in s.blocs: h, a_, f_ = b(h); aux = aux + a_; fr.append(f_)
            h = s.nf(h); return h @ s.emb.weight.T, s.sens(h), h, aux, fr
    m = Lettres().to(dev); cible = Lettres().to(dev); cible.load_state_dict(m.state_dict())
    for p in cible.parameters(): p.requires_grad_(False)
    dense = sum(p.numel() for n, p in m.named_parameters() if ".w1" not in n and ".w2" not in n)
    experts = sum(p.numel() for n, p in m.named_parameters() if ".w1" in n or ".w2" in n)
    print(f"cuda {torch.cuda.get_device_name()} : {dense} paramètres denses + {experts} dans {L}x{E} experts ({experts // (L * E)} chacun) ; alphabet {V}", flush=True)
    opt = torch.optim.AdamW(m.parameters(), lr=a.lr, betas=(.9, .95), weight_decay=.1)
    def lot(src, n, reg):
        i = np.random.randint(0, len(src) - T - J - 1, n); x = np.stack([src[k:k + T + J + 1] for k in i]).astype(np.int64)
        e = torch.zeros(n, 22, device=dev); e[:, 19] = reg
        return torch.from_numpy(x).to(dev), e
    def sens_de(h):   # sens d'un morceau : moyenne des 32 positions suivantes (cible lente)
        c = torch.cumsum(Fn.pad(h, (0, 0, 1, 0)), 1); return (c[:, J:J + T] - c[:, :T]) / J
    t0 = time.time(); pas = 0; fin = a.minutes * 60; journal = []
    while time.time() - t0 < fin:
        fr_t = (time.time() - t0) / fin; lr = a.lr * min(1, pas / 500) * (.1 + .9 * .5 * (1 + math.cos(math.pi * fr_t)))
        for g in opt.param_groups: g["lr"] = lr
        x, e = lot(tr, a.lot, 0.)
        if random.random() < a.part_nous: x, e = lot(ntr, a.lot // 8, 1.)   # nos phrases : rares, une fois
        with torch.autocast("cuda", torch.bfloat16):
            lo, pr, h, aux, _ = m(x[:, :T], e); perte = Fn.cross_entropy(lo.float().reshape(-1, V), x[:, 1:T + 1].reshape(-1))
            with torch.no_grad(): _, _, hc, _, _ = cible(x[:, 1:T + J + 1], e); s = sens_de(hc.float())
            pj = 1 - Fn.cosine_similarity(pr.float(), s, -1).mean()
            tot = perte + .1 * pj + .01 * aux
        opt.zero_grad(set_to_none=True); tot.backward(); torch.nn.utils.clip_grad_norm_(m.parameters(), 1.0); opt.step()
        with torch.no_grad():
            for pc, pm in zip(cible.parameters(), m.parameters()): pc.mul_(.996).add_(pm.detach(), alpha=.004)
        pas += 1
        if pas % 2000 == 0:
            r = {"pas": pas, "minutes": round((time.time() - t0) / 60, 1), "bits_lettre": round(perte.item() / math.log(2), 3), "jepa": round(pj.item(), 3), "lr": round(lr, 5)}
            journal.append(r); print(r, flush=True)
    m.eval()
    @torch.no_grad()
    def bits(src, n=200, reg=0.):
        s = 0; k = 0
        for i in range(0, min(len(src) - T - 1, n * T), T):
            x = torch.from_numpy(src[i:i + T + 1].astype(np.int64))[None].to(dev); e = torch.zeros(1, 22, device=dev); e[:, 19] = reg
            lo, *_ = m(x[:, :T], e); s += Fn.cross_entropy(lo.float()[0], x[0, 1:], reduction="sum").item(); k += T
        return s / k / math.log(2)
    @torch.no_grad()
    def usage():
        x, e = lot(va, 32, 0.); *_, fr = m(x[:, :T], e); return [[round(v, 3) for v in f.tolist()] for f in fr]
    @torch.no_grad()
    def dit(debut, n=300, reg=0., temp=.8):
        idx = {c: i for i, c in enumerate(A)}; x = list(code(debut, idx)); e = torch.zeros(1, 22, device=dev); e[:, 19] = reg
        for _ in range(n):
            lo, *_ = m(torch.tensor([x[-T:]], device=dev), e); p = (lo[0, -1].float() / temp).softmax(-1)
            c = torch.multinomial(p, 1).item()
            if c == 0: break
            x.append(c)
        return "".join(A[c] for c in x)
    res = {"parametres_denses": dense, "parametres_experts": experts, "experts": L * E, "par_expert": experts // (L * E),
           "actifs_par_lettre": dense + experts // E, "D": D, "L": L, "E": E, "F": F, "pas": pas, "minutes": a.minutes,
           "lettres_vues_M": round(pas * a.lot * T / 1e6), "val_bits_lettre": round(bits(va), 3),
           "nous_jamais_vues_bits_lettre": round(bits(nte, reg=1.), 3), "nous_apprises_bits_lettre": round(bits(ntr, reg=1.), 3),
           "usage_experts": usage(), "journal": journal,
           "dit": [dit("Il était une fois"), dit("Le Bleu", reg=1.), dit("En 1985,", reg=1.), dit("Pourquoi le ciel"), dit("Je pense que"), dit("Le doute, c'est", reg=1.), dit("Tu connais la blague", reg=1.)]}
    (ICI / "resultats").mkdir(exist_ok=True)
    json.dump(res, open(ICI / "resultats" / f"{a.sortie}.json", "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    torch.save({"etat": m.state_dict(), "alphabet": A, "args": vars(a)}, TOK / f"{a.sortie}.pt")
    print(json.dumps({k: v for k, v in res.items() if k != "journal"}, ensure_ascii=False, indent=1), flush=True)

if __name__ == "__main__":
    main()
