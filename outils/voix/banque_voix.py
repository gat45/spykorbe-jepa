#!/usr/bin/env python3
"""banque_voix.py 24/12 — pré-rendu d'une voix cible (ex. voix française de Morgan Freeman,
Benoît Allemane) SANS embarquer de modèle TTS sur la carte.

Principe : les phrases fixes du firmware (repertoire.h, persona.h, bleu.c, intentions.py,
annonces d'écoute) sont rendues HORS CARTE avec la voix cible (RVC/XTTS autorisé, ou
enregistrements), puis ce script les encode en IMA-ADPCM 16 kHz et construit le pack
BLEUPACK v1 « modeles » (voix-index + voix-gilles) attendu par main/voix.c.

Aucune voix ni poids n'est inclus ici : fournir un manifeste texte -> WAV (droits requis).
Usage :
  python banque_voix.py FW_DIR WAVS_MANIFEST.json SORTIE.bin [--base ANCIEN_PACK] [--ecoute FICHIER]
         [--rapport JSON] [--test-beep]
  manifeste JSON : {"Bonjour.": "clips/bonjour.wav", ...}  ou  [{"texte": ..., "fichier": ...}]
  --base : réutilise l'audio déjà pré-rendu des phrases absentes du manifeste (même format).
  --test-beep : mode autotest (bip synthétique pour chaque phrase, aucune voix réelle).
"""
import json, os, re, struct, sys, zlib, importlib.util
from pathlib import Path
import numpy as np

FW = Path(sys.argv[1]); MAN = Path(sys.argv[2]); SORTIE = Path(sys.argv[3])
ARGS = sys.argv[4:]
def opt(name, default=None):
    return ARGS[ARGS.index(name) + 1] if name in ARGS else default
BASE = Path(opt('--base')) if opt('--base') else None
ECOUTE = Path(opt('--ecoute')) if opt('--ecoute') else None
RAPPORT = Path(opt('--rapport')) if opt('--rapport') else None
TEST_BEEP = '--test-beep' in ARGS

def litteraux(c_src):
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
phrases = {}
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
if spec and spec.loader:
    it = importlib.util.module_from_spec(spec); spec.loader.exec_module(it)
    for nom, formes, rb, rs in it.INTENTIONS: ajoute(rb, 1); ajoute(rs, 2)
    ajoute(it.PAS_COMPRIS[0], 1); ajoute(it.PAS_COMPRIS[1], 2)
eco = FW / 'main/ecoute.h'
if eco.is_file():
    src = eco.read_text(encoding='utf-8')
    noms = litteraux(src[src.index('ec_nom[EC_N + 1]'):].split('};')[0])
    formes = [(m.group(2), int(m.group(1))) for m in re.finditer(r'\{(\d+), *"((?:[^"\\]|\\.)*)"\}', src[src.index('ec_formes['):])]
    prem = {}
    for f, c in formes: prem.setdefault(c, f)
    for c in range(len(noms) - 1):
        ajoute([f"Appuie, et dis : {prem.get(c, noms[c])}.", f"Encore une fois : {prem.get(c, noms[c])}."], 1)
    ajoute(["Je n'ai rien entendu. Recommence, plus près.", "C'est fini, j'ai tout appris. Tu peux me parler.", "C'est noté."], 1)

# --- lecture du pack de base éventuel -------------------------------------
def parse_pack(img):
    if len(img) < 16 or img[:8] != b'BLEUPACK': return {}
    n = struct.unpack_from('<I', img, 12)[0]
    out = {}
    for i in range(n):
        nom, off, taille, crc, rsv = struct.unpack_from('<16sIIII', img, 16 + 32 * i)
        nom = nom.split(b'\0')[0].decode('ascii', 'replace')
        out[nom] = img[off:off + taille]
    return out

