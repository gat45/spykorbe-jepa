#!/usr/bin/env python3
"""fabrique_voix.py 23/12 — pré-enregistre toutes les phrases fixes du Bleu avec Piper (voix Gilles, CC0) et construit
le pack « modeles » (BLEUPACK v1, partition 0x1000000 de la 1.75C).

Phrases : main/repertoire.h (rep_bleu, rep_soutenu, rep_ctx), main/persona.h (eg_perso_bleu, eg_perso_spykorbe),
main/bleu.c (proposals), outils/voix/intentions.py (réponses fixes, « pas compris »). Les phrases avec une mesure
réelle restent dites par PicoTTS sur la carte.
Timbre par registre : 0 neutre (Gilles tel quel), 1 le Bleu (un peu plus vif et plus haut), 2 Spykorbe (plus lent, plus grave).
Audio : 16 kHz, IMA ADPCM 4 bits (8 Ko/s). Clé : FNV-1a 32 du texte UTF-8 exact passé à bleu_dire_reg().
Usage (venv Piper) : python fabrique_voix.py FW_DIR MODELE.onnx SORTIE.bin [rapport.json] [ecoute.bin]
"""
import os, sys, re, json, struct, zlib, time, importlib.util
from pathlib import Path
import numpy as np
from scipy.signal import resample_poly

FW, MODELE, SORTIE = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
RAPPORT = Path(sys.argv[4]) if len(sys.argv) > 4 else None
ECOUTE = Path(sys.argv[5]) if len(sys.argv) > 5 else None   # modèle d'écoute (entraine_ecoute.py)

def litteraux(c_src):
    """Chaînes C (concaténées, échappements simples) dans l'ordre d'apparition."""
    out = []
    for m in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', c_src):
        b = m.group(1).encode('utf-8')
        b = re.sub(rb'\\(["\\\'nt])', lambda k: {b'"': b'"', b'\\': b'\\', b"'": b"'", b'n': b'\n', b't': b'\t'}[k.group(1)], b)
        out.append(b.decode('utf-8'))
    return out

def bloc(src, debut):
    i = src.index(debut); j = src.index('{', i); n = 0
    for k in range(j, len(src)):
        n += src[k] == '{'; n -= src[k] == '}'
        if n == 0: return src[j:k + 1]
    raise ValueError(debut)

rep = (FW / 'main/repertoire.h').read_text(encoding='utf-8')
per = (FW / 'main/persona.h').read_text(encoding='utf-8')
ble = (FW / 'main/bleu.c').read_text(encoding='utf-8')
phrases = {}   # texte -> registre
def ajoute(textes, reg):
    for t in textes:
        if '%' in t or '{mesure}' in t or len(t) < 2: continue
        phrases.setdefault(t, reg)
ajoute(litteraux(bloc(rep, 'rep_bleu[]')), 1)
ajoute(litteraux(bloc(rep, 'rep_soutenu[]')), 2)
ctx = bloc(rep, 'rep_ctx[2][CTX_N]')
ajoute(litteraux(bloc(ctx[1:], '{')), 1)
ajoute(litteraux(ctx[ctx.index('}') + 1:]), 2)
for nom, reg in (('eg_perso_bleu[]', 1), ('eg_perso_spykorbe[]', 2)):
    l = litteraux(bloc(per, nom)); ajoute(l[3::4], reg)
pr = bloc(ble, 'proposals[3][3][3]')
parts = [pr[m.start():] for m in re.finditer(r'\{\s*/\*', pr)]
for reg, p in enumerate(parts[:3]): ajoute(litteraux(bloc(p, '{'))[:9], reg)
spec = importlib.util.spec_from_file_location('intentions', Path(__file__).with_name('intentions.py'))
it = importlib.util.module_from_spec(spec); spec.loader.exec_module(it)
for nom, formes, rb, rs in it.INTENTIONS: ajoute(rb, 1); ajoute(rs, 2)
ajoute(it.PAS_COMPRIS[0], 1); ajoute(it.PAS_COMPRIS[1], 2)

