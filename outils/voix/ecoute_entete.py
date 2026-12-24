#!/usr/bin/env python3
"""ecoute_entete.py — écrit main/ecoute.h (noms, réponses, mesures) depuis intentions.py. Usage : ecoute_entete.py FW_DIR"""
import sys, importlib.util
from pathlib import Path
spec = importlib.util.spec_from_file_location('intentions', Path(__file__).with_name('intentions.py'))
it = importlib.util.module_from_spec(spec); spec.loader.exec_module(it)
MES = {'batterie': 2, 'temperature': 3, 'neurones': 4, 'memoire': 5}
def c(s): return 'NULL' if s is None else '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('{mesure}', '%s') + '"'
L = ['/* ecoute.h — GÉNÉRÉ par outils/voix/ecoute_entete.py depuis outils/voix/intentions.py : ne pas éditer. */',
     '#pragma once', '#include <stdint.h>', '#include <stddef.h>', f'#define EC_N {len(it.INTENTIONS)}   /* + 1 : « autre » */',
     'static const char *const ec_nom[EC_N + 1] = {' + ', '.join(c(n) for n, *_ in it.INTENTIONS) + ', "autre"};',
     '/* [intention][registre - 1][variante], NULL si une seule ; %s = une mesure réelle */',
     'static const char *const ec_rep[EC_N][2][2] = {']
for n, f, rb, rs in it.INTENTIONS:
    L.append(f'    /* {n} */ {{{{{c(rb[0])}, {c(rb[1] if len(rb) > 1 else None)}}}, {{{c(rs[0])}, {c(rs[1] if len(rs) > 1 else None)}}}}},')
L.append('};')
L.append('/* 0 aucune, 1 générale, 2 batterie, 3 température, 4 neurones, 5 mémoire */')
L.append('static const uint8_t ec_mesure[EC_N] = {' + ', '.join(str(MES.get(n, 1 if any('{mesure}' in r for r in rb + rs) else 0)) for n, f, rb, rs in it.INTENTIONS) + '};')
pb, ps = it.PAS_COMPRIS
L.append(f'static const char *const ec_pas_compris[2][2] = {{{{{c(pb[0])}, {c(pb[1])}}}, {{{c(ps[0])}, {c(ps[1])}}}}};')
L.append('/* Formulations d\'entraînement (intention, texte) : >ecoute.essai les fait dire par PicoTTS, voix jamais vue à l\'entraînement */')
F = [(i, t) for i, (n, fs, rb, rs) in enumerate(it.INTENTIONS) for t in fs] + [(len(it.INTENTIONS), t) for t in it.AUTRES]
L.append(f'#define EC_NF {len(F)}')
L.append('static const struct { uint8_t c; const char *t; } ec_formes[EC_NF] = {' + ', '.join(f'{{{i}, {c(t)}}}' for i, t in F) + '};')
Path(sys.argv[1], 'main/ecoute.h').write_text('\n'.join(L) + '\n', encoding='utf-8')
print(len(it.INTENTIONS), 'intentions')
