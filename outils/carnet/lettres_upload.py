#!/usr/bin/env python3
"""lettres_upload.py — envoie un modèle LMO1 (MoE par lettres) sur la SD de la carte via la console USB.

Prérequis firmware : commandes `sd.begin=`, `sd.data=`, `sd.end` (main/notes.c) et SD montée (/sdcard).
Usage :
    py -3.12 lettres_upload.py --port COM6 --fichier firmware-bin/lettres.lmo
    py -3.12 lettres_upload.py --port COM6 --fichier modele.bin --dest orbe/lettres.lmo

Le fichier est écrit en morceaux de 128 octets (base64, 1 ligne = 1 ack `@sd ok <total>`) ; en cas d'ack perdu,
la taille courante est sondée (`sd.data=` vide) puis le morceau est renvoyé — jamais dupliqué.
"""
import argparse, base64, sys, time
import serial


class Carte:
    def __init__(self, port):
        self.s = serial.Serial(port, 115200, timeout=0.3); self.s.rts = self.s.dtr = False

    def ligne(self, prefix, timeout=4.0):
        end = time.monotonic() + timeout; buf = b""
        while time.monotonic() < end:
            buf += self.s.read(self.s.in_waiting or 1)
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1); t = l.decode("utf-8", "replace").strip()
                if t.startswith(prefix):
                    return t
        return ""

    def total(self):
        for _ in range(6):
            self.s.write(b">sd.data=\n"); r = self.ligne("@sd ", 4.0)
            try:
                return int(r.split()[-1])
            except Exception:
                time.sleep(0.3)
        return None


def envoyer(port, fichier, dest):
    data = open(fichier, "rb").read(); print("fichier", fichier, len(data), "octets ->", dest, flush=True)
    c = Carte(port); c.s.reset_input_buffer()
    c.s.write(f">sd.begin={dest}\n".encode()); print(c.ligne("@sd", 3), flush=True)
    CH = 128; n = 0; i = 0; t0 = time.monotonic()
    while i < len(data):
        ch = data[i:i + CH]; exp = n + len(ch)
        c.s.write(b">sd.data=" + base64.b64encode(ch) + b"\n")
        r = c.ligne("@sd ", 4.0)
        try:
            cur = int(r.split()[-1])
        except Exception:
            cur = None
        if cur is None or cur != exp:
            cur = c.total()
        if cur == exp:
            n = exp; i += CH
        elif cur == n:
            continue
        else:
            raise SystemExit(f"incohérent: attendu {exp} ou {n}, reçu {cur}")
        if (i // CH) % 2000 == 0:
            el = max(time.monotonic() - t0, .01)
            print(f"{n}/{len(data)}  {el:.1f}s  {n/el:.0f} o/s", flush=True)
    c.s.write(b">sd.end\n"); print(c.ligne("@sd saved", 6), flush=True)
    c.s.close()


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    a.add_argument("--port", required=True); a.add_argument("--fichier", required=True)
    a.add_argument("--dest", default="orbe/lettres.lmo", help="chemin relatif à /sdcard (défaut orbe/lettres.lmo)")
    x = a.parse_args(); envoyer(x.port, x.fichier, x.dest)