# 24/12 : les annonces de l'apprentissage (main/ecoute.c, guide_annonce et enrole) ; PicoTTS ne tient plus en PSRAM Muse connectée
eco = (FW / 'main/ecoute.h').read_text(encoding='utf-8')
noms = litteraux(eco[eco.index('ec_nom[EC_N + 1]'):].split('};')[0])
formes = [(m.group(2), int(m.group(1))) for m in re.finditer(r'\{(\d+), *"((?:[^"\\]|\\.)*)"\}', eco[eco.index('ec_formes['):])]
prem = {}
for f, c in formes: prem.setdefault(c, f)
for c in range(len(noms) - 1):
    ajoute([f"Appuie, et dis : {prem.get(c, noms[c])}.", f"Encore une fois : {prem.get(c, noms[c])}."], 1)
assert len(prem) >= len(noms) - 1, 'formulations introuvables dans ecoute.h'
ajoute(["Je n'ai rien entendu. Recommence, plus près.", "C'est fini, j'ai tout appris. Tu peux me parler.", "C'est noté."], 1)

# VOIX_BASE=pack.bin : reprend tel quel l'audio des phrases déjà faites (et déjà vérifiées), ne synthétise que le reste
base = {}
if os.environ.get('VOIX_BASE'):
    pk = Path(os.environ['VOIX_BASE']).read_bytes(); en = {}
    for i in range(struct.unpack_from('<I', pk, 12)[0]):
        nom, o, n, crc, _ = struct.unpack_from('<16sIIII', pk, 16 + 32 * i)
        en[nom.rstrip(b'\0').decode()] = pk[o:o + n]; assert zlib.crc32(en[nom.rstrip(b'\0').decode()]) == crc
    for i in range(0, len(en['voix-index']), 16):
        h, o, n, r = struct.unpack_from('<IIIB', en['voix-index'], i)
        base[h] = (en['voix-gilles'][o:o + 4 + n // 2], n, r)

from piper import PiperVoice, SynthesisConfig
voix = PiperVoice.load(MODELE)
# (length_scale de synthèse, rééchantillonnage up/down) : étirer de up/down abaisse hauteur et formants d'autant.
# 23/12 nuit : Gilles est déjà à ~89 Hz ; le Bleu est remonté de 14 % (22/25) pour bien distinguer les deux.
TIMBRE = {0: (1.00, 1, 1), 1: (0.95 * 25 / 22, 22, 25), 2: (1.05 * 25 / 27, 27, 25)}

def pour_piper(t):
    return (t.replace('\u2019', "'").replace('\u2018', "'").replace('«', '').replace('»', '')
             .replace('\u2026', '...').replace('\u00a0', ' ').replace('\u202f', ' ').replace('–', ',').replace('—', ','))

BAFOUILLE = []   # 24/12 : phrases où Piper a bafouillé (durée aberrante) ; on garde la meilleure de 6 tirages
def synth_brut(t, ls):
    """Gilles bafouille parfois (prédicteur de durée instable : 4 à 6 phrases sur 233 dans le pack du 23/12, jusqu'à
    9,5 s pour une phrase de 3 s). Plausible : <= 0,17 s par phonème, plus 0,35 s par signe de ponctuation (pauses).
    Sinon on retire, bruit de durée réduit, et on garde le plus court."""
    tt = pour_piper(t)
    nph = max(1, sum(len([q for q in ph if q not in ' ˈˌ']) for ph in voix.phonemize(tt)))
    lim = (0.17 * nph + 0.35 * sum(tt.count(c) for c in '.,?!:;')) * ls + 0.3
    nw0 = voix.config.noise_w_scale; best = None
    for k in range(6):
        cfg = SynthesisConfig(length_scale=ls, noise_w_scale=nw0 * (1, 1, .7, .5, .3, 0)[k])
        a = np.concatenate([c.audio_float_array for c in voix.synthesize(tt, cfg)])
        v = np.nonzero(np.abs(a) > 0.02)[0]
        d = (v[-1] - v[0]) / voix.config.sample_rate if len(v) else 0
        if best is None or d < best[0]: best = (d, a)
        if d <= lim: return a
    BAFOUILLE.append((t, round(best[0], 2), round(lim, 2)))
    return best[1]
def synth(t, reg):
    ls, up, dn = TIMBRE[reg]
    a = synth_brut(t, ls)
    if up != dn: a = resample_poly(a, up, dn)
    v = np.abs(a) > 0.02                     # rogner les silences des bords, garder 60 ms
    if v.any():
        i, j = np.argmax(v), len(v) - np.argmax(v[::-1])
        a = a[max(0, i - 960): min(len(a), j + 960)]
    rms = np.sqrt(np.mean(a ** 2) + 1e-12)
    a = a * min(10 ** (-18 / 20) / rms, 0.89 / (np.abs(a).max() + 1e-9))   # ~ -18 dBFS, crête <= -1 dBFS
    return np.clip(np.round(a * 32767), -32768, 32767).astype(np.int16)

PAS = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,
       209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,
       2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
       15289,16818,18500,20350,22385,24623,27086,29794,32767]
IDX = [-1,-1,-1,-1,2,4,6,8]
def adpcm(x):
    """IMA ADPCM, état de départ (x[0], 0) écrit en tête ; deux échantillons par octet, poids faible d'abord."""
    pred, ix = int(x[0]), 0
    out = bytearray(struct.pack('<hBB', pred, ix, 0)); nib = []
    for s in x[1:]:
        st = PAS[ix]; d = int(s) - pred; c = 0
        if d < 0: c = 8; d = -d
        dq = st >> 3
        if d >= st: c |= 4; d -= st; dq += st
        st >>= 1
        if d >= st: c |= 2; d -= st; dq += st
        st >>= 1
        if d >= st: c |= 1; dq += st
        pred = max(-32768, min(32767, pred - dq if c & 8 else pred + dq))
        ix = max(0, min(88, ix + IDX[c & 7])); nib.append(c)
    if len(nib) % 2: nib.append(0)
    out += bytes(nib[i] | nib[i + 1] << 4 for i in range(0, len(nib), 2))
    return bytes(out)

def fnv(t):
    h = 0x811c9dc5
    for b in t.encode('utf-8'): h = ((h ^ b) * 0x01000193) & 0xffffffff
    return h

neuves = 0; t0 = time.time(); idx = []; audio = bytearray(); rap = []
for t, reg in phrases.items():
    if fnv(t) in base: a, n, _ = base[fnv(t)]
    else: pcm = synth(t, reg); a, n = adpcm(pcm), len(pcm); neuves += 1
    idx.append((fnv(t), len(audio), n, reg)); audio += a
    if len(audio) % 2: audio += b'\0'
    rap.append({'reg': reg, 'ms': n // 16, 'texte': t})
hs = [h for h, *_ in idx]
assert len(set(hs)) == len(hs), 'collision FNV'
idx.sort()
ib = b''.join(struct.pack('<IIIB3x', h, o, n, r) for h, o, n, r in idx)

def pack(entrees):   # BLEUPACK v1, même format que outils/experts/export_experts.py
    tete = bytearray(b'BLEUPACK' + struct.pack('<II', 1, len(entrees)))
    corps, off = [], 0x1000
    for nom, d in entrees:
        tete += struct.pack('<16sIIII', nom.encode(), off, len(d), zlib.crc32(d), 0)
        corps.append((off, d)); off = (off + len(d) + 0xfff) & ~0xfff
    tete += struct.pack('<I', zlib.crc32(bytes(tete)))
    img = bytearray(b'\xff' * off); img[:len(tete)] = tete
    for o, d in corps: img[o:o + len(d)] = d
    return bytes(img)

ent = [('voix-index', ib), ('voix-gilles', bytes(audio))]
if ECOUTE: ent.append(('ecoute', ECOUTE.read_bytes()))
img = pack(ent)
assert len(img) <= 15 * 1024 * 1024, "le pack doit finir avant 15 Mo : les gabarits d'écoute sont à 0xF00000"
SORTIE.write_bytes(img)
dur = sum(r['ms'] for r in rap) / 1000
print(f"{len(rap)} phrases, {dur:.0f} s de voix, audio {len(audio)/1e6:.2f} Mo, pack {len(img)/1e6:.2f} Mo "
      f"({100*len(img)/16/1024/1024:.1f} % de « modeles »), {time.time()-t0:.0f} s de calcul, crc32 {zlib.crc32(img):08x}")
print(f"  {neuves} phrases synthétisées, {len(rap) - neuves} reprises telles quelles")
for reg in (0, 1, 2): print(f"  registre {reg} : {sum(r['reg']==reg for r in rap)} phrases")
print(f"  bafouillage : {len(BAFOUILLE)} phrases restées au-delà de la durée plausible après 6 tirages")
for t, d, l in BAFOUILLE: print(f"    {d} s (plausible <= {l} s) : {t}")
if RAPPORT: RAPPORT.write_text(json.dumps(rap, ensure_ascii=False, indent=1), encoding='utf-8')
