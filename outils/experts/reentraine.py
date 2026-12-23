#!/usr/bin/env python3
"""Affine le LLM (Transformer + Engram, repris des exports Q8) sur les répliques des deux registres et la prose
des documents du projet. Mesure honnête : textes de test jamais vus, regroupés par ressemblance pour qu'une
quasi-copie ne soit pas des deux côtés ; l'arrêt est choisi sur la validation, pas sur le test ; le tout après
requantification Q8, comme sur la carte. Trois tirages. N'écrase rien : écrit seulement --sortie (JSON).
Les fichiers P4 (tokenizer, récits) sont lus, jamais modifiés."""
import argparse, json, math, random, re, sys, time
from pathlib import Path
import numpy as np, torch, torch.nn.functional as F
ICI = Path(__file__).resolve().parent
P4 = Path(r"H:/memllm/projects/p4/lang-fr"); sys.path.insert(0, str(P4)); sys.dont_write_bytecode = True
import bpe, corpus_full as cf, train_engram_p4 as te
FW = ICI.parents[1] / "projet/firmware/esp32s3-175/firmware-deux-personnalites/firmware/main"
T = 64

def repliques():
    s = (FW / "persona.h").read_text(encoding="utf-8") + (FW / "bleu.c").read_text(encoding="utf-8").split("proposals[3][3][3]")[1].split("};")[0]
    v = [x for x in re.findall(r'"((?:[^"\\]|\\.)*)"', s) if len(x) > 40 and " " in x]
    return list(dict.fromkeys(x.replace("’", "'") for x in v))
def prose():
    out = []
    for f in sorted((ICI.parents[1] / "docs").glob("*.md")) + sorted((ICI.parents[1] / "mesures").glob("*.md")):
        for p in re.split(r"\n\s*\n", f.read_text(encoding="utf-8", errors="ignore")):
            p = re.sub(r"[*`#>|]", "", " ".join(p.split())).replace("’", "'")
            if len(p) > 80 and sum(c.isalpha() or c in " ,.'" for c in p) / len(p) > .9: out.append(p)
    return list(dict.fromkeys(out))
def groupes(txt):
    """rassemble les textes qui partagent au moins 25 % de leurs trigrammes de mots"""
    tri = [set(zip(*(w := re.findall(r"\w+", t.lower()),) + (w[1:], w[2:]))) for t in txt]
    g = list(range(len(txt)))
    def r(i):
        while g[i] != i: i = g[i]
        return i
    for i in range(len(txt)):
        for j in range(i):
            if tri[i] and tri[j] and len(tri[i] & tri[j]) / min(len(tri[i]), len(tri[j])) > .25: g[r(i)] = r(j)
    d = {}
    for i in range(len(txt)): d.setdefault(r(i), []).append(txt[i])
    return list(d.values())
def coupe(txt, seed):
    g = groupes(txt); random.Random(seed).shuffle(g); n = len(g); a, b = int(.6 * n), int(.75 * n)
    return [sum(g[x:y], []) for x, y in ((0, a), (a, b), (b, n))]

class M:
    def __init__(s, P, E, hd):
        s.p = {k: torch.tensor(np.array(v), dtype=torch.float32, requires_grad=True) for k, v in {**P, **E}.items()}; s.hd = hd
    def ln(s, x, g, b): return (x - x.mean(-1, keepdim=True)) * torch.rsqrt(x.var(-1, unbiased=False, keepdim=True) + 1e-5) * g + b
    def __call__(s, ids):
        p, (B, n) = s.p, ids.shape; x = p["wte"][ids] + p["wpe"][:n]
        for l in range(3):
            h = s.ln(x, p[f"ln1g_{l}"], p[f"ln1b_{l}"]); f = lambda k: (h @ p[f"{k}_{l}"]).view(B, n, -1, s.hd).transpose(1, 2)
            x = x + F.scaled_dot_product_attention(f("Wq"), f("Wk"), f("Wv"), is_causal=True).transpose(1, 2).reshape(B, n, -1) @ p[f"Wo_{l}"]
            x = x + F.relu(s.ln(x, p[f"ln2g_{l}"], p[f"ln2b_{l}"]) @ p[f"W1_{l}"] + p[f"b1_{l}"]) @ p[f"W2_{l}"] + p[f"b2_{l}"]
        if n > 2:
            i = ((ids[:, :-2] * 31 + ids[:, 1:-1]) * 31 + ids[:, 2:]) % 4096; h = x[:, 2:]
            e = (torch.sigmoid(h @ p["gate_W"] + p["gate_b"]) * p["engram_table"][i]) @ p["proj"]
            x = torch.cat([x[:, :2], h + e], 1)
        return s.ln(x, p["lnfg"], p["lnfb"]) @ p["wte"].T
    def q8(s):
        """échelles comme les exports : par ligne pour les matrices, une seule pour les vecteurs et l'Engram"""
        q = M.__new__(M); q.hd = s.hd; q.p = {}
        for k, v in s.p.items():
            v = v.detach(); m = v.abs().amax(1, keepdim=True) if v.ndim == 2 and k not in ("engram_table", "gate_W", "proj") else v.abs().max()
            sc = m.clamp_min(1e-12) / 127; q.p[k] = torch.round(v / sc).clamp(-127, 127) * sc
        return q
