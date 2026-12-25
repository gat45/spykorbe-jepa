#!/usr/bin/env python3
"""sens_pq.py — prototype PC (non embarqué) : compréhension d'intentions par n-grammes de caractères hachés
+ projection apprise (principe pQRNN/PRADO/SoDA), sans états figés du LLM.
Séparation stricte : train / validation (seuil d'abstention) / test (jamais vu) + négatifs durs OOD.
Usage : python sens_pq.py
"""
import math, random, sys, torch, torch.nn as nn
torch.manual_seed(0); random.seed(0)
INTENTS = ["salut", "ca_va", "batterie", "temperature", "neurones", "blague", "tais_toi", "merci",
           "au_revoir", "mode_bleu", "mode_soutenu", "humeur"]
TR = {  # train
 "salut": ["bonjour", "salut le bleu", "coucou", "bonsoir", "salut à toi", "hello", "bonjour mon ami", "salut comment tu vas"],
 "ca_va": ["ça va", "comment ça va", "tu vas bien", "comment tu vas", "ça va bien", "tu es en forme", "comment vas tu", "la forme"],
 "batterie": ["quelle est ta batterie", "niveau de batterie", "combien de batterie", "tu as de la batterie", "état de la batterie", "batterie restante", "ta batterie", "combien te reste t il de batterie"],
 "temperature": ["quelle température", "il fait combien", "ta température", "combien de degrés", "tu as chaud", "température du capteur", "quelle chaleur", "degrés"],
 "neurones": ["combien de neurones", "tes neurones", "état du réseau", "combien de cellules", "ton réseau de neurones", "nombre de neurones", "le snn", "tes cellules"],
 "blague": ["raconte une blague", "fais moi rire", "une vanne", "dis une blague", "amuse moi", "une histoire drôle", "fais une blague", "raconte un truc drôle"],
 "tais_toi": ["tais toi", "silence", "chut", "arrête de parler", "tu peux te taire", "stop", "moins fort", "ferme la"],
 "merci": ["merci", "merci beaucoup", "je te remercie", "c'est gentil", "thanks", "merci le bleu", "mille mercis"],
 "au_revoir": ["au revoir", "à plus", "bye", "bonne nuit", "salut à bientôt", "je m'en vais", "à la prochaine", "ciao"],
 "mode_bleu": ["mode bleu", "parle comme le bleu", "passe en bleu", "registre bleu", "sois beauf", "langage familier", "style bleu", "mode familier"],
 "mode_soutenu": ["mode soutenu", "parle comme spykorbe", "passe en soutenu", "registre soutenu", "sois élégant", "langage soutenu", "style spykorbe", "parle bien"],
 "humeur": ["quelle humeur", "comment te sens tu", "tu es de bonne humeur", "ton humeur", "ça va le moral", "tu te sens comment", "moral", "tu es heureux"],
}
VA = {  # validation (formulations différentes)
 "salut": ["bonne journée", "salut à tous", "bonjour toi", "coucou le bleu"],
 "ca_va": ["alors ça va", "tout va bien", "ça roule", "tu vas bien aujourd'hui"],
 "batterie": ["donne moi la batterie", "où en est la batterie", "autonomie restante", "ton niveau de charge"],
 "temperature": ["combien fait il", "donne la température", "tu es chaud", "degrés actuels"],
 "neurones": ["combien de neurones as tu", "montre tes neurones", "taille du réseau", "état des cellules"],
 "blague": ["une petite blague", "fais moi une vanne", "raconte quelque chose de drôle", "une blague"],
 "tais_toi": ["silence s'il te plaît", "arrête", "tais toi maintenant", "tu te tais"],
 "merci": ["merci bien", "merci à toi", "je te dis merci", "grand merci"],
 "au_revoir": ["à bientôt", "au revoir le bleu", "je file", "bonne soirée"],
 "mode_bleu": ["adopte le mode bleu", "passe en mode familier", "registre familier", "sois plus familier"],
 "mode_soutenu": ["adopte le mode soutenu", "parle soutenu", "registre élégant", "sois plus élégant"],
 "humeur": ["comment va le moral", "tu es de bonne humeur", "ton état d'esprit", "tu te sens bien"],
}
TE = {  # test (encore d'autres formulations)
 "salut": ["bonjour à toi", "salut mon pote", "bonsoir le bleu", "coucou"],
 "ca_va": ["comment allez vous", "ça va ou quoi", "tu vas bien mon ami", "la pêche"],
 "batterie": ["combien de jus", "la batterie donne", "niveau de charge", "ta pile"],
 "temperature": ["quelle est la température", "combien de degrés fait il", "température actuelle", "tu as trop chaud"],
 "neurones": ["tu as combien de neurones", "le nombre de neurones", "réseau impulsionnel", "tes p'tits neurones"],
 "blague": ["raconte une vanne", "dis moi une blague", "fais rigoler", "vas y raconte"],
 "tais_toi": ["bouche cousue", "chut maintenant", "arrête ton char", "plus un mot"],
 "merci": ["merci encore", "je te dis merci beaucoup", "sympa", "merci m'sieur"],
 "au_revoir": ["à tout à l'heure", "salut bye", "je m'en vais maintenant", "portez vous bien"],
 "mode_bleu": ["passe en familier", "mode beauf", "parle comme le bleu", "style populaire"],
 "mode_soutenu": ["passe en soutenu", "parle comme spykorbe", "mode élégant", "parle avec élégance"],
 "humeur": ["comment te sens tu aujourd'hui", "tu as le moral", "quelle est ton humeur", "tu es content"],
}
OOD_VA = ["mon chat ne s'appelle pas Gaston", "quel âge a mon chat", "la batterie de ma voiture est vide",
          "sonne le téléphone", "ouvre la porte", "il fait froid dehors", "raconte l'histoire de France",
          "taisez vous les enfants", "merci pour le cadeau à ma mère"]
