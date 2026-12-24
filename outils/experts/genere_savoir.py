#!/usr/bin/env python3
"""genere_savoir.py — à partir de outils/experts/savoir_philo.json, écrit firmware/main/savoir.h
(base de connaissances embarquée : philosophie, éloquence, biais, paradoxes, raisonnement).
Usage : python genere_savoir.py [SORTIE.h]"""
import json, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
J = HERE / 'savoir_philo.json'
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parents[1] / 'firmware/main/savoir.h'
H = json.loads(J.read_text(encoding='utf-8'))
def cstr(s): return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'
L = []
L.append('/* savoir.h — GÉNÉRÉ par outils/experts/genere_savoir.py depuis outils/experts/savoir_philo.json. Ne pas éditer. */')
L.append('#pragma once')
L.append('#include <stddef.h>')
L.append('#include <stdbool.h>')
L.append('#include <stdio.h>')
L.append('#include <string.h>')
L.append('#include <ctype.h>')
L.append('')
L.append('typedef struct { const char *categorie, *terme, *definition, *exemple, *usage; } savoir_carte_t;')
L.append('static const savoir_carte_t SAVOIR[] = {')
for x in H:
    L.append('  {%s, %s, %s, %s, %s},' % (cstr(x['categorie']), cstr(x['terme']), cstr(x['definition']), cstr(x['exemple']), cstr(x['usage'])))
L.append('};')
L.append('#define SAVOIR_N ((int)(sizeof SAVOIR / sizeof *SAVOIR))')
L.append(r'''
/* minuscules UTF-8 des lettres accentuées courantes + ASCII, pour une recherche insensible à la casse */
static void sv_lower(const char *s, char *o, size_t cap) {
    size_t j = 0;
    while (*s && j + 1 < cap) {
        unsigned char c = (unsigned char)*s;
        if (c >= 'A' && c <= 'Z') { o[j++] = (char)(c + 32); s++; continue; }
        if ((unsigned char)s[0] == 0xC3 && (unsigned char)s[1]) {
            unsigned char d = (unsigned char)s[1];
            if (d >= 0x80 && d <= 0x9E) d += 0x20;   /* À-Þ -> à-þ (sauf ×) */
            if ((unsigned char)s[0] == 0xC5 && d) { }
            if (j + 2 < cap) { o[j++] = (char)c; o[j++] = (char)d; }
            s += 2; continue;
        }
        if ((unsigned char)s[0] == 0xC5 && (unsigned char)s[1]) { /* Œ -> œ */
            unsigned char d = (unsigned char)s[1];
            if (d == 0x92) d = 0x93;
            if (j + 2 < cap) { o[j++] = (char)c; o[j++] = (char)d; }
            s += 2; continue;
        }
        o[j++] = (char)c; s++;
    }
    o[j] = 0;
}
static bool sv_contient(const char *hay, const char *mot) {
    return mot && *mot && strstr(hay, mot) != NULL;
}
static const savoir_carte_t *savoir_trouve(const char *q) {
    static const char *const cat[5] = {"philosophie", "eloquence", "biais", "paradoxe", "raisonnement"};
    char nq[160], nt[128], nc[64], nd[512], ne[512], nu[512];
    sv_lower(q ? q : "", nq, sizeof nq);
    const savoir_carte_t *best = NULL; int bs = 0;
    for (int i = 0; i < SAVOIR_N; i++) {
        const savoir_carte_t *c = &SAVOIR[i];
        sv_lower(c->terme, nt, sizeof nt); sv_lower(c->definition, nd, sizeof nd);
        sv_lower(c->exemple, ne, sizeof ne); sv_lower(c->usage, nu, sizeof nu);
        int sc = 0;
        if (sv_contient(nq, nt)) sc += 20;
        for (int k = 0; k < 5; k++) { sv_lower(cat[k], nc, sizeof nc); if (sv_contient(nq, nc)) sc += 4; }
        /* mots de la requête (>=4) retrouvés dans le terme / la définition */
        char tmp[160]; strncpy(tmp, nq, sizeof tmp - 1); tmp[sizeof tmp - 1] = 0;
        for (char *m = strtok(tmp, " ,.;:!?'\""); m; m = strtok(NULL, " ,.;:!?'\"")) {
            if (strlen(m) < 4) continue;
            if (sv_contient(nt, m)) sc += 8;
            else if (sv_contient(nd, m)) sc += 3;
            else if (sv_contient(ne, m) || sv_contient(nu, m)) sc += 1;
        }
        if (sc > bs) { bs = sc; best = c; }
    }
    return bs >= 3 ? best : NULL;
}
static bool savoir_texte(const char *q, char *out, size_t cap) {
    const savoir_carte_t *c = savoir_trouve(q);
    if (!c) return false;
    snprintf(out, cap, "%s — %s : %s Exemple : %s Usage : %s", c->categorie, c->terme, c->definition, c->exemple, c->usage);
    return true;
}
static int savoir_liste(const char *cat, char *out, size_t cap) {
    int n = 0; size_t w = 0;
    if (cap) out[0] = 0;
    for (int i = 0; i < SAVOIR_N; i++) {
        if (cat && *cat && strcmp(cat, SAVOIR[i].categorie)) continue;
        w += (size_t)snprintf(out + w, w < cap ? cap - w : 0, "%s%s", n ? ", " : "", SAVOIR[i].terme);
        n++;
    }
    return n;
}
static bool savoir_console(const char *line) {
    if (!strncmp(line, "savoir=", 7) || !strcmp(line, "savoir")) {
        char out[1400];
        if (!strncmp(line, "savoir=", 7) && line[7]) {
            if (savoir_texte(line + 7, out, sizeof out)) printf("@savoir %s\n", out);
            else printf("@savoir inconnu (essayer : philosophie, eloquence, biais, paradoxe, raisonnement)\n");
        } else {
            static const char *const cat[5] = {"philosophie", "eloquence", "biais", "paradoxe", "raisonnement"};
            for (int k = 0; k < 5; k++) { savoir_liste(cat[k], out, sizeof out); printf("@savoir %s : %s\n", cat[k], out); }
        }
        fflush(stdout); return true;
    }
    return false;
}
''')
OUT.write_text('\n'.join(L) + '\n', encoding='utf-8', newline='\n')
print(f'{OUT} : {len(H)} cartes')
