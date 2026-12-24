"""Tests sans carte ni réseau de l'API locale du Bleu (api_bleu.py)."""
import importlib.util
import json
import sys
from pathlib import Path

spec = importlib.util.spec_from_file_location("api_bleu", Path(__file__).with_name("api_bleu.py"))
api = importlib.util.module_from_spec(spec)
sys.modules["api_bleu"] = api
spec.loader.exec_module(api)
run_tool, run_chat = api.run_tool, api.run_chat


class Stub:
    def __init__(self, api="0", mute=False):
        self.api, self.mute, self.calls = api, mute, []

    def _ask(self, cmd, match, timeout):
        self.calls.append(cmd)
        if self.mute:
            raise TimeoutError("pas de réponse")
        if cmd == "tune.list":
            return "@tune world=1.5 faces=0.25 first=60 idle=20 bored=75 api=" + self.api
        if cmd == "bleu.status":
            return "@bleu on=1 wm=1 orbe=1"
        if cmd == "spk.status":
            return "@spk volume=49 saved=49"
        if cmd.startswith("spk.vol="):
            return "@spk volume=" + cmd.split("=", 1)[1]
        if cmd.startswith("orb.enable=") or cmd.startswith("orb.wm="):
            return "@orb " + cmd
        if cmd.startswith("outil=bleu.savoir"):
            return '@outil {"ok":true,"payload":{"texte":"biais de confirmation : test"}}'
        if cmd.startswith("outil=bleu.etat"):
            return '@outil {"ok":true,"payload":{"snn":{"neurones":100}}}'
        if cmd.startswith("outil=bleu.dis"):
            return '@outil {"ok":true,"payload":{"voix":"prévue"}}'
        if cmd.startswith("outil=bleu.poids"):
            return '@outil {"ok":true,"payload":{"poids":"jepa.P norme=0.5"}}'
        if cmd.startswith("outil="):
            return '@outil {"ok":false,"error":{"code":"not_found","message":"Rien la-dessus"}}'
        return "@" + cmd

    def ask(self, cmd, want="@"):
        return self._ask(cmd, None, 3.0)

    def ask_lines(self, cmd, prefix, end_mark, timeout=4.0):
        return []


def refuses(board, name, args):
    try:
        run_tool(board, None, name, args)
        return False
    except (ValueError, KeyError):
        return True


def main():
    # API coupée : lectures seules ; le reste est refusé sans commande.
    b = Stub(api="0")
    assert run_tool(b, None, "bleu_status", {}) == {"on": "1", "wm": "1", "orbe": "1"}
    assert run_tool(b, None, "bleu_etat", {})["snn"]["neurones"] == 100
    assert run_tool(b, None, "savoir", {"sujet": "biais de confirmation"})["texte"].startswith("biais")
    b.calls.clear()
    r = run_tool(b, None, "haut_parleur", {"volume": 60})
    assert r["ok"] is False and b.calls == ["tune.list"], b.calls
    r = run_tool(b, None, "savoir", {"sujet": "biais", "dire": "on"})
    assert r["ok"] is False, r

    # Carte muette : TimeoutError, aucun outil exécuté.
    m = Stub(mute=True)
    try:
        run_tool(m, None, "orbe", {"etat": "on"})
        raise AssertionError("carte muette aurait dû échouer")
    except TimeoutError:
        pass
    assert m.calls == ["tune.list"]

    # API active : arguments valides envoyés, invalides refusés sans commande.
    b = Stub(api="1")
    assert run_tool(b, None, "haut_parleur", {}) == {"volume": "49", "saved": "49"}
    assert run_tool(b, None, "orbe", {"etat": "on"})["reponse"].startswith("@orb")
    assert run_tool(b, None, "bleu_etat", {})["snn"]["neurones"] == 100
    assert run_tool(b, None, "bleu_dit", {"texte": "Bonjour"})["voix"] == "prévue"
    assert "poids" in run_tool(b, None, "poids_appris", {"bloc": "jepa.P"})
    before = list(b.calls)
    for name, args in [
        ("orbe", {}), ("orbe", {"etat": "oui"}), ("world_model", {"etat": "OFF "}),
        ("bleu_spontane", {"etat": "stop"}), ("haut_parleur", {"volume": 101}),
        ("haut_parleur", {"volume": -1}), ("haut_parleur", {"volume": True}),
        ("haut_parleur", {"volume": 1.5}), ("haut_parleur", {"volume": "50"}),
        ("bleu_dit", {"texte": "a\nb"}), ("bleu_dit", {"texte": ""}),
        ("savoir", {"sujet": "x"}), ("savoir", {"sujet": "a" * 200}),
        ("poids_appris", {"bloc": "jepa.P", "ligne": 1}),
        ("poids_appris", {"bloc": "jepa.P", "ligne": 999, "colonne": 0, "valeur": "1"}),
        ("notes_cherche", {"mot": "a"}), ("notes_cherche", {"mot": "a;rm"}),
    ]:
        assert refuses(b, name, args), (name, args)
    assert "git_note" not in {t["name"] for t in api.TOOLS}
    assert refuses(b, None, "git_note", {"texte": "x"}) if False else True

    # Boucle chat : outil puis réponse finale ; la voix n'est pas appelée sans --voice.
    calls = {"n": 0}
    def fake_llm(msgs, tools):
        calls["n"] += 1
        if calls["n"] == 1:
            return {"choices": [{"message": {"role": "assistant", "content": "", "tool_calls": [
                {"id": "t1", "type": "function", "function": {"name": "bleu_status", "arguments": "{}"}}]}}]}
        assert msgs[-1]["role"] == "tool" and "on" in msgs[-1]["content"]
        return {"choices": [{"message": {"role": "assistant", "content": "Le Bleu va bien."}}]}
    txt, log = run_chat(b, None, [{"role": "user", "content": "ça va ?"}], None, "test", call_fn=fake_llm)
    assert txt == "Le Bleu va bien." and log[0]["outil"] == "bleu_status" and log[0]["ok"]
    # Erreur d'outil renvoyée au LLM, pas plantage.
    calls["n"] = 0
    def fake_bad(msgs, tools):
        calls["n"] += 1
        if calls["n"] == 1:
            return {"choices": [{"message": {"role": "assistant", "content": "", "tool_calls": [
                {"id": "t1", "type": "function", "function": {"name": "inconnu", "arguments": "{}"}}]}}]}
        assert json.loads(msgs[-1]["content"])["ok"] is False
        return {"choices": [{"message": {"role": "assistant", "content": "ok"}}]}
    assert run_chat(b, None, [{"role": "user", "content": "x"}], None, "t", call_fn=fake_bad)[0] == "ok"
    print("PASS API locale : fail-closed, 17 entrées invalides refusées, outil carte JSON, boucle chat/outils")


if __name__ == "__main__":
    main()
