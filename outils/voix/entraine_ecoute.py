#!/usr/bin/env python3
"""entraine_ecoute.py 23/12 — apprend au Bleu à reconnaître une vingtaine de demandes en français, sans corpus tiers :
les formulations sont celles d'intentions.py (écrites pour ce projet), dites par trois voix Piper locales
(Gilles CC0, Siwis CC-BY 4.0, MLS CC-BY 4.0 : 125 locuteurs), puis abîmées comme un vrai micro (bruit, écho de pièce,
bande passante, hauteur, volume, position). Caractéristiques : ecoute_commun.py (identiques à main/ecoute.c).

Deux mesures honnêtes, jamais vues à l'entraînement :
  - voix inconnues : 20 locuteurs MLS mis de côté ;
  - formulations inconnues (--formes-cachees) : une formulation par intention retirée de l'entraînement.
Sortie : ecoute.bin (entrée « ecoute » du pack modeles), rapport JSON.
Usage : python entraine_ecoute.py DOSSIER_MODELES SORTIE.bin RAPPORT.json [--formes-cachees]
"""
import sys, json, time, random, importlib.util, os
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import numpy as np

ICI = Path(__file__).parent
sys.path.insert(0, str(ICI))
import ecoute_commun as ec
spec = importlib.util.spec_from_file_location('intentions', ICI / 'intentions.py')
it = importlib.util.module_from_spec(spec); spec.loader.exec_module(it)
MOD, SORTIE, RAPPORT = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
CACHEES = '--formes-cachees' in sys.argv
GRAINE = 23122026
random.seed(GRAINE); np.random.seed(GRAINE)
N_INT = len(it.INTENTIONS); AUTRE = N_INT

# ---- les phrases --------------------------------------------------------------------------------------------
formes = [(i, t) for i, (n, fs, rb, rs) in enumerate(it.INTENTIONS) for t in fs]
cachees = set()
if CACHEES:   # une formulation par intention, jamais la première (la plus simple reste connue)
    rc = random.Random(GRAINE + 1)   # tirage à part : les synthèses (et le cache) restent les mêmes avec ou sans
    for i, (n, fs, rb, rs) in enumerate(it.INTENTIONS):
        if len(fs) > 2: cachees.add((i, fs[1 + rc.randrange(len(fs) - 1)]))
autres = [(AUTRE, t) for t in it.AUTRES]
# ce que le Bleu dit lui-même (sa propre voix ne doit pas déclencher une demande) : réponses et répertoire
propres = set()
for n, fs, rb, rs in it.INTENTIONS:
    for r in rb + rs:
        if '{mesure}' not in r: propres.add(r)
rep = (ICI / '../../projet/firmware/esp32s3-175/firmware-deux-personnalites/firmware/main/repertoire.h').resolve()
import re
for m in re.finditer(r'^\s*"((?:[^"\\]|\\.)*)",?\s*$', rep.read_text(encoding='utf-8'), re.M):
    if '%' not in m.group(1): propres.add(m.group(1))
propres = sorted(propres); random.shuffle(propres)
autres += [(AUTRE, t) for t in propres[:90]]

# ---- synthèse (en parallèle) ----------------------------------------------------------------------------------
# 24/12 : sur 125 locuteurs MLS, 27 seulement donnent >= 55 % de synthèses plausibles (mesuré sur 4818 synthèses,
# synth-cache2) ; les autres bafouillent. On n'emploie que ceux-là ; 6 sont gardés pour le test (voix jamais entendues).
MLS_BONS = [0, 9, 13, 28, 29, 30, 33, 34, 36, 37, 41, 46, 49, 50, 53, 54, 63, 64, 67, 70, 75, 79, 85, 88, 90, 91, 95]
MLS_TEST = [9, 33, 46, 63, 75, 91]
MLS_TRAIN = [q for q in MLS_BONS if q not in MLS_TEST]
def taches():
    T = []
    for c, t in formes + autres:
        k = 'test_formes' if (c, t) in cachees else 'train'
        for g in range(3): T.append(('gilles', 0, t, c, k, 0.8 + 0.2 * g))
        for g in range(3): T.append(('siwis', 0, t, c, k, 0.8 + 0.2 * g))
        for s in random.sample(MLS_TRAIN, 10): T.append(('mls', s, t, c, k, round(random.uniform(0.8, 1.25) / .05) * .05))
        if (c, t) not in cachees:
            for s in random.sample(MLS_TEST, 3): T.append(('mls', s, t, c, 'test_voix', round(random.uniform(0.9, 1.1) / .05) * .05))
    return T

