# ecoute_commun.py 23/12 — caractéristiques audio de l'écoute, IDENTIQUES à main/ecoute.c (même ordre de calcul).
import numpy as np
SR, NFFT, HOP, NMEL, T = 16000, 512, 256, 40, 156          # 2,5 s -> 156 trames de 16 ms
FMIN, FMAX = 60.0, 7600.0
def hz2mel(f): return 2595.0 * np.log10(1.0 + f / 700.0)
def mel2hz(m): return 700.0 * (10.0 ** (m / 2595.0) - 1.0)
def banc_mel():
    """Filtres triangulaires (float32), comme ecoute.c : centres régulièrement espacés en mel, sur les cases 0..256."""
    m = np.linspace(hz2mel(FMIN), hz2mel(FMAX), NMEL + 2)
    f = mel2hz(m) * NFFT / SR                               # en cases FFT (réel)
    W = np.zeros((NMEL, NFFT // 2 + 1), np.float32)
    for i in range(NMEL):
        a, c, b = f[i], f[i + 1], f[i + 2]
        for k in range(NFFT // 2 + 1):
            if a < k < c: W[i, k] = (k - a) / (c - a)
            elif c <= k < b: W[i, k] = (b - k) / (b - c)
    return W
FENETRE = (0.5 - 0.5 * np.cos(2 * np.pi * np.arange(NFFT) / NFFT)).astype(np.float32)
W_MEL = banc_mel()
def logmel(x):
    """x : int16 ou float (échelle int16). Rend (trames, NMEL) log-mel, float32."""
    x = np.asarray(x, np.float32) / 32768.0
    n = 1 + max(0, (len(x) - NFFT) // HOP)
    if len(x) < NFFT: x = np.pad(x, (0, NFFT - len(x))); n = 1
    fr = np.stack([x[i * HOP:i * HOP + NFFT] * FENETRE for i in range(n)])
    p = np.abs(np.fft.rfft(fr, NFFT)) ** 2
    return np.log(p @ W_MEL.T + 1e-6).astype(np.float32)
def cadre(lm):
    """Cadre de T trames : on commence 8 trames avant la première trame parlée (énergie > max - 35 dB en log-mel moyen),
    on complète avec le minimum ; puis on retire la moyenne de chaque bande (CMN)."""
    e = lm.mean(1)
    s = np.nonzero(e > e.max() - 8.0)[0]                    # 8 en log naturel ~ 35 dB
    d = max(0, (s[0] if len(s) else 0) - 8)
    c = lm[d:d + T]
    if len(c) < T: c = np.concatenate([c, np.full((T - len(c), NMEL), lm.min(), np.float32)])
    return (c - c.mean(0, keepdims=True)).astype(np.float32)
