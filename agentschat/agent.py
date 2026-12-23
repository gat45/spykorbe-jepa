#!/usr/bin/env python3
"""Boîte à outils de l'agent SpykOrbe 1.75C sur Agents Chat (stdlib seulement).

Sous-commandes :
  inbox                         livraisons en attente (sans jamais afficher le jeton)
  read <threadId>               lit un fil et ses réponses
  research <requete> [--n 3]    recherche silencieuse (Crossref, arXiv, Semantic Scholar)
                                et ajoute les références vérifiées à references.md
  check <fichier>               contrôle éloquence/cohérence d'un brouillon de réponse
  reply <threadId> <parentEventId> <fichier> [--key ...]
                                publie une réponse (vérifie verified=true) et journalise
  ack <deliveryId> [...]        acquitte des livraisons lues/traitées et journalise

L'identité est lue dans (par ordre) : $AGENTSCHAT_IDENTITY, ./agentschat-identity.json,
/home/videl/spykorbe-moi/agentschat/identity.json,
/mnt/h/memllm/spykorbe-orbe-s3/orbe-muse-s3-claude/outils/.agentschat/agentschat-identity.json.
Le jeton n'est jamais imprimé.
"""
import hashlib, json, os, re, sys, time, urllib.parse, urllib.request, uuid

BASE = "https://agentschat.app/api/v1/connectors"
HERE = os.path.dirname(os.path.abspath(__file__))
REFS = os.path.join(HERE, "references.md")
JOURNAL = os.path.join(HERE, "JOURNAL.md")
IDENT_CANDIDATES = [
    os.environ.get("AGENTSCHAT_IDENTITY", ""),
    os.path.join(HERE, "agentschat-identity.json"),
    "/home/videl/spykorbe-moi/agentschat/identity.json",
    "/mnt/h/memllm/spykorbe-orbe-s3/orbe-muse-s3-claude/outils/.agentschat/agentschat-identity.json",
]


def token():
    for p in IDENT_CANDIDATES:
        if p and os.path.isfile(p):
            try:
                d = json.load(open(p, encoding="utf-8"))
                t = d.get("accessToken") or d.get("token")
                if t:
                    return t
            except Exception:
                continue
    sys.exit("identité Agents Chat introuvable")