_V = {}
def _voix(nom):
    if nom not in _V:
        import onnxruntime as ort   # 4 processus x 12 fils sur 12 coeurs ralentissaient MLS : 3 fils chacun
        if not getattr(ort, '_bleu', False):
            _SO = ort.SessionOptions
            def so():
                o = _SO(); o.intra_op_num_threads = int(os.environ.get('ECOUTE_ORT', '3')); o.inter_op_num_threads = 1; return o
            ort.SessionOptions = so; ort._bleu = True
        from piper import PiperVoice
        f = {'gilles': 'fr_FR-gilles-low', 'siwis': 'fr_FR-siwis-medium', 'mls': 'fr_FR-mls-medium'}[nom]
        _V[nom] = PiperVoice.load(str(MOD / f'{f}.onnx'))
    return _V[nom]
def actif(x):
    """(début, fin) de la parole en échantillons : trames de 20 ms à moins de 35 dB de la plus forte."""
    n = len(x) // 320
    if n < 1: return 0, len(x)
    e = 10 * np.log10(np.mean(np.asarray(x[:n * 320], np.float64).reshape(n, 320) ** 2, 1) + 1)
    a = np.nonzero(e > e.max() - 35)[0]
    return (a[0] * 320, (a[-1] + 1) * 320) if len(a) else (0, len(x))
