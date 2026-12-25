#!/usr/bin/env python3
"""sens_pq2.py — compare configurations du prototype SENS (PC) :
rangs 4/8/16/32, dimensions 32/64/128, n-grammes 2-4 vs 1-4, abstention softmax / marge / énergie.
Réutilise les jeux sens_pq.py + ajoute des formulations et négatifs durs. AUC = séparation connus/OOD sur test."""
import importlib.util, math, sys, torch, numpy as np, pathlib
torch.manual_seed(1)
sp = pathlib.Path(__file__).with_name('sens_pq.py')
spec = importlib.util.spec_from_file_location('sens_pq', sp); spm = importlib.util.module_from_spec(spec); spec.loader.exec_module(spm)
ALL = spm.ALL; idx = spm.idx; INTENTS = ALL
EXTRA_TE = {
 "salut": ["bonjour tout le monde", "coucou toi", "salutations", "bien le bonjour"],
 "ca_va": ["ça gaze", "tu vas bien ou quoi", "comment va la vie", "ça va à peu près"],
 "batterie": ["combien de batterie reste t il", "niveau batterie actuel", "ta batterie est à combien", "état de charge"],
 "temperature": ["combien de degrés tu as", "temperature du jour", "tu as une température élevée", "donne moi ta température"],
 "neurones": ["combien de neurones dans ton réseau", "tu as combien de cellules", "état de tes neurones", "réseau de neurones actif"],
 "blague": ["raconte moi une vanne", "une bonne blague", "fais moi marrer", "dis un truc marrant"],
 "tais_toi": ["silence maintenant", "arrête de causer", "tais toi s'il te plaît", "plus de parole"],
 "merci": ["merci infiniment", "je vous remercie", "merci beaucoup à toi", "vraiment merci"],
 "au_revoir": ["au revoir à tous", "à la revoyure", "je dois partir", "bye bye"],
 "mode_bleu": ["passe au mode bleu", "langage de la rue", "parle familier", "mode populaire"],
 "mode_soutenu": ["parle en bon français", "mode soutenu maintenant", "langage noble", "parle avec distinction"],
 "humeur": ["comment est ton humeur", "tu as le moral aujourd'hui", "comment te sens tu maintenant", "état d'humeur"],
}
OOD2 = ["mon chat ne s'appelle pas Gaston", "quel âge a mon chat", "la batterie de ma voiture est morte",
 "la température de mon four", "mes neurones commencent à fatiguer", "raconte l'histoire du chat botté",
 "tais toi ou je m'en vais", "merci ma chère", "bonjour Madame Dupont", "le temps est pluvieux",
 "ouvre la porte de la cuisine", "joue de la musique", "sonne le réveil", "la mer est calme",
 "allume la lampe", "mon téléphone n'a plus de réseau", "quel jour sommes nous", "appelle ma mère",
 "il pleut sur Paris", "les enfants jouent dehors", "je voudrais un café", "où est la sortie",
 "coupe la musique", "mon ordinateur est lent", "la voiture ne démarre pas", "papa regarde la télé"]
def nfeats(s, rng):
    x = [0.0] * 1024; t = spm.norm(s)
    for k in rng:
        for i in range(len(t) - k + 1):
            g = t[i:i + k]; h = (hash(g) & 0xffffffff); b = ((h * 2654435761) >> 16) % 1024
            x[b] += 1.0 if (h & 0x80000000) else -1.0
    n = math.sqrt(sum(v * v for v in x)) or 1.0
    return [v / n for v in x]
class PQ(torch.nn.Module):
    def __init__(self, nc, r, d):
        super().__init__(); self.U = torch.nn.Linear(1024, r, bias=False); self.V = torch.nn.Linear(r, d); self.h = torch.nn.Linear(d, nc)
    def forward(self, x): return self.h(torch.relu(self.V(self.U(x))))
def dataset(dic, rng):
    X = torch.tensor([nfeats(s, rng) for k in ALL for s in dic.get(k, [])], dtype=torch.float32)
    y = torch.tensor([idx[k] for k in ALL for s in dic.get(k, [])], dtype=torch.long)
    return X, y
def auroc(pos, neg):
    a = np.asarray(pos); b = np.asarray(neg)
    return float((a[:, None] > b[None, :]).mean() + 0.5 * (a[:, None] == b[None, :]).mean())
