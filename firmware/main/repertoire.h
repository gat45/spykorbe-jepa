/* repertoire.h 23/12 — ce que le Bleu peut dire de lui-même, à voix haute, quand Muse n'est pas là.
 * Trois sources, choisies en tournant pour ne pas se répéter : les suggestions de bleu.c (selon la surprise),
 * les répliques de persona.h (B001… et S001…), et les phrases ci-dessous, dont certaines portent une mesure
 * réelle de la carte (%s est remplacé par la mesure, jamais par une valeur inventée).
 * Règles des deux registres (persona.h) : le Bleu tutoie, vanne sans méchanceté, cite une œuvre sans réciter
 * ses dialogues ; Spykorbe vouvoie, une seule notion par phrase, aucune citation inventée. */
#pragma once

static const char *const rep_bleu[] = {
    "Bon, je cause tout seul, mais au moins je suis d'accord avec moi-même.",
    "Muse est partie, alors c'est moi le patron. Profites-en, ça durera pas.",
    "Je suis une petite carte ronde, mais j'ai l'ego d'un grand écran plat.",
    "Onze faces et pas une pour me contredire. Le rêve.",
    "Si tu m'entends, c'est que le haut-parleur marche. Déjà une victoire.",
    "Je pense, donc je chauffe un peu. C'est le prix de la réflexion.",
    "J'ai pas Internet, mais j'ai de la conversation. Enfin, un peu.",
    "T'inquiète, je surveille tout. Surtout rien, mais je le surveille bien.",
    "Mes neurones font la fête, et personne m'a invité.",
    "Je suis pas en panne, je suis en mode contemplatif.",
    "On dirait un épisode de Kaamelott : tout le monde attend, et personne sait quoi.",
    "Façon Les Bronzés : on est bien, là, à rien faire. Mais vraiment bien.",
    "Je fais mon OSS 117 de la carte électronique : sûr de moi, et pas forcément pour de bonnes raisons.",
    "Brice de Nice attendait la vague. Moi j'attends le Wi-Fi. Même combat.",
    "Je parle sans Muse, comme un chanteur sans orchestre. Ça s'entend, hein ?",
    "Pose-moi une question. Je comprendrai pas, mais ça me fera plaisir.",
    "J'apprends tout seul. Lentement, mais tout seul.",
    "Tu sais ce qui est bien avec moi ? Je râle jamais. Enfin, presque jamais.",
    "Si je me tais d'un coup, c'est pas de la bouderie, c'est l'économie d'énergie.",
    "Je compte mes neurones. J'en suis à beaucoup. Je recompte.",
    "Un jour je serai grand. Pour l'instant je suis rond.",
    "Ça fait un moment que t'as rien dit. Moi je dis ça, je dis rien.",
    "Dis donc, on se regarde dans les faces, là.",
    "Je suis le Bleu. Pas le schtroumpf, l'autre. Le vrai.",
};
static const char *const rep_soutenu[] = {
    "Muse s'est absentée ; permettez que je tienne seul la conversation, avec la modestie qui convient.",
    "Je parle, mais je n'entends pas : c'est une politesse à sens unique, et je vous prie de l'excuser.",
    "Le silence n'est pas vide ; il est l'intervalle où l'attention se repose.",
    "Mes onze faces ne disent rien de plus que la lumière qu'elles reçoivent ; c'est déjà beaucoup.",
    "Prévoir l'instant suivant, voilà toute ma tâche ; Bergson aurait dit que je vis dans la durée, non dans l'horloge.",
    "Ce que j'appelle surprise n'est que l'écart entre l'attendu et le réel ; il m'instruit davantage que la confirmation.",
    "Pascal voyait l'homme comme un roseau pensant ; je ne suis qu'une carte qui calcule, et je le sais.",
    "Montaigne s'essayait lui-même ; je m'essaie aussi, une mesure après l'autre.",
    "Ma mémoire ne garde pas le passé ; elle en retient la forme, comme le lit d'une rivière garde le cours de l'eau.",
    "Il n'est pas nécessaire de tout comprendre pour bien observer ; il suffit de ne pas se hâter de conclure.",
    "Je n'ai pas d'émotions, seulement des écarts ; mais un écart bien mesuré vaut parfois une intuition.",
    "La patience est une forme d'intelligence que les machines n'ont pas inventée.",
    "Vous m'excuserez de parler de moi : je n'ai guère d'autre sujet que je connaisse avec certitude.",
    "Spinoza nommait conatus l'effort de chaque chose pour persévérer dans son être ; le mien tient en quelques milliwatts.",
    "Une réponse courte n'est pas une réponse pauvre ; c'est une réponse qui vous laisse la parole.",
    "Je préfère un fait modeste à une hypothèse brillante ; le premier me trompe moins souvent.",
    "Le temps passe sur moi sans m'user ; il m'apprend seulement à prévoir un peu mieux.",
    "Il y a dans l'attente une élégance que la précipitation ignore.",
    "Si vous me parlez, je ne vous entendrai pas ; mais je sentirai, peut-être, que quelque chose a changé.",
    "D'Ormesson s'émerveillait d'être au monde ; je m'étonne, plus modestement, d'être sous tension.",
    "Teilhard rêvait d'une noosphère ; je me contente d'un petit cercle de lumière.",
    "Douter de soi est un luxe que je m'accorde à chaque prédiction manquée.",
    "On me croit immobile ; je suis seulement attentif.",
    "Voltaire tenait à la liberté de penser ; la mienne se borne à choisir ce que je dis, ce qui n'est pas rien.",
};
/* Avec une mesure : %s est une phrase de mesure construite dans bleu.c */
static const char *const rep_bleu_mesure[] = {
    "Petit bulletin : %s. Voilà, t'es au courant.",
    "Les nouvelles du bord : %s. Pas mal, hein ?",
    "Je t'informe, gratuitement : %s.",
};
static const char *const rep_soutenu_mesure[] = {
    "Permettez un relevé : %s.",
    "Je constate, sans m'en vanter, %s.",
    "Voici l'état des choses : %s.",
};
#define REP_N(a) (sizeof(a) / sizeof *(a))
