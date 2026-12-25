#!/usr/bin/env python3
"""Test hors carte : perte bits/lettre des experts LMO1 int4 -> int2 (symetrique 3 ou 4 niveaux).
Lit firmware-bin/lettres.lmo (format LMO1), rejoue lettres_val.u8 en numpy."""
import sys, struct, math, numpy as np
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import lettres_export as LX

LMO = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'firmware-bin/lettres.lmo'
VAL = Path('H:/memllm/donnees-tiers/lecarnet/tok/lettres_val.u8')
d = LMO.read_bytes()
h = struct.unpack('<4sIIIIIIIIIIII', d[:52])
V, D, L, E, F, H, P, nt, taille, crc, la = h[2:]
A = d[64:64 + la].split(b'\0'); A = [x.decode('utf-8') for x in A]; a = {'D': D, 'L': L, 'E': E, 'F': F}
NOMS = ['emb', 'pos', 'etat', 'porte']
for l in range(L):
    b = f'blocs.{l}.'
    NOMS += [b + 'n1', b + 'qkv', b + 'o', b + 'n2', b + 'r']
    for e in range(E):
        NOMS += [f'{b}w1.{e}', f'{b}w2.{e}']
NOMS += ['nf']

def parse(off):
    k, r, c = struct.unpack('<III4x', d[off:off + 16]); off += 16
    if k == 0:
        w = np.frombuffer(d, '<f4', r * c, off).reshape(r, c).copy(); off += 4 * r * c; s = None
    elif k == 1:
        s = np.frombuffer(d, '<f4', r, off).copy(); off += 4 * r
        q = np.frombuffer(d, 'i1', r * c, off).reshape(r, c); off += r * c; w = q.astype(np.float32) * s[:, None]
    elif k == 2:
        s = np.frombuffer(d, '<f4', r, off).copy(); off += 4 * r
        raw = np.frombuffer(d, 'u1', r * c // 2, off).reshape(r, c // 2); off += r * c // 2
        lo = (raw & 15).astype(np.int8); hi = (raw >> 4).astype(np.int8)
        lo[lo > 7] -= 16; hi[hi > 7] -= 16
        q = np.empty((r, c), np.int8); q[:, 0::2] = lo; q[:, 1::2] = hi; w = q.astype(np.float32) * s[:, None]
    else: raise ValueError(k)
    off += (-off) % 16
    return off, k, w

off = 64 + la; off += (-off) % 16
W = {}; TYPES = {}
for n in NOMS:
    off, k, w = parse(off); W[n] = w; TYPES[n] = k
assert off == taille, (off, taille)
print('LMO1', LMO, 'tronc/exps', D, L, E, F, 'tenseurs', len(W), 'types', {k: list(TYPES.values()).count(k) for k in set(TYPES.values())})

def quant2(W, mode):
    W2 = dict(W)
    for n in W:
        if n.endswith(tuple(f'w{c}.{e}' for c in (1, 2) for e in range(E))):
            w = W[n]
            if mode == 'int2_3niv':   # {-s, 0, +s}
                s = np.abs(w).max(1, keepdims=True) + 1e-12
                q = np.clip(np.round(w / s), -1, 1); W2[n] = (q * s).astype(np.float32)
            elif mode == 'int2_4niv': # {-1.5,-0.5,0.5,1.5}s/1.5 (levels -3,-1,1,3)
                s = np.abs(w).max(1, keepdims=True) / 1.5 + 1e-12
                q = np.clip(np.round(w / s), -1.5, 1.5)
                q = np.where(q > 0, np.where(q >= 1, 1.5, .5), np.where(q <= -1, -1.5, -.5))
                W2[n] = (q * s).astype(np.float32)
            elif mode == 'int3':
                s = np.abs(w).max(1, keepdims=True) / 3 + 1e-12
                q = np.clip(np.round(w / s), -3, 3); W2[n] = (q * s).astype(np.float32)
            elif mode == 'int4_ref':
                pass
    return W2

va = np.fromfile(VAL, np.uint8).astype(np.int64); va = va[:256 * 20]
def bits(Wq):
    tot = 0.0; k = 0
    for i in range(0, 256 * 20, 256):
        x = va[i:i + 257]; lo = LX.rejoue([(n, (0, None, Wq[n])) for n in NOMS], a, x[:-1])
        lo = lo - lo.max(-1, keepdims=True); lp = lo - np.log(np.exp(lo).sum(-1, keepdims=True))
        tot += -lp[np.arange(len(x)-1), x[1:1+len(x)-1]].sum(); k += len(x)-1
    return tot / k / math.log(2)

for mode in ['int4_ref', 'int3', 'int2_4niv', 'int2_3niv']:
    Wq = quant2(W, mode); b = bits(Wq)
    print(f'{mode:10s} bits/lettre = {b:.3f}', flush=True)


