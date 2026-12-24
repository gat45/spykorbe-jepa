#!/usr/bin/env python3
"""lettres_export.py 24/12 — exporte le modèle par lettres (lettres_moe.py) pour la carte, et le rejoue en numpy
avec les poids quantifiés, comme le fera le noyau C, pour mesurer ce que coûte la quantification.

Format LMO1 (petit-boutiste), lu en place dans la flash :
  en-tête 64 o : 'LMO1', version, V, D, L, E, F, H, P(positions), n_tenseurs, taille, crc32, alphabet_octets, rsv
  alphabet UTF-8 (lettres séparées par \\0)
  tenseurs, chacun aligné sur 16 o : type (0 f32, 1 int8 par ligne, 2 int4 par ligne), lignes, colonnes,
  puis échelles f32 (une par ligne) et données. Ordre fixe (voir NOMS).
Tronc (embeddings, attention, routeurs) en int8 ; experts en int4 (ils vont en flash, lus seulement si choisis).
Usage : python lettres_export.py <modele.pt> <sortie.bin>"""
import sys, struct, zlib, json, math
from pathlib import Path
import numpy as np, torch

def q8(w):
    s = np.abs(w).max(1) / 127 + 1e-12; return s.astype(np.float32), np.clip(np.round(w / s[:, None]), -127, 127).astype(np.int8)
def q4(w):
    s = np.abs(w).max(1) / 7 + 1e-12; q = np.clip(np.round(w / s[:, None]), -7, 7).astype(np.int8)
    if w.shape[1] % 2: raise ValueError("colonnes impaires")
    p = ((q[:, 0::2] & 15) | ((q[:, 1::2] & 15) << 4)).astype(np.uint8); return s.astype(np.float32), p
def dq(t):
    k, s, d = t
    if k == 0: return d
    if k == 1: return d.astype(np.float32) * s[:, None]
    lo = (d & 15).astype(np.int8); hi = (d >> 4).astype(np.int8); lo[lo > 7] -= 16; hi[hi > 7] -= 16
    q = np.empty((d.shape[0], d.shape[1] * 2), np.float32); q[:, 0::2] = lo; q[:, 1::2] = hi; return q * s[:, None]

def tenseurs(sd, a):
    L, E = a["L"], a["E"]; f = lambda k: sd[k].float().cpu().numpy()
    T = [("emb", 1, f("emb.weight")), ("pos", 1, f("pos")), ("etat", 0, f("etat.weight").T.copy()), ("porte", 0, f("porte")[None])]
    for l in range(L):
        b = f"blocs.{l}."
        T += [(b + "n1", 0, np.stack([f(b + "n1.weight"), f(b + "n1.bias")])), (b + "qkv", 1, f(b + "qkv.weight")), (b + "o", 1, f(b + "o.weight")),
              (b + "n2", 0, np.stack([f(b + "n2.weight"), f(b + "n2.bias")])), (b + "r", 0, f(b + "moe.r.weight"))]
        w1, w2 = f(b + "moe.w1"), f(b + "moe.w2")
        for e in range(E): T += [(f"{b}w1.{e}", 2, w1[e].T.copy()), (f"{b}w2.{e}", 2, w2[e].T.copy())]   # lignes = sorties
    T += [("nf", 0, np.stack([f("nf.weight"), f("nf.bias")]))]
    out = []
    for n, k, w in T:
        w = np.ascontiguousarray(w, np.float32)
        if k == 0: out.append((n, (0, None, w)))
        elif k == 1: s, d = q8(w); out.append((n, (1, s, d)))
        else: s, d = q4(w); out.append((n, (2, s, d)))
    return out

def ecrit(out, A, a, chemin):
    alpha = b"\0".join(c.encode("utf-8") for c in A)
    corps = bytearray(alpha); corps += b"\0" * (-len(corps) % 16)
    for n, (k, s, d) in out:
        r, c = d.shape[0], (d.shape[1] * 2 if k == 2 else d.shape[1])
        corps += struct.pack("<III4x", k, r, c)
        if k: corps += s.tobytes()
        corps += d.tobytes(); corps += b"\0" * (-len(corps) % 16)
    P = out[1][1][2].shape[0]
    tete = struct.pack("<4sIIIIIIIIIIII", b"LMO1", 1, len(A), a["D"], a["L"], a["E"], a["F"], a["D"] // 32, P, len(out), 64 + len(corps),
                       zlib.crc32(bytes(corps)), len(alpha))
    tete += b"\0" * (64 - len(tete))
    open(chemin, "wb").write(tete + corps); return 64 + len(corps)

