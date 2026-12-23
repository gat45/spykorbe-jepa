#!/usr/bin/env python3
"""Pack des modèles du Bleu, hors de l'application : LLM, Engram, ressources de la voix.

Entrées : transformer_q8.h, orbe_engram_q8.h (exports P4, ici), et les deux .bin PicoTTS fr-FR.
Sorties : experts.bin (à écrire à 0xC30000 : 2e moitié de la partition « files ») et
          main/llm/llm_poids.h (disposition des poids, générée ; à recompiler si les tailles changent).
Format : « BLEUPACK », u32 version, u32 n, puis n entrées {char nom[16]; u32 off, taille, crc32, 0},
         u32 crc32 de tout ce qui précède. Chaque modèle commence sur un secteur de 4 Kio."""
import argparse, re, struct, zlib
from pathlib import Path
import numpy as np

ICI = Path(__file__).resolve().parent
FW = ICI.parents[1] / "projet/firmware/esp32s3-175/firmware-deux-personnalites/firmware"
MAX = 2 * 1024 * 1024

def tableaux(src):
    """[(nom, dtype, valeurs)] dans l'ordre ; un scalaire est un tableau de 1 avec scalaire=True."""
    out = []
    for m in re.finditer(r"static const (int8_t|float) (\w+)(?:\[(\d+)\])?\s*=\s*(\{.*?\}|[^;{]+);", src, re.S):
        ty, nom, n, corps = m.groups()
        v = np.array([float(x.rstrip("fF")) for x in corps.strip("{} \n").replace("\n", "").split(",") if x.strip()])
        if n: assert len(v) == int(n), (nom, len(v), n)
        out.append((nom, np.float32 if ty == "float" else np.int8, v, n is None))
    return out

def structure(nom_struct, ptr, tabs):
    tabs = sorted(tabs, key=lambda t: t[1] is np.int8)          # float d'abord : aucun remplissage
    blob = b"".join(v.astype(d).tobytes() for _, d, v, _ in tabs)
    ch = "".join(f"    {'float' if d is np.float32 else 'int8_t'} {n}{'' if s else f'[{len(v)}]'};\n" for n, d, v, s in tabs)
    pad = -len(blob) % 4
    if pad: ch += f"    int8_t rempli_[{pad}];\n"; blob += b"\0" * pad
    h = f"typedef struct {{\n{ch}}} {nom_struct};\n_Static_assert(sizeof({nom_struct}) == {len(blob)}, \"disposition du pack\");\n"
    h += f"extern const {nom_struct} *{ptr};\n" + "".join(f"#define {n} ({ptr}->{n})\n" for n, *_ in tabs)
    return h, blob

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--transformer", type=Path, default=ICI / "transformer_q8.h")
    ap.add_argument("--engram", type=Path, default=ICI / "orbe_engram_q8.h")
    ap.add_argument("--sortie", type=Path, default=ICI / "experts.bin")
    ap.add_argument("--entete", type=Path, default=FW / "main/llm/llm_poids.h")
    a = ap.parse_args()
    st, se = a.transformer.read_text(encoding="utf-8"), a.engram.read_text(encoding="utf-8")
    ht, bt = structure("tr_poids_t", "tr_p", [t for t in tableaux(st) if t[0] != "TR_SCALE_WTE"])
    # Engram : ses échelles sont des #define ; elles passent aussi dans le pack
    defs = {k: float(v) for k, v in re.findall(r"#define (ORBE_ENGRAM_SCALE_\w+) \(([-\d.e+]+)f\)", se)}
    assert len(defs) == 4, defs
    he, be = structure("eng_poids_t", "eng_p", tableaux(se) + [(k, np.float32, np.array([v]), True) for k, v in defs.items()])
    dims = "\n".join(l for l in (st + "\n" + se).splitlines() if re.match(r"#define (TR_(VOCAB|T|D|L|H|HD|F)|ORBE_ENGRAM_(D|TABLE_SIZE|NGRAM|VOCAB)) \d", l))
    a.entete.write_text("/* Généré par outils/experts/export_experts.py : disposition des poids dans le pack. */\n#pragma once\n#include <stdint.h>\n"
                        + dims + "\n" + ht + he, encoding="utf-8", newline="\n")
    lang = FW / "components/picotts/pico/lang"
    ent = [("transformer", bt), ("engram", be), ("voix-ta", (lang / "fr-FR_ta.bin").read_bytes()), ("voix-sg", (lang / "fr-FR_nk0_sg.bin").read_bytes())]
    tete = 16 + 32 * len(ent) + 4
    off, corps, table = 4096, b"", b""
    for nom, d in ent:
        table += struct.pack("<16sIIII", nom.encode(), off, len(d), zlib.crc32(d), 0)
        bloc = d + b"\xff" * (-len(d) % 4096); corps += bloc
        print(f"{nom:12s} off=0x{off:06x} taille={len(d):8d} crc={zlib.crc32(d):08x}"); off += len(bloc)
    h = b"BLEUPACK" + struct.pack("<II", 1, len(ent)) + table
    h += struct.pack("<I", zlib.crc32(h)); assert len(h) == tete
    pack = h + b"\xff" * (4096 - len(h)) + corps
    assert len(pack) <= MAX, f"pack trop grand : {len(pack)} > {MAX}"
    a.sortie.write_bytes(pack)
    print(f"{a.sortie} : {len(pack)} octets sur {MAX} ({100 * len(pack) / MAX:.1f} %)")

if __name__ == "__main__":
    main()
