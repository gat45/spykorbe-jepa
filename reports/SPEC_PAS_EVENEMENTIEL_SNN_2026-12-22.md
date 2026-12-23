# Spécification — pas SNN événementiel + compteurs d'efficience (22/12/2026)

Statut : **spécification, non implémentée**. Aucun code modifié, rien flashé.
Base : `components/muse/avatar/pop.h` (`orb_pop_step` l.133-176, `orb_pop_build` l.69-120, `orb_pop_gap` l.122-131), `cortex.h:66-118`, appel `muse_pixel.c:289` (`orb_pop_step(&orb_pop, in.u); pop_snapshot(&out);`), `gov.h:159,188-210` (alloc PSRAM, `orb_resize`).

Objectif : augmenter `eta = W / (E · R)` (travail utile / (énergie × ressources)) sans changer le comportement spiking observable, en supprimant le travail fait sur les neurones inactifs.

---

## 1. Ce que fait le pas actuel (et ce qu'il coûte)

`orb_pop_step(p, u_raw)` :
1. borne `u[0..3]` ; si `!isfinite` → `orb_pop_gap`.
2. efface `p->fired` (`(n+7)/8` octets).
3. **5 sous-pas** identiques, chacun :
   - `memset(p->in, 0, n * sizeof(float))` → **n×4 octets écrits** (16 Kio à n=4 000) ;
   - pour chaque neurone j qui a `cell[j].spike` : pousse ses sorties (`out_off[j]..out_off[j+1]`, fan-out ≤ 5) dans `p->in[out_dst]` ;
   - **boucle sur les n neurones** : lit/écrit `OrbCell` (20 o), `kind`, `decay`, `win[4]`, calcule `base` (0, 2 ou 3 états), `threshold = 1 + a`, `v = base + ORB_W16*(in + u·win)`, pose `spike`, met `v` à 0, gère `refractory`, `a *= .95`, `a += .2` si kind 1 et spike, `hits[face]++` ;
   - `orb_readout(&p->net, u, hits, p->count)` (une fois après les 5 sous-pas).
