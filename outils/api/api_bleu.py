"""API locale du Bleu — remplace Muse (LLM local + outils carte).

Deux usages, un seul serveur HTTP (clé Bearer obligatoire, sauf /health) :

1. Outils pour un LLM local (comme la version Claude de l'API) :
     GET  /tools                 -> outils au format function calling
     POST /tools/<nom>           -> exécute un outil fixe sur la carte (console USB)
2. Passerelle « Muse » : un LLM local (Ollama, llama.cpp, LM Studio...) répond
   à la place de Muse, appelle les outils de la carte et peut faire dire la
   réponse par la voix locale :
     GET  /v1/models
     POST /v1/chat/completions   (format OpenAI, sans streaming)

Lancement (PC où la carte est branchée en USB) :
    set BLEU_API_KEY=une-cle-longue-d-au-moins-24-caracteres
    py -3.12 api_bleu.py --port COM7
    py -3.12 api_bleu.py --port COM7 --llm-url http://127.0.0.1:11434/v1 --llm-model qwen2.5:7b --voice
    py -3.12 api_bleu.py --port COM7 --lan --llm-url http://127.0.0.1:11434/v1

Sécurité : l'API locale de la carte doit être explicitement activée (>api.on
ou outil Muse bleu.api). Sans le drapeau api=1 dans tune.list, tout outil
modifiant l'état ou la parole est refusé ; seules les lectures d'état passent.
Rien de ce qu'écrit le LLM n'est envoyé tel quel à la carte : seuls des noms
d'outils et des arguments validés partent vers la console. Le serveur écoute
sur 127.0.0.1 par défaut (--lan pour le réseau local). Aucun secret n'est
journalisé.
"""
import argparse
import hmac
import json
import os
import re
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

try:
    import serial  # pyserial
except ImportError:  # pragma: no cover
    serial = None

MAX_TOOL_BODY = 4096
MAX_CHAT_BODY = 65536
OUTIL_TIMEOUT = 4.0
READ_ONLY = {"bleu_status", "bleu_etat", "jepa", "poids", "latent", "liens", "ecoute", "notes_cherche"}
DEFAULT_LLM_URL = "http://192.168.1.116:1337/v1"   # serveur OpenAI-compatible du réseau local (Ollama/llama.cpp/OmniRoute...)
_MODELES = {}


def _tool(name, description, properties=None, required=None):
    return {"name": name, "description": description,
            "parameters": {"type": "object", "properties": properties or {}, "required": required or []}}