res = []
for rng in [(2, 3, 4), (1, 2, 3, 4)]:
    Xtr, ytr = dataset(spm.TR, rng); Xva, yva = dataset(spm.VA, rng)
    TE = {k: spm.TE.get(k, []) + EXTRA_TE.get(k, []) for k in ALL}
    Xte, yte = dataset(TE, rng); Xood_va = torch.tensor([nfeats(s, rng) for s in spm.OOD_VA]); Xood_te = torch.tensor([nfeats(s, rng) for s in spm.OOD_TE + OOD2])
    for r, d in [(4, 64), (8, 64), (16, 64), (32, 64), (8, 32), (8, 128)]:
        torch.manual_seed(0); m = PQ(len(ALL), r, d); opt = torch.optim.Adam(m.parameters(), lr=0.02, weight_decay=1e-4)
        for ep in range(350):
            opt.zero_grad(); nnl = torch.nn.functional.cross_entropy(m(Xtr), ytr, label_smoothing=0.05); nnl.backward(); opt.step()
        m.eval()
        with torch.no_grad():
            def lg(X): return m(X)
            lva, lte, lo_va, lo_te = lg(Xva), lg(Xte), lg(Xood_va), lg(Xood_te)
            pte = torch.softmax(lte, -1); conf = pte.max(1).values; pred = pte.argmax(1)
            acc = float((pred == yte).float().mean())
            # scores d'abstention : softmax max, marge top1-top2, énergie -logsumexp (plus haut = plus sûr)
            def scores(lgits):
                p = torch.softmax(lgits, -1); mx = p.max(1).values; top = lgits.topk(2, -1).values
                return mx.numpy(), (top[:, 0] - top[:, 1]).numpy(), (-torch.logsumexp(lgits, -1)).numpy()
            sva, ste, so_va, so_te = scores(lva), scores(lte), scores(lo_va), scores(lo_te)
            line = {"n": len(Xte), "gram": f"{rng[0]}-{rng[-1]}", "r": r, "d": d, "params": sum(p.numel() for p in m.parameters()), "acc": acc}
            for i, nm in enumerate(["softmax", "marge", "energie"]):
                auc = auroc(ste[i], so_te[i]); line["auc_" + nm] = round(auc, 3)
                # seuil : 0 faux accept OOD en validation
                vmax_ood = float(np.max(so_va[i])); cov = float((ste[i] >= max(vmax_ood, np.quantile(sva[i], .05))).mean())
                pred_ok = float(((pred.numpy() == yte.numpy()) & (ste[i] >= vmax_ood)).sum()) / len(yte)
                line["cov_" + nm] = round(cov, 2); line["ok_" + nm] = round(pred_ok, 2)
            res.append(line); print(line, flush=True)
best = max(res, key=lambda x: (x["auc_energie"], x["acc"]))
print("MEILLEUR", best)
# baseline mots-clés sur le test élargi
KW = {"salut": ["bonjour", "salut", "coucou", "bonsoir", "salutation"], "ca_va": ["ça va", "comment", "gaze", "pêche"],
      "batterie": ["batterie", "charge", "jus", "pile"], "temperature": ["température", "temperature", "degrés", "chaud"],
      "neurones": ["neurone", "réseau", "cellule", "snn"], "blague": ["blague", "vanne", "rigoler", "marrer", "drôle", "marrant"],
      "tais_toi": ["tais", "silence", "chut", "arrête", "bouche", "parole"], "merci": ["merci", "remercie"],
      "au_revoir": ["revoir", "plus", "bye", "partir", "revoyure"], "mode_bleu": ["bleu", "familier", "beauf", "populaire", "rue"],
      "mode_soutenu": ["soutenu", "spykorbe", "élégant", "noble", "distinction"], "humeur": ["humeur", "moral", "sens", "content"]}
def kw(s):
    t = spm.norm(s)
    for k, ws in KW.items():
        if any(w in t for w in ws): return k
    return None
TEe = {k: spm.TE.get(k, []) + EXTRA_TE.get(k, []) for k in ALL}
kc = sum(kw(s) == k for k in ALL for s in TEe[k]); kt = sum(len(v) for v in TEe.values())
ood_all = spm.OOD_TE + OOD2; kfa = sum(kw(s) is not None for s in ood_all)
print("MOTS-CLES test", kc, "/", kt, "=", round(kc / kt, 3), "OOD faux", kfa, "/", len(ood_all))