4. `p->precision` est forcé à 3 dans `pop.h` (le banc multi-précision n'est utilisé que par `orb_run`, pas par `OrbPop`).

Coûts cachés mesurés dans le code :
- **n suit la taille de population**, pas l'activité : 5 × n mises à jour neurone par appel, même si 0 pic. À n=4 000 : **20 000** mises à jour, **20 000** accès `OrbCell` (400 Kio de trafic PSRAM), **80 Kio** de `memset(in)`.
- `a *= .95` à chaque sous-pas pour tous les neurones : `a` ne devient jamais exactement 0 (décroissance asymptotique) ; de même `v`, `x`, `y` après activité.
- L'état est en **PSRAM** (`ORB_POP_ALLOC` = `heap_caps_calloc(..., MALLOC_CAP_SPIRAM)`, `gov.h:159`), donc chaque accès est plus coûteux en énergie qu'un accès RAM interne.
- Appelé à chaque élément de la file `inputs` (pose) et à défaut toutes les 100 ms en veille (`muse_pixel.c:255-269`), toujours avec `u[3]` non nul (mode OFF).

## 2. Modifications de structure (`OrbPop`, `pop.h`)

Tout en PSRAM, au même bloc que `p->block` (même `ORB_POP_ALLOC`/`ORB_POP_FREE`, à ajouter dans `orb_pop_build`/`orb_pop_free`) :

| Champ | Type | Taille n=4 000 | Rôle |
|---|---|---|---|
| `active` | `uint8_t[(n+7)/8]` | 500 o | neurones à mettre à jour au sous-pas courant |
| `next_active` | `uint8_t[(n+7)/8]` | 500 o | ensemble du sous-pas suivant (double tampon) |
| `in_touched` | `uint8_t[(n+7)/8]` | 500 o | entrées `p->in[i]` non nulles (pour ne vider que celles-là) |
| `stats` | struct 5 × `uint32_t` + `uint32_t usec` | 24 o | `updates, syn_events, spikes, input_marks, steps, usec` |
| `event_on` | `uint8_t` | 1 o | 1 = chemin événementiel, 0 = chemin dense de référence (A/B) |

Delta mémoire : **~1,6 Kio** à n=4 000 (n=300 : ~130 o). `p->in` (float[n]) existe déjà et reste ; on n'écrit plus que les cases touchées et on les remet à 0 après consommation.

Option (si les mesures montrent que `u·win` coûte encore) : `ext_list[4]` pré-listant les neurones dont `win[i*4+j] != 0` (uint16, ≤ 4×2×n = 32 Kio à 4 000) ; à ne faire qu'après mesure, car la liste elle-même coûte de la PSRAM.

`orb_pop_gap` remet `fired`, `active`, `next_active`, `in_touched`, `in` et `stats` (sauf `steps`/`usec` ou tous) à zéro.

## 3. Algorithme du pas événementiel (équivalent au dense)

Principe : ne simuler que les neurones dont l'état peut changer le résultat. Un neurone est « actif » au sous-pas t si :
- il a un pic en attente d'être propagé (déjà traité par la boucle des sorties) ;
- il reçoit une entrée `in[i]` (`in_touched`) ;
- il est dans `refractory > 0` (au moins 2 sous-pas après un pic) ;
- son état résiduel dépasse un seuil de coupure `EPS` (voir §3.2) ;
- le terme externe `u[0..3]·win[i][0..3]` est non négligeable (au minimum si `u[j] != 0` et `win[i][j] != 0` ; le calcul se fait sans liste en testant les 4 poids, O(4) par neurone, ou via `ext_list`).

Boucle d'un appel `orb_pop_step` (5 sous-pas) :

```
u = clip(u_raw) ; si !isfinite -> orb_pop_gap, return
memclear(fired)
next_active = 0
pour chaque neurone i avec (u·win[i]) != 0 ou état >= EPS:
    set(active, i)
pour t = 0..4:
    # 1. propager les pics du sous-pas précédent (cell[j].spike)
    next_active = 0 ; in_touched = 0
    pour chaque j dans bits(fired_prev):          # seulement les « fired » du sous-pas t-1
        pour e = out_off[j] .. out_off[j+1]-1:
            k = out_dst[e]
            p->in[k] += out_w[e]
            set(in_touched, k) ; set(next_active, k)
            stats.syn_events++
    # 2. ajouter les neurones résiduels/réfractaires et l'entrée externe
    pour chaque i dans bits(active): set(next_active, i)   # ou fusion des bitsets
    pour chaque i dans bits(fired_prev): set(next_active, i)  # réfractaire 2
    # 3. mettre à jour uniquement bits(next_active)
    fired_cur = 0
    pour chaque i dans bits(next_active):
        z = &cell[i]; kind = kind[i]; prev = z->spike
        (mêmes formules que orb_pop_step l.160-174, à l'identique)
        stats.updates++
        si z->spike: set(fired_cur, i); stats.spikes++; ...
        si p->in[i] != 0: p->in[i] = 0        # consommé
    # 4. fired = fired_cur ; active = résiduels du sous-pas (v, a, x, y >= EPS ou refractory)
    pour chaque i dans bits(fired_cur): recalcule le résidu et marque active
orb_readout(&p->net, u, hits, p->count)      # TOUJOURS appelé une fois par appel
stats.steps += 5 ; stats.usec += durée mesurée (esp_timer_get_time)
```

Points d'exactitude :
- **Le même ordre de mise à jour** doit être conservé : dans le dense, les pics du sous-pas t sont propagés au sous-pas t+1 (car `p->in` est vidé puis rempli à partir de `cell[j].spike` **avant** la mise à jour des neurones). Le pseudo-code ci-dessus respecte ce délai d'un sous-pas.
- **`orb_readout` est appelé à chaque appel**, même sans aucun pic : il met à jour ses historiques et ses poids à partir de `u` et `hits`. On ne peut pas le sauter.
- **`stats.spikes`** compte les pics par sous-pas (un neurone peut tirer plusieurs fois en 5 sous-pas, min 3 sous-pas d'écart grâce à `refractory=2`).
- Le champ `precision` forcé à 3 n'est pas modifié.

### 3.2 Coupure des résidus (`EPS`) et preuve d'erreur

Les états `v, a, x, y` ne s'annulent jamais exactement en arithmétique flottante (`a *= .95`). Sans coupure, un neurone resterait actif indéfiniment après un seul pic.

- Seuil : `EPS = 1e-12f` sur `max(|v|, |a|, |x|, |y|)` **et** `refractory == 0` **et** `in[i] == 0`.
- Un neurone sous `EPS` est traité comme `v=a=x=y=0` ; l'erreur maximale sur `threshold = 1+a` est `< 1e-12`, sur `v` `< 1e-12` (très en dessous de la tolérance de comparaison `1e-6` et de la quantification du banc `ORB_W16 ≈ 3e-5`).
- Durée de traîne : `a` met `ln(1e-12)/ln(0.95) ≈ 539` sous-pas (~108 appels) pour passer sous `EPS` après un pic kind 1 ; `v` (décroissance 0,60–0,91/sous-pas) quelques dizaines de sous-pas. C'est le seul coût résiduel après activité.
- Alternative exacte sans traîne : stocker par neurone `uint32_t last_a_t` (4 o/n = 16 Kio à 4 000) et décroître `a` en `powf(.95, dt)` seulement à la prochaine activation. **Non retenue** dans un premier temps : +16 Kio PSRAM pour un gain limité aux 108 appels après un pic (alors qu'à n=4 000 le coût dense est déjà supprimé).

## 4. Compteurs et commande de lecture `snn.stats`

Dans `OrbPop.stats` (PSRAM) :

| Compteur | Incrément | Sens |
|---|---|---|
| `updates` | +1 par neurone effectivement mis à jour | travail « neurone » |
| `syn_events` | +1 par arête `out_dst/out_w` délivrée | travail synaptique |
| `spikes` | +1 par pic émis | travail utile (W) |
| `input_marks` | +1 par (sous-pas, neurone) activé par une entrée externe ou `in` | entrées |
| `steps` | +5 par appel | nombre de sous-pas |
| `usec` | durée totale du pas (`esp_timer`) | temps CPU |

Commande USB en lecture seule (à ajouter dans `orb_weights_console` ou `pop.h` via `muse_pixel.c`, même style que `w.dump`) :

```
>snn.stats
@snn.stats cells=300 updates=... syn=... spikes=... marks=... steps=... usec=... event=1
```

Le format `@snn` actuel (`cells=... large=... spikes=... precision=...`) est conservé tel quel pour ne rien casser.
Efficience calculable : `eta_proxy = spikes / (updates + syn_events)` et `spikes / (usec)`, à diviser par les joules mesurés au testeur USB (§6).

## 5. Marche/arrêt et A/B

- Compilation : macro `ORB_POP_EVENT` (défaut 1) ; le code dense actuel reste dans `#else` pour la référence.
- Sur carte : champ `event_on` (défaut 1), commande `orb.event=on|off` (NVS non nécessaire, RAM seule) pour comparer sur la même session `snn.stats` et `tasks 1s`. En mode `off`, le pas dense actuel est exécuté à l'identique et `stats` est quand même rempli.
- Aucun impact sur la table de partitions, le bootloader, le NVS hors clés applicatives, ni sur `md.*`/`log.*`.

## 6. Validation (critères d'acceptation)

1. **Test différentiel hôte** (compiler `pop.h` + `model.h` sur PC avec `ORB_POP_ALLOC` = `calloc`) : 200 séquences d'entrées (aléatoires reproductibles, `u` dans [0,1], pannes `NAN`, entrées constantes, rafales, retours au repos) × n ∈ {200, 300, 1 000, 4 000} ; à chaque appel comparer dense vs événementiel : `fired[]` **identique bit à bit**, `hits[11]` identiques, `updates` dense = 5×n, `v/a/x/y` écart absolu ≤ 1e-5, `p->net` identique à 1e-6 près.
2. **Invariant repos** : entrée nulle ou constante sans pic après traîne → `updates=0` (hors traîne), `syn_events=0`, `spikes=0` ; en mode dense `updates=5×n`.
3. **Gain mesuré sur carte** (après autorisation de flash) :
   - `snn.stats` à n=4 000 dense vs événementiel : `updates` 20 000/appel → ≤ 1 500/appel à 5 % de pics ; 0 au repos ;
   - `tasks 1s` : `orbr` et `IDLE` avant/après ; `draw` inchangé ;
   - mémoire : `psram` +≤ 2 Kio, `min` interne inchangé (les nouveaux champs sont en PSRAM).
4. **Non-régression** : `@snn` inchangé ; `@bleu`, `log.status`, `md.list`, `w.dump` inchangés ; build WSL `build-cr.sh` OK ; flash uniquement par `flash-bleu.ps1 -Bin` (application 0x20000) sur accord explicite.
5. **Mesure joules réelle** (hors code) : testeur USB (UM25/PPK2) dans 4 scénarios (repos écran éteint, repos écran allumé, 1 face active, 11 faces actives), 60 s chacun, comparer mode dense/événementiel et `orb.event=off/on`. Sans cette mesure, seuls `updates`, `usec`, `tasks 1s` sont des preuves.

## 7. Étapes d'implémentation (ordre conseillé)

1. `pop.h` : champs + `orb_pop_gap` + `stats` + chemin dense instrumenté (`event_on=0`) ; test différentiel trivial (dense vs dense) ; commit.
2. `pop.h` : chemin événementiel + commande `snn.stats` + `orb.event=on|off` ; test différentiel hôte (1) et invariant repos (2) ; commit.
3. Build WSL, flash (sur accord), mesures carte (3) ; consigner dans `mesures/essai-175c-snn-event.txt` ; rapport.
4. Ensuite seulement : traces STDP paresseuses, solveur de faces au boot (Lloyd/Voronoi), `snn.model` multi-types (plafonds §6.4 du rapport détaillé), quantification optionnelle.

## 8. Risques et parades

| Risque | Parade |
|---|---|
| Divergence d'ordre de propagation des pics | test différentiel aléatoire long + comparaison `fired[]` |
| Neurone laissé inactif à tort (état > EPS oublié) | ensemble actif recalculé depuis `v,a,x,y,refractory,in` ; jamais depuis `spike` seul |
| Traîne `a` qui garde des neurones actifs | `EPS=1e-12` ; compteur `updates` visible ; option timestamp si insuffisant |
| `u` externe non nul (veille `u[3]`) | test des 4 poids `win[i*4+j]` avec `u[j]!=0` ; `ext_list` seulement si mesuré nécessaire |
| `p->in` non vidé (fuite d'une entrée dans le sous-pas suivant) | `in_touched` remis à zéro après consommation ; test d'invariant `in==0` en fin d'appel |
| Régression mémoire interne | tous les nouveaux champs dans `p->block` PSRAM ; vérifier `min` au heartbeat |
| Flash sans accord | aucune commande d'écriture dans cette spec ; `flash-bleu.ps1` seulement après feu vert |
