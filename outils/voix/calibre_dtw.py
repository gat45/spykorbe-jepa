#!/usr/bin/env python3
"""calibre_dtw.py 24/12 — écoute par enrôlement (même locuteur), référence PC de main/ecoute.c (car_dtw, dtw).
Enrôlement : 2 répétitions par demande (synthèses à length_scale 0,8 et 1,0) ; test : la 3e (1,2), propre puis abîmée
(entraine_ecoute.abime : bruit 3-35 dB, écho, micro, +-12 % de hauteur) ; et les distances des phrases quelconques
(seuil de refus). Lit le cache de synthèses d'entraine_ecoute.py (ECOUTE_CACHE).
Mesure du 24/12 : Siwis 22/22 propre, 10/22 abîmé ; Gilles 16/16 propre, 10/16 abîmé ; 2 répétitions à 5,6-6,1 l'une de
l'autre, phrase quelconque à >= 10,9 de la plus proche demande -> seuil = 1,6 x l'écart médian entre répétitions.
Usage : python calibre_dtw.py DOSSIER_MODELES   (dans le dossier du cache)"""
import sys, pickle, os
from pathlib import Path
sys.argv = [sys.argv[0], sys.argv[1] if len(sys.argv) > 1 else '.', 'x.bin', 'x.json']
sys.path.insert(0, str(Path(__file__).parent))
import numpy as np
import entraine_ecoute as e, ecoute_commun as ec

def car_dtw(x):
    """Comme ecoute.c car_dtw : parole rognée, log-mel 40 moins sa moyenne, bandes par paires, une trame sur deux."""
    d, f = e.actif(x); x = x[max(0, d - 800):f + 800]
    lm = ec.logmel(x); lm = lm - lm.mean(0, keepdims=True)
    return (lm[:, ::2] + lm[:, 1::2])[::2][:80].astype(np.float32)

def dtw(a, b):
    """Comme ecoute.c dtw : bande de +-1/3, coût euclidien, moyenne par pas (n + m)."""
    D = np.sqrt(((a[:, None] - b[None]) ** 2).sum(-1)); n, m = D.shape
    A = np.full((n + 1, m + 1), np.inf); A[0, 0] = 0
    for i in range(1, n + 1):
        for j in range(max(1, i * m // n - m // 3), min(m, i * m // n + m // 3) + 1):
            A[i, j] = D[i - 1, j - 1] + min(A[i - 1, j], A[i, j - 1], A[i - 1, j - 1])
    return A[n, m] / (n + m)

if __name__ == '__main__':
    c = pickle.load(open(e.CACHE, 'rb')); rng = np.random.default_rng(0)
    autres = set(t for t in e.it.AUTRES)
    for voix in ('siwis', 'gilles'):
        ref, test, test_ab = {}, {}, {}
        for i, (n, fs, rb, rs) in enumerate(e.it.INTENTIONS):
            xs = {ls: c.get((voix, 0, fs[0], ls)) for ls in (0.8, 1.0, 1.2)}
            if any(v is None for v in xs.values()): continue
            ref[i] = [car_dtw(xs[0.8].astype(np.float32)), car_dtw(xs[1.0].astype(np.float32))]
            test[i] = car_dtw(xs[1.2].astype(np.float32)); test_ab[i] = car_dtw(e.abime(xs[1.2].astype(np.float32), rng))
        A = [car_dtw(x.astype(np.float32)) for k, x in c.items() if k[0] == voix and x is not None and k[2] in autres][:12]
        intra = [dtw(R[0], R[1]) for R in ref.values()]
        da = [min(min(dtw(f, r) for r in R) for R in ref.values()) for f in A]
        print(f'{voix} : 2 répétitions à {np.median(intra):.2f} (max {max(intra):.2f}) ; phrase quelconque à >= {min(da):.2f} (méd {np.median(da):.2f})')
        for nom, T in (('propre', test), ('abîmé', test_ab)):
            ok = 0
            for i, f in T.items():
                d = {j: min(dtw(f, r) for r in R) for j, R in ref.items()}
                ok += min(d, key=d.get) == i
            print(f'  test {nom} : {ok}/{len(T)} = {100 * ok / len(T):.0f} %', flush=True)