TOOLS = [
    _tool("bleu_status", "État du Bleu : orbe, world model, dernière réplique, registre."),
    _tool("bleu_etat", "État mesuré complet de la carte (SNN, JEPA, LLM, voix, écoute, registre, mémoire, température)."),
    _tool("orbe", "Allume ou éteint l'Orbe SNN (gardé après redémarrage).",
          {"etat": {"type": "string", "enum": ["on", "off"]}}, ["etat"]),
    _tool("world_model", "Allume ou coupe le world model matériel (gardé après redémarrage).",
          {"etat": {"type": "string", "enum": ["on", "off"]}}, ["etat"]),
    _tool("bleu_parle", "Le Bleu affiche une réplique tout de suite (bleu.now)."),
    _tool("bleu_spontane", "Active ou coupe la parole spontanée du Bleu.",
          {"etat": {"type": "string", "enum": ["on", "off"]}}, ["etat"]),
    _tool("bleu_dit", "Fait dire un texte par la voix locale de la carte (max 300 octets).",
          {"texte": {"type": "string", "maxLength": 300},
           "registre": {"type": "string", "enum": ["bleu", "spykorbe"]}}),
    _tool("haut_parleur", "Règle le volume 0..100 ; sans volume, le lit.",
          {"volume": {"type": "integer", "minimum": 0, "maximum": 100}}),
    _tool("jepa", "Lecture seule : base commune SNN/monde/JEPA (gain_tetes, p_skill, surprise, variance)."),
    _tool("latent", "Lecture seule : 8 axes latents, poids de l'encodeur et gain par canal."),
    _tool("liens", "Lecture seule : liens directs et indirects trouvés entre les signaux de la carte."),
    _tool("poids", "Lecture seule : poids du world model et du modèle des 11 faces (w.dump)."),
    _tool("poids_appris", "Voir ou modifier les poids appris du JEPA/SNN (bloc, ligne, colonne, valeur ; valeur=raz remet à zéro).",
          {"bloc": {"type": "string", "maxLength": 24},
           "ligne": {"type": "integer", "minimum": 0, "maximum": 256},
           "colonne": {"type": "integer", "minimum": 0, "maximum": 256},
           "valeur": {"type": "string", "maxLength": 16}},
          ["bloc"]),
    _tool("savoir", "Base de connaissances de la carte (philosophie, éloquence, biais, paradoxes, raisonnement).",
          {"sujet": {"type": "string", "maxLength": 160},
           "dire": {"type": "string", "enum": ["on", "off"]}}, ["sujet"]),
    _tool("sens", "Comprend l'intention d'une phrase française (SENS, 8,9 Ko) : 12 intentions ou inconnu si sous le seuil.",
          {"texte": {"type": "string", "minLength": 1, "maxLength": 200}}, ["texte"]),
    _tool("lettres", "Fait composer le MoE par lettres LMO1 (8,9 lettres/s en flash) à partir d'un début, et le fait dire par la voix locale (long : ~5-15 s).",
          {"amorce": {"type": "string", "minLength": 1, "maxLength": 120}}, ["amorce"]),
    _tool("culture", "Références comiques et musicales 80/90/2000 de la carte.",
          {"genre": {"type": "string", "enum": ["comique", "musique"]},
           "decennie": {"type": "string", "enum": ["80", "90", "2000"]},
           "sujet": {"type": "string", "maxLength": 60},
           "dire": {"type": "string", "enum": ["on", "off"]}}),
    _tool("registre", "Lit ou choisit la personnalité de la carte (auto, bleu, spykorbe).",
          {"mode": {"type": "string", "enum": ["auto", "bleu", "spykorbe"]}}),
    _tool("ecoute", "Demandes comprises sans Muse, exemples appris de la voix du propriétaire."),
    _tool("examen", "Examen d'écoute : passe une phrase dans la voix de synthèse (parle et modifie le score) ; sans phrase, lit le score.",
          {"phrase": {"type": "string", "maxLength": 200}, "raz": {"type": "string", "enum": ["oui"]}}),
    _tool("lecon", "Mode prof : lance une leçon d'écoute (la carte dit la demande la moins apprise).",
          {}),
    _tool("demande_apprendre", "Apprend une demande personnalisée au propriétaire (dit → réponse, max 127 octets), sans Muse.",
          {"dit": {"type": "string", "maxLength": 80}, "reponse": {"type": "string", "maxLength": 80}},
          ["dit", "reponse"]),
    _tool("discute", "Envoie un texte à l'agent local de la carte : demande reconnue et réponse locale (sans voix).",
          {"texte": {"type": "string", "maxLength": 300}}, ["texte"]),
    _tool("llm_local", "Petit LLM local de la carte (327 k) : suite d'histoire, plusieurs secondes.",
          {"debut": {"type": "string", "maxLength": 100}, "dire": {"type": "string", "enum": ["on", "off"]}}),
    _tool("notes_cherche", "Cherche un mot dans les notes et références enregistrées sur la carte.",
          {"mot": {"type": "string", "minLength": 2, "maxLength": 40}}, ["mot"]),
    _tool("muse", "Mode Muse : on (Muse + Bleu), off (Bleu seul, remplace Muse), ou lecture sans argument.",
          {"etat": {"type": "string", "enum": ["on", "off"]}}),
    _tool("prof", "Mode prof : on/off, ou lecture sans argument.",
          {"etat": {"type": "string", "enum": ["on", "off"]}}),
    _tool("voix", "Voix locale : lecture sans argument, on/off, stop.",
          {"action": {"type": "string", "enum": ["on", "off", "stop"]}}),
    _tool("api_locale", "API locale de la carte : on/off (nécessite déjà api=1 pour être modifiée), ou lecture.",
          {"etat": {"type": "string", "enum": ["on", "off"]}}),
    _tool("son_play", "Joue un son de la carte (sound.play : nom court, ex. rire).",
          {"nom": {"type": "string", "maxLength": 32}}, ["nom"]),
]
GIT_TOOL = _tool("git_note", "Ajoute une note datée à notes/bleu.md et fait un commit local (pas de push).",
                 {"texte": {"type": "string", "maxLength": 500}}, ["texte"])


