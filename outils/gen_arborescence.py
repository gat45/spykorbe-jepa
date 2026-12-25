#!/usr/bin/env python3
"""gen_arborescence.py — arborescence détaillée du dépôt spykorbe-jepa (fichiers, tailles, dossiers)."""
import os, pathlib, datetime
ROOT = pathlib.Path(__file__).resolve().parents[1]
EXC = {'.git', '__pycache__'}
lines = ["# Arborescence détaillée — spykorbe-jepa", "", f"Généré le {datetime.date.today().isoformat()} par `outils/gen_arborescence.py`.", ""]
tot = nf = 0
by_top = {}
for dp, dn, fn in os.walk(ROOT):
    dn[:] = sorted(d for d in dn if d not in EXC)
    fn = sorted(f for f in fn if not f.startswith('.TransportFrameCodec'))
    rel = pathlib.Path(dp).relative_to(ROOT)
    if str(rel) == '.': rel = pathlib.Path('')
    size = sum((pathlib.Path(dp) / f).stat().st_size for f in fn)
    tot += size; nf += len(fn)
    for f in fn: by_top[str(rel.parts[0]) if rel.parts else '.'] = by_top.get(str(rel.parts[0]) if rel.parts else '.', 0) + (pathlib.Path(dp) / f).stat().st_size
    if fn or str(rel) == '':
        lines.append(f"\n## {rel if str(rel) else '(racine)'}")
        lines.append("")
        if fn:
            lines.append("| Fichier | Octets |")
            lines.append("|---|---:|")
            for f in fn:
                s = (pathlib.Path(dp) / f).stat().st_size
                lines.append(f"| {f} | {s} |")
lines.insert(3, f"Total : **{nf} fichiers**, **{tot / 1024 / 1024:.2f} Mio**. Répartition : " + ", ".join(f"{k} {v/1024:.0f} Kio" for k, v in sorted(by_top.items(), key=lambda kv: -kv[1])[:12]) + ".")
(ROOT / 'ARBORESCENCE.md').write_text('\n'.join(lines) + '\n', encoding='utf-8')
print('ARBORESCENCE.md :', nf, 'fichiers,', round(tot/1024/1024,2), 'Mio')