base = {}
extra = {}
if BASE and BASE.is_file():
    bp = parse_pack(BASE.read_bytes())
    idx = bp.get('voix-index', b''); audio = bp.get('voix-gilles', b'')
    for i in range(0, len(idx), 16):
        h, o, n, r = struct.unpack_from('<IIIB3x', idx, i)
        base[h] = (audio[o:o + 4 + n // 2], n, r)
    for k, v in bp.items():
        if k not in ('voix-index', 'voix-gilles'): extra[k] = v

# --- manifeste ------------------------------------------------------------
if not TEST_BEEP:
    if not MAN.is_file():
        sys.exit(f'manifeste introuvable : {MAN}')
    m = json.loads(MAN.read_text(encoding='utf-8'))
    items = [(x['texte'], x['fichier']) for x in m] if isinstance(m, list) else list(m.items())
    clips = {}
    for t, f in items:
        p = Path(f) if Path(f).is_absolute() else (MAN.parent / f)
        clips[t] = p
else:
    clips = {}

PAS = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,
       209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,
       2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
       15289,16818,18500,20350,22385,24623,27086,29794,32767]
IDX = [-1,-1,-1,-1,2,4,6,8]
def adpcm(x):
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

def pcm16k(path):
    from scipy.io import wavfile
    from scipy.signal import resample_poly
    sr, a = wavfile.read(str(path))
    a = np.asarray(a)
    if a.ndim > 1: a = a.mean(1)
    if a.dtype.kind == 'i': x = a.astype(np.float64) / (32768.0 if a.dtype.itemsize == 2 else 128.0)
    elif a.dtype.kind == 'u': x = (a.astype(np.float64) - 128) / 128.0
    else: x = a.astype(np.float64)
    if sr != 16000:
        from math import gcd
        g = gcd(int(sr), 16000)
        x = resample_poly(x, 16000 // g, int(sr) // g)
    v = np.abs(x) > 0.02
    if v.any():
        i, j = np.argmax(v), len(v) - np.argmax(v[::-1])
        x = x[max(0, i - 960): min(len(x), j + 960)]
    rms = np.sqrt(np.mean(x ** 2) + 1e-12)
    x = x * min(10 ** (-18 / 20) / rms, 0.89 / (np.abs(x).max() + 1e-9))
    return np.clip(np.round(x * 32767), -32768, 32767).astype(np.int16)

def beep(ms=180):
    n = 16000 * ms // 1000
    t = np.arange(n) / 16000.0
    x = 0.25 * np.sin(2 * np.pi * 180 * t) * np.hanning(n)
    return np.clip(np.round(x * 32767), -32768, 32767).astype(np.int16)

idx = []; audio = bytearray(); rap = []; manquantes = []; nnew = 0
for t, reg in phrases.items():
    h = fnv(t)
    if TEST_BEEP:
        pcm = beep(); a, n = adpcm(pcm), len(pcm); nnew += 1
    elif t in clips:
        pcm = pcm16k(clips[t]); a, n = adpcm(pcm), len(pcm); nnew += 1
    elif h in base:
        a, n, _ = base[h]
    else:
        manquantes.append(t); continue
    idx.append((h, len(audio), n, reg)); audio += a
    if len(audio) % 2: audio += b'\0'
    rap.append({'reg': reg, 'ms': n // 16, 'texte': t})

if manquantes and not TEST_BEEP:
    print(f'{len(manquantes)} phrases sans clip (ni --base) :', file=sys.stderr)
    for t in manquantes[:8]: print('  -', t, file=sys.stderr)
    if len(manquantes) > 8: print(f'  ... ({len(manquantes) - 8} de plus)', file=sys.stderr)
    sys.exit(2)

idx.sort()
ib = b''.join(struct.pack('<IIIB3x', h, o, n, r) for h, o, n, r in idx)
ent = [('voix-index', ib), ('voix-gilles', bytes(audio))]
if ECOUTE and ECOUTE.is_file(): ent.append(('ecoute', ECOUTE.read_bytes()))
for k, v in extra.items():
    if k != 'ecoute' or 'ecoute' not in dict(ent): ent.append((k, v))

def pack(entrees):
    tete = bytearray(b'BLEUPACK' + struct.pack('<II', 1, len(entrees)))
    corps, off = [], 0x1000
    for nom, d in entrees:
        tete += struct.pack('<16sIIII', nom.encode(), off, len(d), zlib.crc32(d), 0)
        corps.append((off, d)); off = (off + len(d) + 0xfff) & ~0xfff
    tete += struct.pack('<I', zlib.crc32(bytes(tete)))
    img = bytearray(b'\xff' * off); img[:len(tete)] = tete
    for o, d in corps: img[o:o + len(d)] = d
    return bytes(img)

img = pack(ent)
assert len(img) <= 15 * 1024 * 1024, 'pack > 15 Mo (limite partition modeles)'
SORTIE.write_bytes(img)
dur = sum(r['ms'] for r in rap) / 1000
print(f'{len(rap)} phrases ({nnew} nouvelles), {dur:.0f} s de voix, audio {len(audio)/1e6:.2f} Mo, '
      f'pack {len(img)/1e6:.2f} Mo ({100*len(img)/(16*1024*1024):.1f} % de modeles), crc32 {zlib.crc32(img):08x}')
if RAPPORT: RAPPORT.write_text(json.dumps(rap, ensure_ascii=False, indent=1), encoding='utf-8')