class Board:
    """La carte sur la console USB : une commande fixe à la fois, réponse @ attendue."""

    def __init__(self, port):
        self.port, self.lock, self.ser = port, threading.Lock(), None

    def _open(self):
        if serial is None:
            raise RuntimeError("pyserial manquant : py -3.12 -m pip install pyserial==3.5")
        if self.ser is None or not self.ser.is_open:
            self.ser = serial.Serial()
            self.ser.port, self.ser.baudrate, self.ser.timeout = self.port, 115200, 0.2
            self.ser.dtr = self.ser.rts = False   # ouvrir le port ne redémarre pas la carte
            self.ser.open()

    def _ask(self, cmd, match, timeout):
        with self.lock:
            self._open()
            self.ser.reset_input_buffer()
            self.ser.write(f">{cmd}\n".encode("utf-8"))
            end, buf = time.monotonic() + timeout, ""
            while time.monotonic() < end:
                chunk = self.ser.read(self.ser.in_waiting or 1)
                if chunk:
                    buf += chunk.decode("utf-8", "replace")
                    while "\n" in buf:
                        line, buf = buf.split("\n", 1)
                        line = line.strip()
                        if match(line):
                            return line
            raise TimeoutError(f"pas de réponse de la carte pour {cmd.split()[0]}")

    def ask(self, cmd, want="@"):
        return self._ask(cmd, lambda l: l.startswith(want), 3.0)

    def ask_lines(self, cmd, prefix, end_mark, timeout=4.0):
        """Toutes les lignes commençant par prefix jusqu'à end_mark (réponses en plusieurs lignes)."""
        with self.lock:
            self._open()
            self.ser.reset_input_buffer()
            self.ser.write(f">{cmd}\n".encode("utf-8"))
            end, buf, out = time.monotonic() + timeout, "", []
            while time.monotonic() < end:
                chunk = self.ser.read(self.ser.in_waiting or 1)
                if not chunk:
                    continue
                buf += chunk.decode("utf-8", "replace")
                *done, buf = buf.split("\n")
                for line in done:
                    line = line.strip()
                    if line.startswith(prefix):
                        out.append(line)
                    if line.startswith(end_mark):
                        return out
            return out


def parse(line):
    """« @bleu orb=1 wm=1 ... » -> dict."""
    return dict(kv.split("=", 1) for kv in line.split()[1:] if "=" in kv)


def _txt(value, name, lo=1, hi=300, required=True):
    """Texte sûr pour la console : pas de caractère de contrôle, longueur bornée."""
    if value is None and not required:
        return ""
    if not isinstance(value, str):
        raise ValueError(f"{name} : texte attendu")
    s = value.strip()
    if len(s) < lo or len(s) > hi or re.search(r"[\x00-\x1f\x7f]", s):
        raise ValueError(f"{name} : {lo} à {hi} caractères imprimables")
    return s


def _int(value, name, lo, hi):
    if type(value) is not int or not lo <= value <= hi:
        raise ValueError(f"{name} : entier {lo}..{hi}")
    return value


def _onoff(args, name="etat"):
    v = str(args.get(name, "")).lower()
    if v not in ("on", "off"):
        raise ValueError(f"{name} : on ou off")
    return v


def _demande_api(board):
    t = board.ask("tune.list", "@tune ")
    if not t or " api=1" not in t:
        return {"ok": False, "erreur": "API locale coupée sur la carte (>api.on, ou outil Muse bleu.api)"}
    return None


