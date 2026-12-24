#!/usr/bin/env python3
"""Corpus du modèle « Carnet » : LeCarnet (2 M histoires, ODC-BY, MaxLSB/LeCarnet) + nos textes (références 80-90-2000,
répertoire, blagues, réponses de l'écoute, persona). BPE octet à 2048 jetons, même découpage et même format que
lang-fr/bpe.py (lu, jamais modifié), donc lisible par orbe_bpe.c. Écrit des jetons uint16 hors du dépôt."""
import sys, re, json, random, time
from pathlib import Path
import numpy as np, pyarrow.parquet as pq
sys.path.insert(0, "H:/memllm/projects/p4/lang-fr"); sys.dont_write_bytecode = True
import bpe
ICI = Path(__file__).resolve().parent
LC = Path("H:/memllm/donnees-tiers/lecarnet"); OUT = LC / "tok"
FW = ICI.parents[1] / "projet/firmware/esp32s3-175/firmware-deux-personnalites/firmware/main"
EOS = "\n\n"
def nos_textes():
    out = []
    for f, m in (("refs_annees.h", 4), ("repertoire.h", 25), ("cult_jokes.h", 25), ("persona.h", 40), ("ecoute.h", 12), ("evergost_corpus.h", 25)):
        s = (FW / f).read_text(encoding="utf-8")
        v = [x.replace('\\"', '"').replace("’", "'") for x in re.findall(r'"((?:[^"\\]|\\.)*)"', s)]
        v = [x for x in v if len(x) >= m and " " in x and "%" not in x and "\\" not in x]
        if f == "refs_annees.h":   # fait + vanne d'une même référence
            v = [x for x in v if x[-1] in ".?!"][:144]; v = [a + " " + b for a, b in zip(v[::2], v[1::2])]
        out += v
    return list(dict.fromkeys(out))
def main():
    t0 = time.time(); random.seed(0)
    tr = [f for f in sorted((LC / "data").glob("train-*.parquet"))]
    val = pq.read_table(LC / "data/validation-00000-of-00001.parquet").column("text").to_pylist()
    nous = nos_textes(); random.shuffle(nous); k = len(nous) // 4
    nous_test, nous_tr = nous[:k], nous[k:]
    def lots(p, n=4000):   # par petits morceaux : la RAM du PC est presque pleine
        for b in pq.ParquetFile(p).iter_batches(batch_size=n, columns=["text"]): yield b.column(0).to_pylist()
    ech = []
    for b in lots(tr[0]):
        ech += b
        if len(ech) >= 60000: break
    tok = bpe.train_bpe(ech + nous_tr * 3, 2048)
    bpe.save(tok, OUT / "carnet_bpe2048.json"); print(f"BPE 2048 : {time.time()-t0:.0f} s", flush=True)
    cache = {}
    def enc(t):
        ids = []
        for ch in bpe.CHUNK_RE.findall(t):
            r = cache.get(ch)
            if r is None: r = cache[ch] = bpe.encode(ch, tok)
            ids += r
        return ids
    eos = enc(EOS); json.dump({"eos": eos, "nous_test": nous_test, "nous_tr": nous_tr}, open(OUT / "meta.json", "w", encoding="utf-8"), ensure_ascii=False)
    def ecrit(nom, textes):
        buf = []
        for t in textes: buf += enc(t.strip()) + eos
        a = np.array(buf, dtype=np.uint16); a.tofile(OUT / f"{nom}.u16"); return len(textes), len(a)
    print("validation", ecrit("val", val), "nous_tr", ecrit("nous_tr", nous_tr), "nous_test", ecrit("nous_test", nous_test), flush=True)
    n = 0; L = 0
    with open(OUT / "train.u16", "wb") as f:
        for p in tr:
            for col in lots(p):
                buf = []
                for t in col: buf += enc(t.strip()) + eos
                a = np.array(buf, dtype=np.uint16); a.tofile(f); n += len(col); L += len(a)
            print(f"{p.name} : {n} histoires, {L/1e6:.0f} M jetons, {time.time()-t0:.0f} s, cache {len(cache)}", flush=True)
    print("caracteres par jeton (validation) :", round(sum(map(len, val)) / np.fromfile(OUT / "val.u16", np.uint16).size, 2))
if __name__ == "__main__": main()