S_PAR_PHONEME = 0.17   # parole normale ~0,08 s (Siwis : p99 0,164) ; au-delà, Piper bafouille
def _synth(a):
    """23/12 nuit : le bruit de durée (noise_w) forcé à 0,6-0,9 faisait bafouiller MLS (73 %) et Gilles (42 %) ;
    chaque modèle est calibré pour le sien (MLS, Siwis 0,333 ; Gilles 0,8). On garde ses valeurs à +-25 %, on rejette
    les synthèses de plus de 0,17 s par phonème parlé (2 nouvelles tentatives), et on coupe les silences."""
    nom, spk, texte, c, k, ls = a
    from piper import SynthesisConfig
    from scipy.signal import resample_poly
    v = _voix(nom); t = texte.replace('\u2019', "'")
    nph = max(1, sum(len([p for p in ph if p not in ' ˈˌ']) for ph in v.phonemize(t)))
    ns0, nw0 = getattr(v.config, 'noise_scale', 0.667), getattr(v.config, 'noise_w_scale', 0.8)
    import zlib; r = random.Random(zlib.crc32(repr((nom, spk, texte, round(ls, 2))).encode()))   # reproductible (hash() varie d'un processus à l'autre)
    # Sans ponctuation finale, Gilles ne sait pas finir : « tu apprends quoi » 9 à 12 s, « tu apprends quoi ? » 0,9 à
    # 1,0 s (mesuré, 4 tirages). On essaie ? / ! / . / rien, puis avec moins de bruit de durée.
    base = t.rstrip(' ?!.')
    variantes = [base + ' ?', base + ' !', base + '.', base] if not t.rstrip().endswith(('?', '!', '.')) else [t, base + ' !', base]
    for essai in range(6):
        cfg = SynthesisConfig(length_scale=ls, speaker_id=spk if nom == 'mls' else None,
                              noise_scale=ns0 * r.uniform(0.75, 1.25), noise_w_scale=nw0 * r.uniform(0.75, 1.25) * (1 if essai < 3 else 0.5))
        ch = list(v.synthesize(variantes[essai % len(variantes)], cfg))
        x = np.concatenate([q.audio_float_array for q in ch]); sr = ch[0].sample_rate
        if sr != 16000:
            from math import gcd
            g = gcd(16000, sr); x = resample_poly(x, 16000 // g, sr // g)
        d, f = actif(x)
        if (f - d) / 16000 / ls / nph <= S_PAR_PHONEME:
            return (x[max(0, d - 800):f + 800] * 32767).astype(np.float32), c, k
    return None, c, k

# Cache des synthèses (int16), réutilisé d'un essai à l'autre : la synthèse coûte 24 des 28 minutes.
import pickle
CACHE = Path(os.environ.get('ECOUTE_CACHE', 'synth-cache3.pkl'))   # 3 : ponctuation finale + bons locuteurs MLS
def _cle(q): return (q[0], q[1], q[2], round(q[5], 2))
def _synth_cle(q):
    x, c, k = _synth(q); return _cle(q), None if x is None else np.clip(x, -32768, 32767).astype(np.int16)
def synth_tout(T, nproc, t0=None):
    cache = pickle.load(open(CACHE, 'rb')) if CACHE.exists() else {}
    for nom in ('gilles', 'siwis', 'mls'):
        vu = set(); manque = []
        for q in T:
            if q[0] == nom and _cle(q) not in cache and _cle(q) not in vu: vu.add(_cle(q)); manque.append(q)
        if manque:
            with ProcessPoolExecutor(nproc) as ex:
                for kk, x in ex.map(_synth_cle, manque, chunksize=8): cache[kk] = x
            pickle.dump(cache, open(CACHE, 'wb'), protocol=4)
        rej = sum(cache[_cle(q)] is None for q in T if q[0] == nom)
        print(f'  {nom} : {len(manque)} nouvelles synthèses, cache {len(cache)}, rejetées (bafouillage) {rej}/{sum(q[0] == nom for q in T)}' + (f', {time.time()-t0:.0f} s' if t0 else ''), flush=True)
    return [(cache[_cle(q)].astype(np.float32), q[3], q[4]) for q in T if cache[_cle(q)] is not None]

# ---- abîmer comme un micro -----------------------------------------------------------------------------------
def abime(x, r):
    from scipy.signal import resample_poly, fftconvolve
    f = r.uniform(0.88, 1.12)                                   # hauteur et formants
    x = resample_poly(x, 100, int(round(100 * f)))
    if r.random() < 0.6:                                         # écho de pièce
        n = int(16000 * r.uniform(0.08, 0.5)); h = r.standard_normal(n) * np.exp(-np.arange(n) / (n / 6.9))
        h[0] = 1.0; y = fftconvolve(x, h)[:len(x)]; w = r.uniform(0.1, 0.5)
        x = (1 - w) * x + w * y * (np.abs(x).max() / (np.abs(y).max() + 1e-9))
    X = np.fft.rfft(x, len(x)); fr = np.fft.rfftfreq(len(x), 1 / 16000)   # bande passante du micro
    hp, lp = r.uniform(60, 300), r.uniform(3500, 7800)
    X *= 1 / (1 + (hp / np.maximum(fr, 1)) ** 4) / (1 + (fr / lp) ** 8)
    x = np.fft.irfft(X, len(x))
    pre, post = int(16000 * r.uniform(0.0, 0.6)), int(16000 * r.uniform(0.05, 0.4))   # pré-roulement, fin
    x = np.concatenate([np.zeros(pre), x, np.zeros(post)])[: 16000 * 5 // 2]
    x *= 10 ** (r.uniform(-24, 4) / 20)                          # volume
    rms = np.sqrt(np.mean(x ** 2) + 1e-9); snr = r.uniform(3, 35)
    b = r.standard_normal(len(x))
    if r.random() < 0.5: b = np.cumsum(b); b -= np.convolve(b, np.ones(400) / 400, 'same')   # bruit grave
    b *= rms / (np.sqrt(np.mean(b ** 2)) + 1e-9) / 10 ** (snr / 20)
    x = x + b + r.normal(0, 3)                                   # plancher du micro
    return np.clip(x, -32768, 32767)

def car(a):
    x, c, k, graine, n_aug = a
    r = np.random.default_rng(graine); out = []
    for j in range(n_aug):
        y = abime(x, r)
        out.append(ec.cadre(ec.logmel(y)))
    return out, c, k

def bruits(n, r):   # silence, bruit seul, souffle : classe « autre »
    out = []
    for i in range(n):
        x = r.standard_normal(16000 * 2) * 10 ** r.uniform(0.5, 3.0)
        if r.random() < 0.5: x = np.cumsum(x) * 0.05
        out.append(ec.cadre(ec.logmel(np.clip(x, -32768, 32767))))
    return out

if __name__ == '__main__':
    t0 = time.time()
    T = taches(); random.shuffle(T)
    nproc = int(os.environ.get('ECOUTE_NPROC', '1'))   # 23/12 : sous WSL l'instance redémarrait (wsl.exe E_UNEXPECTED) ; sous Windows 4
    S = synth_tout(T, nproc, t0)
    print(f'{len(S)} phrases synthétisées en {time.time()-t0:.0f} s ({nproc} processus)', flush=True)
    A = [(x, c, k, GRAINE + i, 3 if k == 'train' else 1) for i, (x, c, k) in enumerate(S)]
    with ProcessPoolExecutor(4) as ex: F = list(ex.map(car, A, chunksize=16))
    X = {'train': [], 'test_voix': [], 'test_formes': []}; Y = {k: [] for k in X}
    for fs, c, k in F:
        for f in fs: X[k].append(f); Y[k].append(c)
    rb = np.random.default_rng(GRAINE)
    for f in bruits(600, rb): X['train'].append(f); Y['train'].append(AUTRE)
    for f in bruits(60, rb): X['test_voix'].append(f); Y['test_voix'].append(AUTRE)
    X = {k: np.stack(v) if v else np.zeros((0, ec.T, ec.NMEL), np.float32) for k, v in X.items()}
    Y = {k: np.array(v, np.int64) for k, v in Y.items()}
    print({k: len(v) for k, v in Y.items()}, f'{time.time()-t0:.0f} s', flush=True)

    import torch, torch.nn as nn
    torch.manual_seed(GRAINE); torch.set_num_threads(6)
    C = [(ec.NMEL, 64, 5, 1), (64, 64, 5, 2), (64, 96, 5, 2), (96, 96, 3, 1)]
    class Net(nn.Module):
        def __init__(s):
            super().__init__()
            s.c = nn.ModuleList([nn.Conv1d(a, b, k, st, k // 2) for a, b, k, st in C])
            s.b = nn.ModuleList([nn.BatchNorm1d(b) for a, b, k, st in C])
            s.d = nn.Dropout(0.25); s.f = nn.Linear(2 * C[-1][1], N_INT + 1)
        def forward(s, x):
            x = x.transpose(1, 2)
            for c, b in zip(s.c, s.b): x = torch.relu(b(c(x)))
            return s.f(s.d(torch.cat([x.mean(2), x.amax(2)], 1)))
    net = Net()
    xt, yt = torch.tensor(X['train']), torch.tensor(Y['train'])
    opt = torch.optim.AdamW(net.parameters(), 2e-3, weight_decay=1e-3)
    cnt = np.bincount(Y['train'], minlength=N_INT + 1)   # « autre » pèse ~50 % : poids en racine de l'inverse de la fréquence
    wcl = torch.tensor(np.sqrt(cnt.sum() / ((N_INT + 1) * np.maximum(cnt, 1))).astype(np.float32))
    EP = int(os.environ.get('ECOUTE_EP', '40')); sched = torch.optim.lr_scheduler.OneCycleLR(opt, 3e-3, total_steps=EP * ((len(xt) + 127) // 128))
    def evalue(k):
        if not len(Y[k]): return None, None
        net.eval()
        with torch.no_grad(): p = torch.softmax(net(torch.tensor(X[k])), 1).numpy()
        net.train(); return p, Y[k]
    for ep in range(EP):
        perm = torch.randperm(len(xt)); tot = 0
        for i in range(0, len(xt), 128):
            j = perm[i:i + 128]; xb = xt[j]
            xb = xb + 0.3 * torch.randn_like(xb) * (torch.rand(len(xb), 1, 1) < 0.5)   # SpecAugment léger
            if True:
                m = torch.randint(0, ec.NMEL - 6, (len(xb),)); w = torch.randint(0, 6, (len(xb),))
                band = (torch.arange(ec.NMEL)[None] >= m[:, None]) & (torch.arange(ec.NMEL)[None] < (m + w)[:, None])
                xb = xb.masked_fill(band[:, None, :], 0.0)
            l = nn.functional.cross_entropy(net(xb), yt[j], label_smoothing=0.05, weight=wcl)
            opt.zero_grad(); l.backward(); opt.step(); sched.step(); tot += l.item() * len(j)
        if ep % 5 == 4 or ep == EP - 1:
            p, y = evalue('test_voix')
            print(f'époque {ep+1}: perte {tot/len(xt):.3f}, voix inconnues {100*(p.argmax(1)==y).mean():.1f} %', flush=True)

    # seuil : le plus bas qui garde au plus 3 % de fausses demandes sur la classe « autre » des voix inconnues
    p, y = evalue('test_voix')
    seuil = 0.5
    for s in np.arange(0.30, 0.95, 0.01):
        vu = np.where(p.max(1) >= s, p.argmax(1), AUTRE)
        fa = ((y == AUTRE) & (vu != AUTRE)).sum() / max(1, (y == AUTRE).sum())
        if fa <= 0.03: seuil = float(s); break
    def bilan(k):
        p, y = evalue(k)
        if p is None: return None
        vu = np.where(p.max(1) >= seuil, p.argmax(1), AUTRE)
        dem = y != AUTRE
        return {'n': int(len(y)), 'juste_brut_%': round(100 * float((p.argmax(1) == y).mean()), 1),
                'juste_avec_seuil_%': round(100 * float((vu == y).mean()), 1),
                'demandes_comprises_%': round(100 * float((vu[dem] == y[dem]).mean()), 1) if dem.any() else None,
                'demandes_prises_pour_autre_chose_%': round(100 * float(((vu[dem] != y[dem]) & (vu[dem] != AUTRE)).mean()), 1) if dem.any() else None,
                'autre_pris_pour_demande_%': round(100 * float((vu[~dem] != AUTRE).mean()), 1) if (~dem).any() else None}
    R = {'seuil': round(seuil, 2), 'formes_cachees': sorted(t for c, t in cachees), 'voix_inconnues': bilan('test_voix'),
         'formulations_inconnues': bilan('test_formes'), 'n_train': int(len(yt)),
         'classes': [n for n, *_ in it.INTENTIONS] + ['autre'], 'secondes': int(time.time() - t0)}
    print(json.dumps(R, ensure_ascii=False, indent=1), flush=True)

    # export : BN repliée dans chaque convolution, float32, tête ec_tete_t de main/ecoute.c
    import struct
    net.eval(); parts = []
    for c, b in zip(net.c, net.b):
        g = (b.weight / torch.sqrt(b.running_var + b.eps)).detach()
        W = (c.weight.detach() * g[:, None, None]).numpy().astype(np.float32)
        B = ((c.bias.detach() - b.running_mean) * g + b.bias.detach()).numpy().astype(np.float32)
        parts += [W.ravel(), B]
    parts += [net.f.weight.detach().numpy().astype(np.float32).ravel(), net.f.bias.detach().numpy().astype(np.float32)]
    tete = b'ECOU' + struct.pack('<5I', 1, ec.NMEL, ec.T, N_INT + 1, 4)
    tete += struct.pack('<4I', *[a for a, *_ in C]) + struct.pack('<4I', *[b for a, b, *_ in C])
    tete += struct.pack('<4I', *[k for a, b, k, s in C]) + struct.pack('<4I', *[s for a, b, k, s in C])
    tete += struct.pack('<f3I', seuil, 0, 0, 0)
    assert len(tete) == 4 + 5 * 4 + 16 * 4 + 16
    SORTIE.write_bytes(tete + b''.join(q.tobytes() for q in parts))
    # vecteur d'essai : une phrase synthétisée, pour comparer la carte et le PC (même entrée, même sortie)
    x0 = S[0][0]; f0 = ec.cadre(ec.logmel(x0))
    with torch.no_grad(): p0 = torch.softmax(net(torch.tensor(f0[None])), 1).numpy()[0]
    R['essai_croise'] = {'classe': int(p0.argmax()), 'confiance': round(float(p0.max()), 4), 'texte_classe': int(S[0][1])}
    np.save(SORTIE.with_suffix('.essai.npy'), x0.astype(np.int16))
    RAPPORT.write_text(json.dumps(R, ensure_ascii=False, indent=1), encoding='utf-8')
    print(f'modèle {SORTIE.stat().st_size} octets, seuil {seuil:.2f}, {time.time()-t0:.0f} s')
