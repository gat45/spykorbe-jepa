"""Micro-modèle causal de caractères français, exemple de partage de W. Aucun grand LLM."""
from modele import *
import unicodedata
corpus=[
["Veuillez reprendre la voyelle avec douceur. Une erreur nous instruit si nous en cherchons la cause.",
"Je vous écoute. La mémoire conserve une part de ce que nous avons entendu. Que désirez-vous entendre ?",
"Je puis douter de ma réponse et vous en exposer les raisons. La prudence commande de suspendre son jugement.",
"Le son me paraît trop grave. Me permettez-vous un nouvel essai ? La pensée distingue la cause de l'effet.",
"Une voix nous est familière par son timbre et par sa cadence. Parlez encore, je vous prie."],
["Attends, je recommence. Là j'ai sorti un son de casserole. Tu me le refais doucement ?",
"Salut, c'est le Bleu. Je t'écoute. Tu veux que je répète le mot ou que je change le son ?",
"J'ai pas tout compris. On reprend depuis le début et tu me dis si ça va. Vas-y, je suis prêt.",
"Bon, je crois que j'ai compris le truc. Ça sonne comme un vieux klaxon. On refait un essai ?",
"Je garde le meilleur et je laisse tomber le reste. Tu peux redire la voyelle ?"]]
reserve=[["Je vous prie de répéter ce mot. Si je me trompe, je chercherai la raison de mon erreur."],["Tu veux le son ou le mot ? Je peux recommencer si ça te va."]]
chars=' abcdefghijklmnopqrstuvxyz' # W absent de ce corpus, espace inclus
assert len(chars)==26
def ex(texts):
    pairs=[]
    for p,ss in enumerate(texts):
        for s in ss:
            t=unicodedata.normalize('NFD',s.lower())
            t=' '.join(''.join(c if c in chars else ' ' for c in t if unicodedata.category(c)!='Mn').split())+' '
            ids=[0]*3+[chars.index(c) for c in t]
            for i in range(3,len(ids)):pairs.append((p,*ids[i-3:i+1]))
    p,a,b,c,y=np.array(pairs).T
    X=.4*C[3]+.28*C[36+p]+.62*C[c+8]+.35*np.roll(C[b+8],5,axis=1)+.23*np.roll(C[a+8],11,axis=1)
    return X,y
X,Y=ex(corpus);XT,YT=ex(reserve)
def probs(logits):
    v=np.exp(logits-logits.max(1,keepdims=True));return v/v.sum(1,keepdims=True)
