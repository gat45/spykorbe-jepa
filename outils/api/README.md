# API locale du Bleu — remplace Muse

`api_bleu.py` expose la carte (console USB) comme une API HTTP à clé. Il remplace Muse de deux façons :
1. **Outils pour un LLM local** (comme la version Claude de l'API) : `GET /tools`, `POST /tools/<nom>`.
2. **Passerelle de conversation** : `POST /v1/chat/completions` (format OpenAI) envoie la conversation à un LLM local (Ollama, llama.cpp, LM Studio...), exécute ses appels d'outils sur la carte, boucle, et rend la réponse finale. Avec `--voice`, la réponse est dite par la voix locale de la carte (`bleu.dis`).

## Lancer

```powershell
$env:BLEU_API_KEY = "<clé longue d'au moins 24 caractères>"

# outils seuls (un LLM externe lit /tools et appelle /tools/<nom>)
py -3.12 api_bleu.py --port COM7

# remplace Muse : LLM du reseau local (defaut http://192.168.1.116:1337/v1) + voix de la carte
$env:BLEU_LLM_KEY = "<cle du serveur LLM si besoin>"
py -3.12 api_bleu.py --port COM7 --voice

# même chose sur le réseau local (téléphone), et notes commitées
py -3.12 api_bleu.py --port COM7 --lan --llm-url http://127.0.0.1:11434/v1 --llm-model qwen2.5:7b --git H:\memllm\spykorbe-orbe-s3
```

Variables : `BLEU_API_KEY` (obligatoire, ≥ 24 caractères), `BLEU_LLM_URL` (défaut `http://192.168.1.116:1337/v1`), `BLEU_LLM_MODEL` (vide = premier modèle de `GET /v1/models`), `BLEU_LLM_KEY`. Option `--sans-llm` pour désactiver la passerelle ; `--llm-url` et `--llm-model` pour changer de serveur.
Écoute sur `127.0.0.1:8765` par défaut ; `--lan` écoute le réseau local. `--listen-port` change le port.
`--voice` exige que l'API locale de la carte soit activée (`>api.on` ou outil `bleu.api`) : sinon la voix est refusée mais la réponse texte reste rendue.

## Routes

| Route | Clé | Rôle |
|---|---|---|
| `GET /health` | non | état du serveur (outils, LLM configuré) |
| `GET /tools` | oui | outils au format function calling |
| `POST /tools/<nom>` | oui | exécute un outil fixe, corps JSON |
| `GET /v1/models` | oui | nom du modèle configuré |
| `POST /v1/chat/completions` | oui | conversation complète (OpenAI, `stream:false` seulement) |

## Outils

Outils Claude conservés : `bleu_status`, `orbe`, `world_model`, `bleu_parle`, `bleu_spontane`, `jepa`, `poids`, `haut_parleur`, `notes_cherche`, `git_note` (seulement avec `--git`).

Options ajoutées (version Claude 725eea3) : `bleu_etat`, `bleu_dit`, `latent`, `liens`, `poids_appris`, `savoir`, `culture`, `registre`, `ecoute`, `examen`, `lecon`, `demande_apprendre`, `discute`, `llm_local`, `muse`, `prof`, `voix`, `api_locale`, `son_play`.

## Sécurité

- Fail-closed : hors lectures d'état, chaque appel vérifie `tune.list` → `api=1` sur la carte ; sinon refus sans rien exécuter.
- Seule une liste fixe d'outils et d'arguments validés part vers la console ; les textes sont bornés et sans caractère de contrôle ; l'outil `bleu.dis` passe par `outil=bleu.dis {json}`.
- Aucun corps ni en-tête n'est journalisé. `git_note` ne pousse jamais.
- `stream:true` est refusé (400) plutôt qu'ignoré silencieusement.

## Test

```bash
py -3.12 test_api_bleu.py           # sans carte ni réseau (stubs)
```

Vérifié sur la carte COM6 (variante 1.8) : `/health` 200 sans clé, `/tools` 28 outils, `bleu_status` et `bleu_etat` lisibles, `savoir` → texte de « biais de confirmation ».