def outil_json(board, nom, params=None, timeout=OUTIL_TIMEOUT):
    """Appelle un outil Link « bleu.* » par la console : >outil=NOM {json} -> @outil {json}."""
    if not re.fullmatch(r"bleu\.[a-z_]+", nom):
        raise ValueError("nom d'outil carte invalide")
    cmd = f"outil={nom}"
    if params:
        cmd += " " + json.dumps(params, ensure_ascii=False, separators=(",", ":"))
    if len(cmd.encode("utf-8")) > 1400:
        raise ValueError("arguments trop longs")
    line = board._ask(cmd, lambda l: l.startswith("@outil"), timeout)
    body = line[len("@outil"):].strip()
    try:
        rep = json.loads(body)
    except ValueError:
        raise ValueError(f"réponse illisible de la carte : {body[:80]}")
    if not rep.get("ok"):
        err = rep.get("error") or {}
        raise ValueError(f"{err.get('code', 'erreur')} : {err.get('message', body[:120])}")
    return rep.get("payload", rep)


def run_tool(board, git_repo, name, args):
    """Exécute un outil fixe. Lève ValueError/TimeoutError/... (le handler HTTP rend 400)."""
    if not isinstance(args, dict):
        raise ValueError("objet JSON attendu")
    # Fail-closed : hors lectures d'état, la carte doit avoir api=1 (vérifié à chaque appel).
    lecture = name in READ_ONLY or (name == "savoir" and args.get("dire") != "on")
    if not lecture:
        refus = _demande_api(board)
        if refus:
            return refus

    if name == "bleu_status":
        return parse(board.ask("bleu.status", "@bleu"))
    if name == "bleu_etat":
        return outil_json(board, "bleu.etat")
    if name == "orbe":
        return {"reponse": board.ask(f"orb.enable={_onoff(args)}", "@orb")}
    if name == "world_model":
        return {"reponse": board.ask(f"orb.wm={_onoff(args)}", "@orb")}
    if name == "bleu_parle":
        return parse(board.ask("bleu.now", "@bleu"))
    if name == "bleu_spontane":
        e = _onoff(args)
        return {"reponse": board.ask(f"bleu.{'on' if e == 'on' else 'off'}", "@bleu")}
    if name == "bleu_dit":
        p = {"texte": _txt(args.get("texte"), "texte", 1, 300)}
        reg = args.get("registre")
        if reg is not None:
            if reg not in ("bleu", "spykorbe"):
                raise ValueError("registre : bleu ou spykorbe")
            p["registre"] = reg
        return outil_json(board, "bleu.dis", p)
    if name == "haut_parleur":
        v = args.get("volume")
        if v is None:
            return parse(board.ask("spk.status", "@spk"))
        return parse(board.ask(f"spk.vol={_int(v, 'volume', 0, 100)}", "@spk"))
    if name == "jepa":
        return parse(board.ask("orb.jepa", "@jepa"))
    if name == "latent":
        return outil_json(board, "bleu.latent")
    if name == "liens":
        return outil_json(board, "bleu.liens")
    if name == "poids":
        lines = board.ask_lines("w.dump", "@", "@snn")
        wm = [parse(l) for l in lines if l.startswith("@wm ")]
        return {"etat": parse(next((l for l in lines if l.startswith("@w ")), "@w")),
                "world_model": [{"canal": d.get("c"), "skill": d.get("skill"), "err": d.get("err"), "wmax": d.get("wmax")} for d in wm],
                "faces": [{"face": d.get("f"), "gate": d.get("gate"), "err": d.get("err")} for d in map(parse, lines) if "f" in d]}
    if name == "poids_appris":
        p = {"bloc": _txt(args.get("bloc"), "bloc", 1, 24)}
        if args.get("valeur") is not None:
            p["valeur"] = _txt(args.get("valeur"), "valeur", 1, 16)
        if args.get("ligne") is not None:
            p["ligne"] = _int(args["ligne"], "ligne", 0, 256)
        if args.get("colonne") is not None:
            p["colonne"] = _int(args["colonne"], "colonne", 0, 256)
        if ("ligne" in p) != ("colonne" in p):
            raise ValueError("ligne et colonne vont ensemble")
        return outil_json(board, "bleu.poids", p)
    if name == "savoir":
        p = {"sujet": _txt(args.get("sujet"), "sujet", 2, 160)}
        if args.get("dire") is not None:
            p["dire"] = _onoff(args, "dire")
        return outil_json(board, "bleu.savoir", p)
    if name == "sens":
        txt = _txt(args.get("texte"), "texte", 1, 200)
        line = board.ask(f"sens={txt}", "@sens ")
        return {"reponse": line}
    if name == "lettres":
        amorce = _txt(args.get("amorce"), "amorce", 1, 120)
        line = board._ask(f"lettres={amorce}", lambda l: l.startswith("@lettres"), 30.0)
        return {"reponse": line}
    if name == "culture":
        p = {}
        for k, ok in (("genre", ("comique", "musique")), ("decennie", ("80", "90", "2000"))):
            if args.get(k) is not None:
                if args[k] not in ok:
                    raise ValueError(f"{k} : {' ou '.join(ok)}")
                p[k] = args[k]
        if args.get("sujet") is not None:
            p["sujet"] = _txt(args["sujet"], "sujet", 1, 60)
        if args.get("dire") is not None:
            p["dire"] = _onoff(args, "dire")
        return outil_json(board, "bleu.culture", p)
    if name == "registre":
        p = {}
        if args.get("mode") is not None:
            if args["mode"] not in ("auto", "bleu", "spykorbe"):
                raise ValueError("mode : auto, bleu ou spykorbe")
            p["mode"] = args["mode"]
        if not p:
            return parse(board.ask("bleu.status", "@bleu"))
        return outil_json(board, "bleu.registre", p)
    if name == "ecoute":
        return outil_json(board, "bleu.ecoute")
    if name == "examen":
        p = {}
        if args.get("phrase") is not None:
            p["phrase"] = _txt(args["phrase"], "phrase", 1, 200)
        if args.get("raz") is not None:
            if args["raz"] != "oui":
                raise ValueError("raz : oui")
            p["raz"] = "oui"
        return outil_json(board, "bleu.examen", p)
    if name == "lecon":
        return outil_json(board, "bleu.lecon")
    if name == "demande_apprendre":
        return outil_json(board, "bleu.nouvelle_demande",
                          {"dit": _txt(args.get("dit"), "dit", 1, 80),
                           "reponse": _txt(args.get("reponse"), "reponse", 1, 80)})
    if name == "discute":
        return outil_json(board, "bleu.discute", {"texte": _txt(args.get("texte"), "texte", 1, 300)})
    if name == "llm_local":
        p = {}
        if args.get("debut") is not None:
            p["debut"] = _txt(args["debut"], "debut", 1, 100)
        if args.get("dire") is not None:
            p["dire"] = _onoff(args, "dire")
        return outil_json(board, "bleu.llm", p, timeout=25.0)
    if name == "notes_cherche":
        m = _txt(args.get("mot"), "mot", 2, 40)
        if not re.fullmatch(r"[\w\- ]+", m):
            raise ValueError("mot : 2 à 40 lettres, chiffres, tirets ou espaces")
        return {"lignes": board.ask_lines(f"md.find={m}", "", "@md find end", timeout=5.0)[:60]}
    if name == "muse":
        if args.get("etat") is None:
            return parse(board.ask("muse?", "@muse "))
        return {"reponse": board.ask(f"muse={_onoff(args)}", "@muse ")}
    if name == "prof":
        if args.get("etat") is None:
            return parse(board.ask("prof", "@prof "))
        return {"reponse": board.ask(f"prof={_onoff(args)}", "@prof ")}
    if name == "voix":
        a = args.get("action")
        if a is None:
            return parse(board.ask("voix", "@voix "))
        if a not in ("on", "off", "stop"):
            raise ValueError("action : on, off ou stop")
        return parse(board.ask("voix.stop" if a == "stop" else f"voix={a}", "@voix "))
    if name == "api_locale":
        if args.get("etat") is None:
            return parse(board.ask("tune.list", "@tune "))
        return {"reponse": board.ask(f"api.{_onoff(args)}", "@api ")}
    if name == "son_play":
        nom = _txt(args.get("nom"), "nom", 1, 32)
        if not re.fullmatch(r"[a-z0-9_]+", nom):
            raise ValueError("nom : lettres minuscules, chiffres, _")
        return {"lignes": board.ask_lines(f"sound.play={nom}", "@", "@", timeout=3.0)[:10]}
    if name == "git_note" and git_repo:
        texte = re.sub(r"[\x00-\x1f]", " ", str(args.get("texte", "")))[:500].strip()
        if not texte:
            raise ValueError("texte vide")
        notes = git_repo / "notes" / "bleu.md"
        notes.parent.mkdir(exist_ok=True)
        with notes.open("a", encoding="utf-8") as f:
            f.write(f"- {datetime.now():%Y-%m-%d %H:%M} {texte}\n")
        g = ["git", "-c", "safe.directory=*", "-C", str(git_repo)]
        subprocess.run(g + ["add", str(notes)], check=True)
        subprocess.run(g + ["commit", "-q", "-m", "Note du Bleu (API locale)"], check=True)
        sha = subprocess.run(g + ["rev-parse", "--short", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
        return {"commit": sha, "pousse": False}
    raise KeyError(name)


def openai_tools(git_repo):
    tools = TOOLS + ([GIT_TOOL] if git_repo else [])
    return [{"type": "function", "function": t} for t in tools]


def _post_json(url, payload, key=None, timeout=120):
    data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    req = urllib.request.Request(url, data=data, headers={"Content-Type": "application/json"})
    if key:
        req.add_header("Authorization", f"Bearer {key}")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return json.loads(r.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        detail = e.read().decode("utf-8", "replace")[:300]
        raise RuntimeError(f"LLM HTTP {e.code} : {detail}")
    except urllib.error.URLError as e:
        raise RuntimeError(f"LLM injoignable : {e.reason}")


def _modele_auto(llm_url, llm_key):
    """Si --llm-model est vide : lit le premier modèle de GET {llm_url}/models (mis en cache)."""
    url = llm_url.rstrip("/")
    if url in _MODELES:
        return _MODELES[url]
    model = "bleu-local"
    try:
        req = urllib.request.Request(url + "/models")
        if llm_key:
            req.add_header("Authorization", "Bearer " + llm_key)
        with urllib.request.urlopen(req, timeout=8) as r:
            data = (json.loads(r.read().decode("utf-8")) or {}).get("data") or []
        if data and isinstance(data[0], dict) and data[0].get("id"):
            model = str(data[0]["id"])
        elif data and isinstance(data[0], str):
            model = data[0]
    except Exception:
        pass
    _MODELES[url] = model
    return model


def _llm_call(llm_url, llm_model, llm_key, messages, tools, temperature=None, timeout=120):
    modele = llm_model or _modele_auto(llm_url, llm_key)
    body = {"model": modele, "messages": messages, "tools": tools, "tool_choice": "auto", "stream": False}
    if temperature is not None:
        body["temperature"] = temperature
    return _post_json(llm_url.rstrip("/") + "/chat/completions", body, llm_key, timeout)


def run_chat(board, git_repo, messages, llm_url, llm_model, llm_key=None, voice=False,
             max_tours=6, temperature=None, call_fn=None):
    """Boucle de conversation qui remplace Muse : LLM local -> outils carte -> réponse finale.

    Renvoie (texte_final, journal_outils). call_fn(messages, tools) est injectable pour les tests.
    """
    if not llm_url and call_fn is None:
        raise RuntimeError("passerelle LLM non configurée : lancer avec --llm-url http://127.0.0.1:11434/v1 (Ollama)")
    if not isinstance(messages, list) or not messages or len(messages) > 60:
        raise ValueError("messages : liste non vide de 60 entrées au plus")
    msgs = []
    for m in messages:
        if not isinstance(m, dict) or m.get("role") not in ("system", "user", "assistant") or not isinstance(m.get("content"), str):
            raise ValueError("message invalide (role system/user/assistant et content texte)")
        msgs.append({"role": m["role"], "content": m["content"][:8000]})
    tools = openai_tools(git_repo)
    journal = []
    call = call_fn or (lambda ms, tl: _llm_call(llm_url, llm_model, llm_key, ms, tl, temperature))
    for _ in range(max_tours):
        rep = call(msgs, tools)
        try:
            msg = rep["choices"][0]["message"]
        except (KeyError, IndexError, TypeError):
            raise RuntimeError("réponse LLM sans choices[0].message")
        calls = msg.get("tool_calls") or []
        if not calls:
            content = (msg.get("content") or "").strip()
            if voice and content and board is not None:
                try:
                    run_tool(board, git_repo, "bleu_dit", {"texte": content[:300]})
                    journal.append({"outil": "bleu_dit", "ok": True})
                except Exception as e:  # la réponse texte reste valable même si la voix échoue
                    journal.append({"outil": "bleu_dit", "ok": False, "erreur": str(e)[:160]})
            return content, journal
        msgs.append({"role": "assistant", "content": msg.get("content") or "", "tool_calls": calls})
        for tc in calls:
            fn = (tc or {}).get("function") or {}
            nom, brut = fn.get("name"), fn.get("arguments", "{}")
            try:
                args = json.loads(brut) if isinstance(brut, str) else dict(brut)
                if not isinstance(args, dict):
                    raise ValueError("arguments JSON objet attendu")
                res = run_tool(board, git_repo, nom, args)
                ok = not (isinstance(res, dict) and res.get("ok") is False)
            except Exception as e:  # les erreurs reviennent au LLM, qui peut corriger son appel
                args, res, ok = {}, {"ok": False, "erreur": str(e)[:200]}, False
            journal.append({"outil": nom, "arguments": args, "ok": ok, "resultat": res})
            msgs.append({"role": "tool", "tool_call_id": tc.get("id", "appel"), "content": json.dumps(res, ensure_ascii=False)})
    raise RuntimeError(f"trop de tours d'outils ({max_tours})")


def make_handler(board, key, git_repo, llm=None):
    llm = llm or {}
    tools = TOOLS + ([GIT_TOOL] if git_repo else [])
    names = {t["name"] for t in tools}

    class Handler(BaseHTTPRequestHandler):
        server_version = "bleu-api/1.0"

        def log_message(self, fmt, *a):
            sys.stderr.write(f"{self.command} {self.path.split('?')[0]}\n")

        def _send(self, code, value):
            body = json.dumps(value, ensure_ascii=False).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def _ok(self):
            got = self.headers.get("Authorization", "")
            return got.startswith("Bearer ") and hmac.compare_digest(got[7:].encode(), key.encode())

        def _body(self, maxlen):
            try:
                n = int(self.headers.get("Content-Length") or 0)
            except ValueError:
                n = maxlen + 1
            if n > maxlen:
                raise OverflowError
            raw = self.rfile.read(n) if n else b"{}"
            v = json.loads(raw.decode("utf-8"))
            if not isinstance(v, dict):
                raise ValueError
            return v

        def do_GET(self):
            if self.path == "/health":
                return self._send(200, {"ok": True, "outils": len(tools), "llm": bool(llm.get("url")), "chat": "/v1/chat/completions"})
            if not self._ok():
                return self._send(401, {"error": "clé manquante"})
            if self.path == "/tools":
                return self._send(200, [{"type": "function", "function": t} for t in tools])
            if self.path in ("/v1/models", "/models"):
                models = [{"id": llm.get("model") or "bleu-local", "object": "model", "owned_by": "bleu"}]
                return self._send(200, {"object": "list", "data": models})
            if self.path == "/":
                return self._send(200, {"nom": "bleu-api", "routes": ["/health", "/tools", "/tools/<nom>", "/v1/models", "/v1/chat/completions"]})
            self._send(404, {"error": "inconnu"})

        def do_POST(self):
            if not self._ok():
                return self._send(401, {"error": "clé manquante"})
            if self.path.startswith("/tools/"):
                name = self.path[7:]
                if name not in names:
                    return self._send(404, {"error": "outil inconnu"})
                try:
                    args = self._body(MAX_TOOL_BODY)
                    self._send(200, {"ok": True, "resultat": run_tool(board, git_repo, name, args)})
                except OverflowError:
                    self._send(413, {"ok": False, "error": "trop long"})
                except (ValueError, KeyError, TimeoutError, RuntimeError, OSError, subprocess.CalledProcessError) as e:
                    self._send(400, {"ok": False, "error": str(e)[:300]})
                return
            if self.path == "/v1/chat/completions":
                try:
                    req = self._body(MAX_CHAT_BODY)
                    if req.get("stream"):
                        raise ValueError("stream=true non supporté : utiliser stream=false")
                    content, journal = run_chat(board, git_repo, req.get("messages"),
                                                llm.get("url"), llm.get("model") or req.get("model") or "",
                                                llm.get("key"), voice=bool(llm.get("voice")),
                                                max_tours=int(llm.get("max_tours") or 6), temperature=req.get("temperature"))
                    self._send(200, {"id": f"chatcmpl-{int(time.time() * 1000)}", "object": "chat.completion",
                                     "created": int(time.time()), "model": req.get("model") or llm.get("model") or "auto",
                                     "choices": [{"index": 0, "message": {"role": "assistant", "content": content},
                                                  "finish_reason": "stop"}],
                                     "bleu": {"outils": journal}})
                except OverflowError:
                    self._send(413, {"ok": False, "error": "trop long"})
                except (ValueError, RuntimeError, TypeError) as e:
                    self._send(400, {"ok": False, "error": str(e)[:300]})
                return
            self._send(404, {"error": "inconnu"})

    return Handler


def main(argv=None):
    a = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    a.add_argument("--port", required=True, help="port série de la carte, ex. COM7")
    a.add_argument("--lan", action="store_true", help="écouter le réseau local (téléphone)")
    a.add_argument("--listen-port", type=int, default=8765)
    a.add_argument("--git", type=Path, help="dépôt git local où git_note peut commiter (sans push)")
    a.add_argument("--llm-url", default=os.environ.get("BLEU_LLM_URL", DEFAULT_LLM_URL),
                   help=f"base OpenAI-compatible du LLM local (défaut : {DEFAULT_LLM_URL} ; env BLEU_LLM_URL)")
    a.add_argument("--sans-llm", action="store_true", help="désactiver la passerelle LLM (outils seuls)")
    a.add_argument("--llm-model", default=os.environ.get("BLEU_LLM_MODEL", ""),
                   help="nom du modèle ; vide = premier modèle de GET {llm-url}/models")
    a.add_argument("--llm-key", default=os.environ.get("BLEU_LLM_KEY", ""), help="clé Bearer du serveur LLM (env BLEU_LLM_KEY)")
    a.add_argument("--voice", action="store_true", help="faire dire la réponse finale par la voix locale de la carte")
    a.add_argument("--max-tours", type=int, default=6)
    x = a.parse_args(argv)
    if x.sans_llm:
        x.llm_url = ""
    key = os.environ.get("BLEU_API_KEY", "")
    if len(key) < 24:
        raise SystemExit("BLEU_API_KEY : au moins 24 caractères")
    repo = x.git.resolve() if x.git else None
    if repo and not (repo / ".git").exists():
        raise SystemExit(f"{repo} n'est pas un dépôt git")
    host = "0.0.0.0" if x.lan else "127.0.0.1"
    llm = {"url": x.llm_url, "model": x.llm_model, "key": x.llm_key, "voice": x.voice, "max_tours": x.max_tours}
    srv = ThreadingHTTPServer((host, x.listen_port), make_handler(Board(x.port), key, repo, llm))
    print(f"API du Bleu sur http://{host}:{x.listen_port} (carte {x.port}{', git ' + str(repo) if repo else ''}"
          f"{', LLM ' + x.llm_model if x.llm_url else ', sans LLM (outils seuls)'})")
    print(f"  /tools + /tools/<nom> ; /v1/chat/completions{' (voix locale)' if x.voice else ''}")
    srv.serve_forever()


if __name__ == "__main__":
    main()
