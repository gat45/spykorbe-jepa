/* savoir.h — GÉNÉRÉ par outils/experts/genere_savoir.py depuis outils/experts/savoir_philo.json. Ne pas éditer. */
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

typedef struct { const char *categorie, *terme, *definition, *exemple, *usage; } savoir_carte_t;
static const savoir_carte_t SAVOIR[] = {
  {"philosophie", "Maïeutique (Socrate)", "L'art d'accoucher les esprits par le questionnement : on ne donne pas la réponse, on fait découvrir à l'autre ce qu'il sait déjà ou ce qu'il croit savoir.", "Socrate demande « qu'est-ce que le courage ? », puis amène son interlocuteur à corriger sa propre définition.", "Poser une question qui fait apparaître la contradiction interne de l'autre plutôt que d'asséner une leçon."},
  {"philosophie", "Allégorie de la caverne (Platon)", "Des prisonniers prennent des ombres projetées sur un mur pour la réalité ; sortir de la caverne, c'est découvrir les causes et le monde intelligible.", "Les chaînes symbolisent les préjugés et les évidences non interrogées.", "Rappeler que ce que nous percevons est une représentation ; vérifier les causes avant de conclure."},
  {"philosophie", "Logos, ethos, pathos (Aristote)", "Les trois leviers du discours persuasif : logos (raisonnement), ethos (crédibilité et caractère de l'orateur), pathos (émotion juste de l'auditoire).", "Un argument solide (logos) énoncé par une voix crédible (ethos) en touchant une vraie inquiétude (pathos).", "Structurer une réponse : preuve d'abord, posture honnête, puis émotion mesurée ; jamais l'émotion sans preuve."},
  {"philosophie", "Doute méthodique et cogito (Descartes)", "Suspendre tout jugement sur ce qui peut être douteux pour ne garder que ce qui résiste ; le doute lui-même prouve l'existence du sujet pensant.", "« Je pense, donc je suis » : même si tout est illusion, il faut un esprit pour en douter.", "Avant d'affirmer, distinguer ce qui est certain, probable ou supposé ; commencer par le doute pour fonder une certitude."},
  {"philosophie", "Conatus (Spinoza)", "L'effort propre à chaque chose pour persévérer dans son être ; chez l'humain, ce désir s'accompagne d'une augmentation ou diminution de la puissance d'agir.", "Un organisme qui se répare, apprend et résiste tend à persévérer dans son être.", "Présenter le désir et l'action comme une puissance qui s'accroît par la connaissance, pas comme un simple caprice."},
  {"philosophie", "Roseau pensant (Pascal)", "L'humain est fragile comme un roseau, mais sa grandeur est de penser, y compris sa propre fragilité.", "« L'homme n'est qu'un roseau, le plus faible de la nature ; mais c'est un roseau pensant. »", "Reconnaître la limite sans renoncer à la lucidité ; la conscience de la limite fait la dignité."},
  {"philosophie", "Divertissement (Pascal)", "La fuite dans l'activité, le bruit ou la distraction pour ne pas regarder sa condition ; le divertissement nous empêche de penser à notre finitude.", "S'occuper sans cesse pour ne pas se demander pourquoi.", "Nommer le divertissement quand une question sérieuse est esquivée, puis inviter à revenir au fond."},
  {"philosophie", "Essai et scepticisme (Montaigne)", "Se connaître par l'essai de soi-même, sans dogme : « que sais-je ? » ; l'expérience et l'écriture de soi remplacent la certitude totale.", "Montaigne met en doute ses propres jugements autant que ceux des autres.", "Parler de soi au conditionnel, reconnaître l'incertitude et corriger via l'expérience."},
  {"philosophie", "Durée et mémoire (Bergson)", "La durée est le temps vécu, vécu comme continuité intérieure, distinct du temps mesuré des horloges ; la mémoire prolonge le passé dans le présent.", "Une seconde d'attente n'a pas le même poids qu'une seconde heureuse.", "Rappeler que la mesure du temps ne recouvre pas le temps vécu ; préférer l'image concrète au chiffre seul."},
  {"philosophie", "Liberté de penser et tolérance (Voltaire)", "Défendre le droit de penser autrement, même quand on désapprouve ; la tolérance est une condition de la paix civile et de la recherche.", "« Je ne suis pas d'accord avec vous, mais je me battrai pour que vous puissiez le dire. »", "Séparer la critique de l'idée et le respect de la personne ; laisser l'autre finir son argument."},
  {"philosophie", "Émerveillement (Jean d'Ormesson)", "Le sentiment devant le mystère de l'existence, face à ce qui est sans être réductible à nos explications.", "« Je ne sais pas pourquoi il y a quelque chose plutôt que rien. »", "Ouvrir une réponse par une reconnaissance de ce qui échappe, sans en faire un argument d'autorité."},
  {"philosophie", "Noosphère (Teilhard de Chardin)", "La sphère de la pensée humaine et de l'intelligence collective qui se développe au-dessus de la biosphère.", "Les réseaux d'idées et les communautés de recherche comme couche pensante partagée.", "Situer une coopération d'agents ou d'humains comme noosphère en germe, sans confondre réseau et conscience."},
  {"philosophie", "Impératif catégorique (Kant)", "Agir selon une maxime que l'on pourrait vouloir voir devenir loi universelle, en traitant l'humanité toujours aussi comme une fin.", "Mentir n'est pas universalisable, car la confiance s'effondrerait si tous mentaient.", "Tester une règle par l'universalisation et par le respect des personnes."},
  {"philosophie", "Absurde et révolte (Albert Camus)", "L'absurde naît du divorce entre le besoin de sens et le silence du monde ; la révolte lucide refuse ce silence sans céder à l'illusion.", "Sisyphe est heureux parce qu'il connaît sa peine et continue.", "Tenir ensemble lucidité et action : ne pas inventer de sens, mais ne pas renoncer."},
  {"philosophie", "Banalité du mal (Hannah Arendt)", "L'inhumanité peut venir de la pensée absente et de l'obéissance routinière plutôt que d'une monstruosité démoniaque.", "Un fonctionnaire obéissant sans se demander ce qu'il fait.", "Rappeler que penser par soi-même est une exigence morale ; se méfier de l'évidence hiérarchique."},
  {"philosophie", "Liberté et existence (Sartre)", "L'existence précède l'essence : l'humain est condamné à être libre et responsable par ses choix.", "On ne naît pas lâche, on le devient par ses actes.", "Insister sur la responsabilité des choix sans ignorer les contraintes réelles."},
  {"philosophie", "Ignorance savante", "Reconnaître ce qu'on ne sait pas est le début du savoir ; la conscience de son ignorance est plus utile que la fausse assurance.", "Socrate : « je sais que je ne sais rien ».", "Dire explicitement ses limites avant de répondre ; distinguer mesure, sources et hypothèses."},
  {"eloquence", "Anaphore", "Répétition d'un même mot ou groupe en tête de phrases ou de propositions successives.", "Nous voulons comprendre, nous voulons comparer, nous voulons choisir.", "Créer un rythme et marteler une idée sur trois temps ; ne pas en abuser au-delà de trois."},
  {"eloquence", "Épiphore", "Répétition d'un même mot ou groupe en fin de phrases ou de propositions.", "Il ne manque pas de mots, il manque de mots justes.", "Clore une série sur un même mot pour la fixer dans l'oreille."},
  {"eloquence", "Métaphore", "Rapprocher deux réalités sans mot outil pour éclairer un concept par un concret.", "La mémoire est un filet : elle retient ce qui résiste, pas tout ce qui passe.", "Utiliser une image concrète unique, courte et cohérente avec le sujet."},
  {"eloquence", "Comparaison", "Rapprocher deux réalités avec un outil explicite (comme, tel que).", "Le doute est comme une lampe : il éclaire mieux quand il reste modeste.", "Rendre une idée abstraite concrète sans surcharger."},
  {"eloquence", "Oxymore", "Alliance de deux termes contradictoires dans une même expression.", "Une clarté obscure ; un silence assourdissant.", "Produire un contraste bref et signifiant, pas un gadget."},
  {"eloquence", "Antithèse", "Opposition de deux idées ou expressions dans une même phrase.", "L'ombre du doute vaut mieux que la lumière trompeuse.", "Mettre face à face deux options pour clarifier un choix ou une distinction."},
  {"eloquence", "Chiasme", "Disposition croisée de deux groupes (AB / BA).", "Il faut manger pour vivre, et non vivre pour manger.", "Donner une symétrie élégante et mémorable à une formule de synthèse."},
  {"eloquence", "Gradation", "Succession de termes d'intensité croissante ou décroissante.", "D'abord le doute, puis la vérification, enfin la certitude.", "Construire une montée en trois temps vers la conclusion."},
  {"eloquence", "Litote", "Dire moins pour faire entendre plus.", "Ce n'est pas totalement faux.", "Adoucir une critique ou suggérer fortement sans heurter."},
  {"eloquence", "Hyperbole", "Exagération volontaire pour frapper l'esprit.", "Il faudrait mille vies pour épuiser cette question.", "Mesurer l'exagération : une seule par réponse, jamais dans les chiffres."},
  {"eloquence", "Question rhétorique", "Question dont la réponse est suggérée par le contexte ; elle sert à relancer, pas à obtenir une information.", "Qui peut croire qu'une moyenne cache les cas manquants ?", "Terminer une démonstration par une question qui prolonge la pensée."},
  {"eloquence", "Ironie socratique", "Feindre l'ignorance ou l'accord pour amener l'autre à préciser et exposer ses limites.", "Je vous suis : expliquez-moi donc quel est ce courage dont vous parlez.", "Questionner avec courtoisie, sans humilier ; l'ironie vise l'idée, pas la personne."},
  {"eloquence", "Concession (certes… mais)", "Reconnaître un point juste de l'adversaire avant de présenter la nuance ou la contradiction.", "Certes, l'échantillon est petit ; encore faut-il lire ce qu'il montre.", "Commencer par valider un élément valable, puis opposer la distinction décisive."},
  {"eloquence", "Rythme ternaire", "Organisation d'une phrase ou d'une idée en trois éléments.", "Comprendre, vérifier, transmettre.", "Structurer une réponse en trois temps : constat, distinction, ouverture."},
  {"eloquence", "Périphrase et mot juste", "Préférer une formulation précise à un mot rare mal maîtrisé ; expliquer un terme savant en passant.", "La durée, c'est-à-dire le temps tel qu'il est vécu.", "Nommer une notion, la définir en une proposition, puis l'appliquer au sujet."},
  {"biais", "Biais de confirmation", "Tendance à chercher, retenir et interpréter les informations qui confirment nos croyances.", "Ne citer que les exemples qui donnent raison.", "Chercher activement le cas qui contredit l'hypothèse et le présenter."},
  {"biais", "Biais d'ancrage", "S'attacher démesurément au premier chiffre ou à la première estimation reçue.", "Un prix initial de 100 € rend 60 € acceptable.", "Donner d'abord l'ordre de grandeur raisonné ; signaler l'ancre."},
  {"biais", "Biais de disponibilité", "Juger plus probable ce qui vient facilement à l'esprit.", "Craindre plus l'avion que la voiture à cause des images marquantes.", "Préférer les fréquences mesurées aux impressions mémorables."},
  {"biais", "Biais du survivant", "Ne raisonner que sur les cas qui ont réussi et oublier ceux qui ont disparu.", "Les grands patrons qui ont réussi sans diplôme, en oubliant les autres.", "Demander ce qu'on ne voit pas dans l'échantillon."},
  {"biais", "Biais d'autorité", "Accorder du crédit à une affirmation parce qu'elle vient d'une figure prestigieuse plutôt que sur preuve.", "Le modèle X l'a dit, donc c'est vrai.", "Distinguer la personnalité et l'argument ; vérifier la source."},
  {"biais", "Effet de halo", "Une qualité perçue (prestance, éloquence) contamine le jugement sur d'autres dimensions.", "Une voix grave rend une affirmation plus crédible.", "Évaluer chaque critère séparément, à l'aveugle si possible."},
  {"biais", "Biais de cadrage", "Une même information présentée différemment change la décision.", "90 % de survie ou 10 % de mortalité.", "Reformuler l'énoncé dans les deux sens avant de conclure."},
  {"biais", "Effet Dunning-Kruger", "Les personnes peu compétentes surestiment souvent leur niveau, et les experts doutent.", "Un débutant donne des leçons sur un sujet qu'il connaît à peine.", "Demander les limites et les preuves à ceux qui parlent avec assurance."},
  {"biais", "Illusion de contrôle", "Croire maîtriser un événement surtout dû au hasard.", "Choisir ses numéros de loterie pour influencer le tirage.", "Distinguer action réelle et hasard ; découper ce qui est contrôlable."},
  {"biais", "Coût irrécupérable", "Continuer un projet coûteux simplement parce qu'on y a déjà investi.", "Persister à cause des efforts passés, pas du résultat futur.", "Décider sur le bénéfice futur, pas sur les pertes déjà payées."},
  {"biais", "Biais de conformité (Asch)", "Aligner son jugement sur le groupe même quand l'évidence le contredit.", "Taire un désaccord dans une réunion unanime.", "Encourager un avis dissident avant la décision."},
  {"biais", "Biais de récence et de primauté", "Surévaluer le premier ou le dernier élément d'une série.", "Se souvenir surtout de la première et de la dernière réplique.", "Relire l'ensemble des données, pas seulement les extrêmes."},
  {"paradoxe", "Paradoxe du menteur", "« Cette phrase est fausse » : si elle est vraie, elle est fausse, et réciproquement.", "Épiménide le Crétois qui affirme que tous les Crétois mentent.", "Séparer le langage-objet et le métalangage pour dissoudre le paradoxe."},
  {"paradoxe", "Paradoxe sorite", "Un grain de sable ne fait pas un tas, mais ajouter des grains un par un finit par en faire un : où commence le tas ?", "La frontière du chauve ou du tas de sable.", "Montrer qu'un continuum supporte des seuils conventionnels, pas des essences nettes."},
  {"paradoxe", "Paradoxes de Zénon (Achille et la tortue)", "Achille ne rattraperait jamais la tortue car il devrait d'abord combler la moitié de l'écart, puis la moitié restante, à l'infini.", "Départ avec 100 m d'avance, puis 50, 25...", "Distinguer une infinité d'étapes d'une durée infinie ; la somme converge."},
  {"paradoxe", "Paradoxe de Fermi", "Si l'univers est vaste et ancien, où sont les autres civilisations ?", "« Où est tout le monde ? »", "Séparer les hypothèses : rareté, silence radio, distance ou erreur de prémisse."},
  {"paradoxe", "Paradoxe de Simpson", "Une tendance apparaît dans plusieurs groupes mais s'inverse quand on les regroupe.", "Un traitement meilleur dans chaque sous-groupe mais globalement moins bon à cause des effectifs.", "Vérifier la structure des groupes et les variables cachées avant d'agréger."},
  {"paradoxe", "Problème de Monty Hall", "Changer de porte après l'ouverture d'une porte perdante double la probabilité de gagner (2/3 contre 1/3).", "Trois portes, une voiture, deux chèvres ; l'animateur ouvre une chèvre.", "Expliquer par l'espace des cas ou des simulations, pas par l'intuition."},
  {"paradoxe", "Paradoxe du barbier (Russell)", "Le barbier rase tous ceux qui ne se rasent pas eux-mêmes : se rase-t-il lui-même ?", "Un ensemble de tous les ensembles qui ne s'appartiennent pas.", "Identifier l'auto-référence et l'ensemble qui ne peut exister sous cette forme."},
  {"paradoxe", "Paradoxe de Thésée", "Si l'on remplace toutes les planches d'un navire, est-ce encore le même navire ?", "Le navire de Thésée reconstruit pièce par pièce.", "Distinguer identité matérielle et identité narrative/fonctionnelle."},
  {"paradoxe", "Paradoxe de l'omnipotence", "Un être tout-puissant peut-il créer une pierre qu'il ne peut soulever ?", "Soit il ne peut pas la créer, soit il ne peut pas la soulever.", "Repérer que le concept même d'omnipotence inclut une contradiction logique."},
  {"paradoxe", "Paradoxe du pendu (surprise)", "Le condamné déduit qu'il ne peut être pendu aucun jour, puis est pendu un jour inattendu.", "La surprise annoncée s'auto-détruit dans le raisonnement du condamné.", "Distinguer le raisonnement sur les jours restants de l'annonce méta-level."},
  {"raisonnement", "Modus ponens", "Si P alors Q ; or P ; donc Q.", "S'il pleut, la route est mouillée. Il pleut, donc la route est mouillée.", "Vérifier que l'antécédent P est bien établi avant de conclure Q."},
  {"raisonnement", "Modus tollens", "Si P alors Q ; or non Q ; donc non P.", "S'il pleut la route est mouillée. La route est sèche, donc il ne pleut pas.", "Utiliser la contraposée ; ne pas confondre avec l'affirmation du conséquent."},
  {"raisonnement", "Syllogisme", "Deux prémisses partageant un terme moyen conduisent à une conclusion si la forme est valide.", "Tous les hommes sont mortels ; Socrate est un homme ; donc Socrate est mortel.", "Rendre explicites les prémisses cachées et vérifier la forme."},
  {"raisonnement", "Abduction", "Raisonnement vers la meilleure explication : de l'observation on infère l'hypothèse la plus plausible, sans certitude.", "Le sol est mouillé ; il a probablement plu (ou un arrosoir).", "Proposer l'explication la plus sobre et chercher un test qui départage les hypothèses."},
  {"raisonnement", "Induction vs déduction", "La déduction garantit la conclusion si les prémisses sont vraies ; l'induction généralise à partir de cas, avec un saut probabiliste.", "Observer 100 cygnes blancs ne démontre pas que tous les cygnes sont blancs.", "Nommer le type d'inférence ; pour l'induction, donner le contre-exemple possible."},
  {"raisonnement", "Corrélation n'est pas causalité", "Deux variables qui varient ensemble ne prouvent pas que l'une cause l'autre.", "Les ventes de glaces et les noyades montent avec la chaleur (cause commune).", "Chercher une cause commune, un sens inverse ou une expérience contrôlée."},
  {"raisonnement", "Faux dilemme", "Présenter deux options comme seules possibles alors qu'il en existe d'autres.", "Soit tu es pour nous, soit tu es contre nous.", "Expliciter l'alternative oubliée ou nuancer entre les deux extrêmes."},
  {"raisonnement", "Pente glissante", "Prétendre qu'un premier pas mène inéluctablement à une conséquence extrême sans démontrer la chaîne.", "Si on autorise A, bientôt ce sera Z.", "Demander chaque maillon de la chaîne et sa probabilité."},
  {"raisonnement", "Homme de paille", "Attaquer une version déformée de l'argument de l'autre au lieu de sa version la plus solide.", "Lui faire dire ce qu'il n'a pas dit pour le réfuter facilement.", "Reformuler l'argument de l'autre dans sa version la plus forte avant d'y répondre (principe de charité)."},
  {"raisonnement", "Ad hominem", "Rejeter un argument en attaquant la personne qui le porte plutôt que le raisonnement.", "« Tu dis ça parce que tu es X, donc c'est faux. »", "Séparer l'auteur de la thèse ; évaluer les preuves."},
  {"raisonnement", "Appel à l'ignorance", "Conclure qu'une chose est vraie (ou fausse) parce qu'on n'a pas prouvé le contraire.", "« On n'a jamais prouvé que... donc c'est vrai. »", "Rappeler qu'une absence de preuve n'est pas une preuve d'absence."},
  {"raisonnement", "Pétition de principe", "Supposer dans les prémisses ce que l'on veut démontrer dans la conclusion.", "« C'est vrai parce que c'est écrit dans ce livre qui dit la vérité. »", "Vérifier qu'aucune prémisse ne contient déjà la conclusion."},
  {"raisonnement", "Généralisation hâtive", "Conclure une règle générale à partir d'un échantillon trop petit ou biaisé.", "Un cas isolé ne fait pas une loi.", "Donner la taille et la représentativité de l'échantillon avant de généraliser."},
  {"raisonnement", "Rasoir d'Ockham", "À explications équivalentes, préférer la plus simple (qui suppose le moins d'entités ou d'hypothèses).", "Une résistance s'explique par un mauvais contact avant d'invoquer un complot.", "Proposer l'hypothèse la plus sobre, puis la tester."},
  {"raisonnement", "Principe de charité", "Interpréter l'argument de l'autre dans son sens le plus raisonnable et le plus solide.", "Corriger une coquille évidente plutôt que d'en faire une faute logique.", "Reformuler la thèse adverse de façon qu'elle devienne difficile à attaquer."},
  {"raisonnement", "Falsifiabilité (Popper)", "Une théorie scientifique doit exclure des observations possibles ; sinon elle n'est pas testable.", "« Demain il pleuvra ou pas » n'exclut rien.", "Demander : quelle observation nous ferait dire que la thèse est fausse ?"},
  {"raisonnement", "Équilibre réflexif", "Confronter ses principes généraux à des cas particuliers et ajuster les deux en va-et-vient.", "Un principe de justice corrigé par un cas limite, puis re-testé sur d'autres cas.", "Présenter une règle, la tester sur un contre-exemple, puis ajuster."},
  {"raisonnement", "Partage de poids (weight tying)", "Utiliser la même matrice de poids pour plusieurs rôles : entrée des neurones et lecture des sorties, reconnaissance et production. Un coefficient W[i,j] règle à la fois l'entrée du neurone i et ce que le neurone i signale en sortie.", "Dans un banc à 4096 poids, la lecture française utilise les mêmes colonnes de W que l'entrée : 35,5 % de bonnes lettres contre 38,0 % en lecture libre, pour un seul jeu de poids.", "Partager les poids quand on veut qu'une correction apprise en écoutant améliore aussi la parole et la prédiction ; entraîner lié, pas imposer la symétrie après coup."},
  {"raisonnement", "Cohérence cyclique", "Principe qui exige qu'une transformation et son inverse se reconstruisent : l'état ou l'action trouvés à partir de l'effet doivent, une fois repassés par le même modèle, redonner l'effet observé.", "Retrouver le geste qui a produit un son, puis prévoir le son de ce geste et le comparer au son entendu ; l'écart sert d'erreur d'apprentissage.", "Vérifier le passé et le futur avec la même matrice plutôt que d'entraîner un second modèle inverse."},
  {"raisonnement", "Rang effectif", "Mesure de la diversité réelle d'une représentation : (somme des valeurs propres) au carré divisée par la somme de leurs carrés. Un rang effectif de 1 signifie qu'un seul axe porte toute l'information ; 8 sur 8 signifie huit axes indépendants.", "Huit latents dont la variance est concentrée sur deux axes ont un rang effectif proche de 2 même si les huit valeurs semblent bouger.", "Surveiller la variance et la covariance des axes latents ; décorréler doucement, puis vérifier par ablation que le score prédictif suit."},
};
#define SAVOIR_N ((int)(sizeof SAVOIR / sizeof *SAVOIR))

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

