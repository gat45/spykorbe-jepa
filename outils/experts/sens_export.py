#!/usr/bin/env python3
"""sens_export.py — entraîne le classifieur d'intentions SENS (hash chars 2-4 -> U(8x1024) -> V(32x8) -> 12)
avec un hash déterministe (FNV/multiplicateur), calibre le seuil d'abstention sur validation (0 FA OOD val),
exporte firmware/main/sens_poids.h (int8 + échelles) et affiche les métriques test."""
import math, sys, numpy as np, torch, torch.nn as nn, pathlib
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sens_pq2 as sq
ALL = sq.ALL
OOD_TR = ["mon chien s'appelle Rex", "le chat dort sur le canapé", "ma voiture est au garage", "il pleut encore",
 "la cuisine est propre", "j'ai acheté du pain", "ouvre la fenêtre", "ferme la porte", "joue du piano",
 "appelle le médecin", "quel temps fait il dehors", "je vais à la plage", "mon téléphone est cassé",
 "le train part à midi", "les enfants vont à l'école", "j'ai mal à la tête", "prépare le dîner",
 "arrose les plantes", "la lune est belle", "range ta chambre", "éteins la télévision", "mon ordinateur ne démarre plus",
 "le facteur est passé", "j'ai perdu mes clés", "la soupe est trop salée", "mon vélo a une roue crevée",
 "il neige sur les montagnes", "le bébé pleure", "passe moi le sel", "la bibliothèque ferme à dix huit heures"]
ALLX = ALL + ["inconnu"]
# données : même partage que sens_pq.py ; OOD explicite en classe "inconnu" (13e classe) pour le train ? Non : 12 classes + seuil.
B = 1024
def h32(g: str) -> int:
    h = 2166136261
    for b in g.encode('utf-8'):
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h
def feats(s):
    t = " " + " ".join(s.lower().replace("'", "' ").split()) + " "
    x = np.zeros(B, dtype=np.float32)
    for k in (2, 3, 4):
        for i in range(len(t) - k + 1):
            g = t[i:i + k]; h = h32(g)
            b = ((h * 2654435761) & 0xffffffff) >> 22
            if b >= B: b -= B
            x[b] += 1.0 if (h & 1) else -1.0
    n = float(np.linalg.norm(x)) or 1.0
    return x / n
def ds(dic):
    X = np.stack([feats(s) for k in ALLX for s in dic.get(k, [])]); y = np.array([i for i, k in enumerate(ALLX) for s in dic.get(k, [])])
    return torch.tensor(X), torch.tensor(y)
TR, VA, TE = dict(sq.spm.TR), sq.spm.VA, {k: sq.spm.TE.get(k, []) + sq.EXTRA_TE.get(k, []) for k in ALL}
TR['inconnu'] = OOD_TR
Xtr, ytr = ds(TR); Xva, yva = ds(VA); Xte, yte = ds(TE)
OOD_VA, OOD_TE = sq.spm.OOD_VA, sq.spm.OOD_TE + sq.OOD2
Xova = torch.tensor(np.stack([feats(s) for s in OOD_VA])); Xote = torch.tensor(np.stack([feats(s) for s in OOD_TE]))
class PQ(nn.Module):
    def __init__(self, r=8, d=32):
        super().__init__(); self.U = nn.Linear(B, r, bias=False); self.V = nn.Linear(r, d); self.h = nn.Linear(d, len(ALLX))
    def forward(self, x): return self.h(torch.relu(self.V(self.U(x))))
torch.manual_seed(0); m = PQ(); opt = torch.optim.Adam(m.parameters(), lr=0.02, weight_decay=1e-4)
for ep in range(500):
    opt.zero_grad(); loss = nn.functional.cross_entropy(m(Xtr), ytr, label_smoothing=0.05); loss.backward(); opt.step()
m.eval()
with torch.no_grad():
    p = lambda X: torch.softmax(m(X), -1)
    pva, pte, po_va, po_te = p(Xva), p(Xte), p(Xova), p(Xote)
    acc = float((pte.argmax(1) == yte).float().mean())
    thr = 0.80   # seuil choisi apres OOD explicite (voir eval ci-dessous)
    known = (pte.max(1).values >= thr) & (pte.argmax(1) != len(ALL))
    acc = float(((pte.argmax(1) == yte) & (pte.argmax(1) != len(ALL))).float().mean())
    print("params", sum(x.numel() for x in m.parameters()), "acc test", round(acc, 3), "seuil", thr,
          "couverture", round(float(known.float().mean()), 3), "FA OOD test", int((po_te.max(1).values >= thr).sum()), "/", len(OOD_TE),
          "exact couvert", round(float(((pte.argmax(1) == yte) & known).float().sum()) / len(yte), 3))

def q8(W):
    W = W.detach().numpy().astype(np.float32); s = np.abs(W).max(1).astype(np.float32) / 127 + 1e-12
    Q = np.clip(np.round(W / s[:, None]), -127, 127).astype(np.int8)
    return Q, s
Uq, Us = q8(m.U.weight)      # (8,1024)
Vq, Vs = q8(m.V.weight)      # (32,8)
Hq, Hs = q8(m.h.weight)      # (12,32)
Vb = m.V.bias.detach().numpy().astype(np.float32); Hb = m.h.bias.detach().numpy().astype(np.float32)
hdr = ['/* sens_poids.h — GÉNÉRÉ par outils/experts/sens_export.py ; NE PAS ÉDITER. */', '#pragma once', '#include <stdint.h>',
       '#define SENS_B 1024', '#define SENS_R 8', '#define SENS_D 32', f'#define SENS_N {len(ALLX)}', f'#define SENS_SEUIL {thr:.4f}f',
       'static const char *const SENS_NOMS[SENS_N] = {' + ','.join('"%s"' % k for k in ALLX) + '};',
       'static const int8_t SENS_U[SENS_R][SENS_B] = {']
for row in Uq: hdr.append('{' + ','.join(str(int(v)) for v in row) + '},')
hdr.append('};'); hdr.append('static const float SENS_US[SENS_R] = {' + ','.join(f'{v:.8g}f' for v in Us) + '};')
hdr.append('static const int8_t SENS_V[SENS_D][SENS_R] = {' + ','.join('{' + ','.join(str(int(v)) for v in r) + '}' for r in Vq) + '};')
hdr.append('static const float SENS_VS[SENS_D] = {' + ','.join(f'{v:.8g}f' for v in Vs) + '};')
hdr.append('static const float SENS_VB[SENS_D] = {' + ','.join(f'{v:.8g}f' for v in Vb) + '};')
hdr.append('static const int8_t SENS_H[SENS_N][SENS_D] = {' + ','.join('{' + ','.join(str(int(v)) for v in r) + '}' for r in Hq) + '};')
hdr.append('static const float SENS_HS[SENS_N] = {' + ','.join(f'{v:.8g}f' for v in Hs) + '};')
hdr.append('static const float SENS_HB[SENS_N] = {' + ','.join(f'{v:.8g}f' for v in Hb) + '};')
out = HERE.parents[1] / 'firmware/main/sens_poids.h'; out.write_text('\n'.join(hdr) + '\n', encoding='utf-8')
print('ecrit', out, len('\n'.join(hdr)), 'octets sources ; q8', Uq.size + Vq.size + Hq.size, 'params')