def morceaux(txt, tok, lot=T + 1):
    """un texte = une séquence ; les longs sont découpés"""
    o = []
    for t in txt:
        ids = bpe.encode(t, tok)
        o += [ids[i:i + lot] for i in range(0, max(1, len(ids) - 1), T) if len(ids[i:i + lot]) > 1]
    return o
def lot(seqs):
    n = max(map(len, seqs)); a = torch.full((len(seqs), n), -100)
    for i, q in enumerate(seqs): a[i, :len(q)] = torch.tensor(q)
    return a[:, :-1].clamp_min(0), a[:, 1:]
@torch.no_grad()
def bits(m, seqs):
    s = n = 0
    for i in range(0, len(seqs), 32):
        x, y = lot(seqs[i:i + 32]); s += F.cross_entropy(m(x).transpose(1, 2), y, ignore_index=-100, reduction="sum").item(); n += (y >= 0).sum().item()
    return s / n / math.log(2)
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--sortie", type=Path); ap.add_argument("--pas", type=int, default=400)
    ap.add_argument("--lr", type=float, default=3e-4); ap.add_argument("--tirages", type=int, default=3); ap.add_argument("--fils", type=int, default=6)
    a = ap.parse_args(); torch.set_num_threads(a.fils)
    P, meta, _ = te.load_transformer_header(ICI / "transformer_q8.h"); d = np.load(P4 / "artifacts/engram_p4.npz", allow_pickle=True)
    E = {k: d[k] for k in ("engram_table", "gate_W", "gate_b", "proj")}; tok = bpe.load(te.TOKENIZER)
    recits, _ = cf.load_full(); rtr, rte = cf.split_full(recits); rte = morceaux(rte[:60], tok); rtr = morceaux(rtr[:300], tok)
    R, D = repliques(), prose(); print(f"{len(R)} repliques, {len(D)} paragraphes de documents", flush=True); res = []
    for seed in range(a.tirages):
        torch.manual_seed(seed); rnd = random.Random(seed); t0 = time.time()
        r, dd = coupe(R, seed), coupe(D, seed); S = [[morceaux(x, tok) for x in c] for c in (r, dd)]
        m = M(P, E, meta["HD"]); av = m.q8(); g = lambda m: [round(bits(m, q), 3) for q in (S[0][2], S[1][2], rte)]
        avant = g(av); best = (1e9, 0, None); opt = torch.optim.AdamW(m.p.values(), lr=a.lr, weight_decay=.01)
        for pas in range(a.pas + 1):
            if pas % 25 == 0:
                q = m.q8(); v = bits(q, S[0][1]) + .5 * bits(q, S[1][1])
                if v < best[0]: best = (v, pas, q)
                elif pas - best[1] >= 100: break
            x, y = lot(rnd.choices(S[0][0], k=8) + rnd.choices(S[1][0], k=12) + rnd.choices(rtr, k=12))
            loss = F.cross_entropy(m(x).transpose(1, 2), y, ignore_index=-100); opt.zero_grad(); loss.backward()
            torch.nn.utils.clip_grad_norm_(m.p.values(), 1.); opt.step()
        ap_ = g(best[2]); res.append(dict(tirage=seed, avant=avant, apres=ap_, arret=best[1]))
        print(f"tirage {seed} (arret au pas {best[1]}, {time.time()-t0:.0f} s) bits/jeton [repliques, documents, recits] avant={avant} apres={ap_}", flush=True)
        q = best[2]
        for deb in ("Hé le Bleu", "Souhaitez-vous", "Muse"):
            for nom, mm in (("avant", av), ("apres", q)):
                ids = bpe.encode(deb, tok)
                with torch.no_grad():
                    for _ in range(24): ids.append(int(mm(torch.tensor([ids]))[0, -1].argmax()))
                print(f"   {nom}: {bpe.decode(ids, tok, errors='replace')!r}", flush=True)
    if a.sortie: a.sortie.write_text(json.dumps(res, indent=1), encoding="utf-8")
if __name__ == "__main__": main()