def rejoue(out, a, x, etat=None):
    """Passe avant numpy avec les poids déquantifiés ; x : lettres (n,), rend logits (n, V)."""
    W = {n: dq(t) for n, t in out}; D, L, E, H = a["D"], a["L"], a["E"], a["D"] // 32
    def ln(h, p): m = h.mean(-1, keepdims=True); v = ((h - m) ** 2).mean(-1, keepdims=True); return (h - m) / np.sqrt(v + 1e-5) * p[0] + p[1]
    gelu = lambda z: 0.5 * z * (1 + erf(z / math.sqrt(2)))
    n = len(x); h = W["emb"][x] + W["pos"][:n]
    if etat is not None: h = h + W["porte"][0, 0] * (etat @ W["etat"])
    msk = np.triu(np.full((n, n), -np.inf), 1)
    for l in range(L):
        b = f"blocs.{l}."; z = ln(h, W[b + "n1"]); qkv = z @ W[b + "qkv"].T
        q, k, v = [qkv[:, i * D:(i + 1) * D].reshape(n, H, D // H).transpose(1, 0, 2) for i in range(3)]
        att = q @ k.transpose(0, 2, 1) / math.sqrt(D // H) + msk; att = np.exp(att - att.max(-1, keepdims=True)); att /= att.sum(-1, keepdims=True)
        h = h + (att @ v).transpose(1, 0, 2).reshape(n, D) @ W[b + "o"].T
        z = ln(h, W[b + "n2"]); p = z @ W[b + "r"].T; p = np.exp(p - p.max(-1, keepdims=True)); p /= p.sum(-1, keepdims=True)
        e = p.argmax(-1); y = np.zeros_like(z)
        for k_ in range(E):
            m = e == k_
            if m.any(): y[m] = (gelu(z[m] @ W[f"{b}w1.{k_}"].T) @ W[f"{b}w2.{k_}"].T) * p[m, k_][:, None]
        h = h + y
    return ln(h, W["nf"]) @ W["emb"].T

def erf(z):   # approximation d'Abramowitz-Stegun 7.1.26 (|erreur| < 1,5e-7), comme le fera le C
    s = np.sign(z); z = np.abs(z); t = 1 / (1 + 0.3275911 * z)
    return s * (1 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496735) * t + 0.254829592) * t * np.exp(-z * z))

if __name__ == "__main__":
    ck = torch.load(sys.argv[1], map_location="cpu"); a = ck["args"]; A = ck["alphabet"]
    out = tenseurs(ck["etat"], a); n = ecrit(out, A, a, sys.argv[2])
    tron = sum(d.nbytes + (s.nbytes if s is not None else 0) for nm, (k, s, d) in out if k != 2)
    exp_ = sum(d.nbytes + s.nbytes for nm, (k, s, d) in out if k == 2)
    print(f"{sys.argv[2]} : {n} octets ({n/2**20:.2f} Mio) ; tronc {tron} o, experts {exp_} o ({a['L']*a['E']} x {exp_//(a['L']*a['E'])} o)")
    TOK = Path("H:/memllm/donnees-tiers/lecarnet/tok"); va = np.fromfile(TOK / "lettres_val.u8", np.uint8).astype(np.int64)
    # même passage en float32 sans quantification, pour comparer
    brut = [(nm, (0, None, dq(t))) for nm, t in out]
    tot_q = tot_f = k = 0
    for i in range(0, 20 * 256, 256):
        x = va[i:i + 257]
        for o, acc in ((out, "q"), (brut, "f")):
            lo = rejoue(o, a, x[:-1]); lo = lo - lo.max(-1, keepdims=True); lp = lo - np.log(np.exp(lo).sum(-1, keepdims=True))
            v = -lp[np.arange(256), x[1:]].sum()
            if acc == "q": tot_q += v
            else: tot_f += v
        k += 256
    print(json.dumps({"bits_lettre_float": round(tot_f / k / math.log(2), 3), "bits_lettre_quantifie": round(tot_q / k / math.log(2), 3), "lettres": k}))