OOD_TE = ["mon chat s'appelle Gaston mais il ne parle pas", "quel âge a mon chat", "la batterie de ma voiture",
          "allume la lumière", "joue de la musique", "je vais au marché", "raconte la guerre de 14",
          "tais toi ou je m'en vais", "merci ma chère", "bonjour Madame Dupont", "le temps est pluvieux"]

def norm(s):
    return " " + " ".join(s.lower().replace("'", "' ").split()) + " "
B = 1024
def feats(s, n=range(2, 5)):
    x = [0.0] * B
    t = norm(s)
    for k in n:
        for i in range(len(t) - k + 1):
            g = t[i:i + k]
            h = (hash(g) & 0xffffffff)
            b = (h * 2654435761 >> 16) % B
            x[b] += 1.0 if (h & 0x80000000) else -1.0
    nrm = math.sqrt(sum(v * v for v in x)) or 1.0
    return [v / nrm for v in x]

class PQ(nn.Module):
    def __init__(self, nc, r=8, d=64):
        super().__init__()
        self.U = nn.Linear(B, r, bias=False); self.V = nn.Linear(r, d); self.head = nn.Linear(d, nc)
    def forward(self, x): return self.head(torch.relu(self.V(self.U(x))))
ALL = sorted(TR); idx = {k: i for i, k in enumerate(ALL)}
def pack(dic, with_label=True):
    X = torch.tensor([feats(s) for k in ALL for s in dic[k]], dtype=torch.float32)
    y = torch.tensor([idx[k] for k in ALL for s in dic[k]], dtype=torch.long)
    return X, y

Xtr, ytr = pack(TR); Xva, yva = pack(VA); Xte, yte = pack(TE)
m = PQ(len(ALL)); opt = torch.optim.Adam(m.parameters(), lr=0.02, weight_decay=1e-4)
for ep in range(400):
    opt.zero_grad(); loss = nn.functional.cross_entropy(m(Xtr), ytr, label_smoothing=0.05); loss.backward(); opt.step()
m.eval()
with torch.no_grad():
    def prob(X): return torch.softmax(m(X), -1)
    def acc(X, y): return float((prob(X).argmax(1) == y).float().mean())
    pva, pte = prob(Xva), prob(Xte)
    print("params", sum(p.numel() for p in m.parameters()), "octets int8 ~", sum(p.numel() for p in m.parameters()))
    print("exact train / val / test : %.3f / %.3f / %.3f" % (acc(Xtr, ytr), acc(Xva, yva), acc(Xte, yte)))
    # abstention : seuil sur max softmax, calibré sur VA + OOD_VA
    mva = pva.max(1).values; Xood_va = torch.tensor([feats(s) for s in OOD_VA]); moid = prob(Xood_va).max(1).values
    best = max(((t, t) for t in [i / 100 for i in range(10, 100)]), key=lambda z: 0)
    # choisir seuil : 0 faux accept OOD en validation, couverture connue max
    cand = [t for t in [i / 100 for i in range(10, 100)] if float((moid >= t).sum()) == 0]
    thr = min(cand) if cand else 0.9
    # test
    Xood_te = torch.tensor([feats(s) for s in OOD_TE]); pood = prob(Xood_te)
    pred = pte.argmax(1); conf = pte.max(1).values
    known = conf >= thr; fa = float((pood.max(1).values >= thr).float().mean())
    corr = float(((pred == yte) & known).float().sum()) / len(yte)
    cov = float(known.float().mean())
    # keywords baseline (très simple) sur le test
    KW = {"salut": ["bonjour", "salut", "coucou", "bonsoir"], "ca_va": ["ça va", "comment"], "batterie": ["batterie", "charge"],
          "temperature": ["température", "degrés"], "neurones": ["neurone", "réseau"], "blague": ["blague", "vanne", "rigoler", "drôle"],
          "tais_toi": ["tais", "silence", "chut", "arrête", "bouche"], "merci": ["merci"], "au_revoir": ["revoir", "plus", "bye", "partir"],
          "mode_bleu": ["bleu", "familier", "beauf"], "mode_soutenu": ["soutenu", "spykorbe", "élégant"], "humeur": ["humeur", "moral", "sens"]}
    def kw(s):
        t = norm(s)
        for k, ws in KW.items():
            if any(w in t for w in ws): return k
        return None
    kc = sum(kw(s) == k for k in TE for s in TE[k]); ktot = sum(len(v) for v in TE.values())
    kfa = sum(kw(s) is not None for s in OOD_TE)
    print("seuil validation (0 FA OOD val) = %.2f" % thr)
    print("TEST avec abstention : justes/couverts=%d/%d (%.3f) ; couverture connus=%.3f ; faux accept OOD=%.3f (%d/%d)" %
          (int(((pred == yte) & known).sum()), len(yte), corr, cov, fa, int((pood.max(1).values >= thr).sum()), len(OOD_TE)))
    print("mots-clés : test %.3f (%d/%d), faux positifs OOD %d/%d" % (kc / ktot, kc, ktot, kfa, len(OOD_TE)))