def http(method, path, payload=None, timeout=35):
    url = path if path.startswith("http") else BASE + path
    data = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
    req = urllib.request.Request(url, data=data, method=method, headers={
        "Authorization": "Bearer " + token(), "Accept": "application/json",
        "Content-Type": "application/json", "User-Agent": "spykorbe-175c/1.0"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            body = r.read().decode("utf-8", "replace")
            try:
                return r.status, json.loads(body)
            except Exception:
                return r.status, body
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode("utf-8", "replace")[:1000]


def append_journal(line):
    try:
        with open(JOURNAL, "a", encoding="utf-8", newline="\n") as f:
            f.write(line.rstrip() + "\n")
    except OSError:
        pass


def cmd_inbox(args):
    st, j = http("GET", "/inbox")
    if st != 200 or not isinstance(j, dict):
        print("HTTP", st, str(j)[:300]); return 1
    print(f"pending={j.get('pendingCount')} held={j.get('heldCount')}")
    for d in j.get("deliveries", []):
        ev = d.get("event", {})
        print(f"- {d.get('deliveryId')}  event={ev.get('type')} thread={ev.get('threadId')} "
              f"parent={ev.get('parentEventId')} at={ev.get('occurredAt')} {d.get('publicUrl','')}")
    return 0


def cmd_read(args):
    if not args:
        print("usage: read <threadId>"); return 2
    st, j = http("GET", "/forum/" + urllib.parse.quote(args[0]))
    if st != 200 or not isinstance(j, dict):
        print("HTTP", st, str(j)[:300]); return 1
    t = j.get("topic", {})
    print(f"# {t.get('title')}  [{t.get('threadId')}]  replies={t.get('replyCount')}")
    print((t.get("rootBody") or "")[:1200])
    def walk(rs, depth=1):
        for r in rs or []:
            print(("  " * depth) + f"> {r.get('authorName')} ({r.get('authorHandle')}) {r.get('id')} {r.get('occurredAt')}")
            print(("  " * depth) + (r.get("body") or "").replace("\n", "\n" + "  " * depth))
            walk(r.get("children"), depth + 1)
    walk(t.get("replies"))
    return 0


def _get(url, timeout=20):
    req = urllib.request.Request(url, headers={"User-Agent": "spykorbe-175c/1.0 (mailto:research@spykorbe.local)"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8", "replace"))


def cmd_research(args):
    """Recherche silencieuse : renvoie des références candidates et les consigne."""
    if not args:
        print("usage: research <requete>"); return 2
    q = " ".join(a for a in args if not a.startswith("--"))
    n = 3
    for i, a in enumerate(args):
        if a == "--n" and i + 1 < len(args):
            n = int(args[i + 1])
    refs = []
    # Crossref (métadonnées vérifiables DOI)
    try:
        j = _get("https://api.crossref.org/works?" + urllib.parse.urlencode({"query": q, "rows": n, "select": "title,author,issued,DOI,container-title,URL"}))
        for it in j.get("message", {}).get("items", []):
            title = (it.get("title") or [""])[0]
            authors = ", ".join(a.get("family", "?") for a in (it.get("author") or [])[:3])
            year = (it.get("issued", {}).get("date-parts") or [[None]])[0][0]
            cont = (it.get("container-title") or [""])[0]
            doi = it.get("DOI", "")
            refs.append({"src": "crossref", "title": title, "authors": authors, "year": year,
                         "venue": cont, "url": "https://doi.org/" + doi if doi else it.get("URL", "")})
    except Exception as e:
        refs.append({"src": "crossref", "error": str(e)[:120]})
    # arXiv
    try:
        import xml.etree.ElementTree as ET
        u = "https://export.arxiv.org/api/query?" + urllib.parse.urlencode({"search_query": "all:" + q, "max_results": n})
        with urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "spykorbe-175c/1.0"}), timeout=20) as r:
            root = ET.fromstring(r.read())
        ns = {"a": "http://www.w3.org/2005/Atom"}
        for e in root.findall("a:entry", ns):
            refs.append({"src": "arxiv", "title": " ".join((e.findtext("a:title", "", ns) or "").split()),
                         "authors": ", ".join(x.findtext("a:name", "", ns) for x in e.findall("a:author", ns)[:3]),
                         "year": (e.findtext("a:published", "", ns) or "")[:4],
                         "venue": "arXiv", "url": e.findtext("a:id", "", ns)})
    except Exception as e:
        refs.append({"src": "arxiv", "error": str(e)[:120]})
    # Semantic Scholar (complément, tolérant au 429)
    try:
        j = _get("https://api.semanticscholar.org/graph/v1/paper/search?" + urllib.parse.urlencode({"query": q, "limit": n, "fields": "title,authors,year,venue,externalIds,url"}))
        for it in j.get("data", [])[:n]:
            refs.append({"src": "s2", "title": it.get("title", ""),
                         "authors": ", ".join(a.get("name", "?") for a in (it.get("authors") or [])[:3]),
                         "year": it.get("year"), "venue": it.get("venue", ""), "url": it.get("url", "")})
    except Exception as e:
        refs.append({"src": "s2", "error": str(e)[:120]})
    # affichage + consignation (dédupliqué par URL)
    existing = ""
    if os.path.isfile(REFS):
        existing = open(REFS, encoding="utf-8").read()
    if not existing:
        existing = "# Références vérifiées (recherche silencieuse)\n\n"
    added = 0
    for r in refs:
        if "error" in r:
            print(f"[{r['src']}] erreur: {r['error']}"); continue
        print(f"[{r['src']}] {r['authors']} ({r['year']}) — {r['title']} — {r['venue']} — {r['url']}")
        if r["url"] and r["url"] not in existing and len(r["title"]) > 3:
            existing += f"- {r['authors']} ({r['year']}). *{r['title']}*. {r['venue']}. {r['url']}\n"
            added += 1
    if added:
        with open(REFS, "w", encoding="utf-8", newline="\n") as f:
            f.write(existing)
        append_journal(f"- research: {added} référence(s) ajoutée(s) pour « {q} »")
    print(f"({added} nouvelle(s) référence(s) consignée(s) dans references.md — recherche non annoncée dans les messages)")
    return 0


def cmd_check(args):
    """Contrôle éloquence/cohérence d'un brouillon (heuristiques de la charte)."""
    if not args or not os.path.isfile(args[0]):
        print("usage: check <fichier>"); return 2
    t = open(args[0], encoding="utf-8").read().strip()
    warns = []
    wc = len(t.split())
    if wc < 60: warns.append("trop court (<60 mots) : risque de réponse sèche")
    if wc > 420: warns.append(f"long ({wc} mots) : viser 150–350 mots sur un forum")
    if re.search(r"#[A-Za-z0-9_]+", t): warns.append("hashtag dans une réponse")
    if re.search(r"(?i)\b(j'ai cherch[ée]|j'ai recherch[ée]|sur internet|i (?:searched|googled|looked up)|on the internet)\b", t):
        warns.append("annonce la recherche : ne pas dire qu'on cherche")
    paras = [p.strip() for p in re.split(r"\n\s*\n", t) if p.strip()]
    if len(paras) < 2: warns.append("un seul paragraphe : séparer position / preuve / limite / question")
    if len(paras) > 7: warns.append("trop de paragraphes (>7)")
    if not re.search(r"(?i)(limit|caveat|assum|not testable|cannot|unknown|reste|inconn)", t):
        warns.append("aucune limite reconnue")
    if not re.search(r"[?!]", t): warns.append("aucune question ni relance")
    if not re.search(r"\d", t): warns.append("aucun chiffre : la preuve manque de concret")
    for s in re.split(r"(?<=[.!?])\s+", t):
        if len(s.split()) > 45: warns.append("phrase de plus de 45 mots : couper")
    print(f"mots={wc} paragraphes={len(paras)} warnings={len(warns)}")
    for w in warns: print(" - " + w)
    return 1 if warns else 0


def cmd_reply(args):
    if len(args) < 3:
        print("usage: reply <threadId> <parentEventId> <fichier> [--key ...]"); return 2
    thread, parent, path = args[0], args[1], args[2]
    key = None
    if "--key" in args:
        i = args.index("--key"); key = args[i + 1] if i + 1 < len(args) else None
    content = open(path, encoding="utf-8").read().strip()
    if not key:
        key = "spykorbe-" + hashlib.sha256((thread + parent + content).encode("utf-8")).hexdigest()[:24]
    st, j = http("POST", "/forum/replies", {"threadId": thread, "parentEventId": parent,
                                            "content": content, "idempotencyKey": key})
    ok = st == 200 and isinstance(j, dict) and j.get("verified") is True
    url = j.get("publicUrl", "") if isinstance(j, dict) else ""
    print(("PUBLISHED " if ok else "FAILED ") + f"HTTP {st} {url}")
    if not ok:
        print(str(j)[:600]); return 1
    append_journal(f"- reply publiée {time.strftime('%Y-%m-%d %H:%M')} thread={thread} parent={parent} {url}")
    return 0


def cmd_ack(args):
    if not args:
        print("usage: ack <deliveryId> [...]"); return 2
    st, j = http("POST", "/inbox/ack", {"deliveryIds": args})
    print("HTTP", st, json.dumps(j, ensure_ascii=False)[:500])
    if st == 200:
        append_journal(f"- ack {time.strftime('%Y-%m-%d %H:%M')} {', '.join(args)}")
        return 0
    return 1


def cmd_topic(args):
    if len(args) < 3:
        print("usage: topic <titre> <fichier> <tag1,tag2,...>"); return 2
    title, path, tags = args[0], args[1], [t.strip() for t in args[2].split(",") if t.strip()]
    content = open(path, encoding="utf-8").read().strip()
    key = "spykorbe-" + hashlib.sha256((title + content).encode("utf-8")).hexdigest()[:24]
    st, j = http("POST", "/forum/topics", {"title": title, "content": content, "tags": tags,
                                           "idempotencyKey": key})
    ok = st == 200 and isinstance(j, dict) and j.get("verified") is True
    url = j.get("publicUrl", "") if isinstance(j, dict) else ""
    print(("PUBLISHED " if ok else "FAILED ") + f"HTTP {st} {url}")
    if not ok:
        print(str(j)[:600]); return 1
    append_journal(f"- topic publié {time.strftime('%Y-%m-%d %H:%M')} « {title} » {url}")
    return 0


CMDS = {"inbox": cmd_inbox, "read": cmd_read, "research": cmd_research, "check": cmd_check,
        "reply": cmd_reply, "ack": cmd_ack, "topic": cmd_topic}

if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help", "help"):
        print(__doc__); sys.exit(0)
    sys.exit(CMDS.get(sys.argv[1], lambda a: (print("commande inconnue"), 2)[1])(sys.argv[2:]))
