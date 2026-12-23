#ifndef EG_DIALOGUE_H
#define EG_DIALOGUE_H
/* Shared by the two text paths. No microphone, model, clock, heap or network.
 * Pass the complete user turn, never a partial transcript or an extracted quote. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const char *id;
    const char *category;
    const char *text;
} eg_line_t;

static inline bool eg_prefix(const char **s, const char *words)
{
    size_t n = strlen(words);
    if (strncmp(*s, words, n) || (*s)[n] != ' ') return false;
    *s += n + 1;
    return true;
}

/* Small, deliberately closed French vocabulary. Unsupported bytes, quotes
 * and overlong turns reject the whole match. Never truncate into a gag. */
static inline bool eg_fold_turn(char out[129], const char *turn)
{
    if (!turn || !*turn || strlen(turn) > 128) return false;
    const unsigned char *p = (const unsigned char *)turn;
    size_t n = 0;
    bool gap = false;
    while (*p) {
        unsigned c = *p++;
        if (c == 0xc3) {
            switch (*p++) {
                case 0x87: case 0xa7: c='c'; break;
                case 0x80: case 0xa0: c='a'; break;
                case 0x88: case 0xa8: case 0x89: case 0xa9:
                case 0x8a: case 0xaa: c='e'; break;
                default: return false;
            }
        } else if (c == 0xc2 && *p == 0xa0) { p++; c=' '; }
        else if (c == 0xe2 && p[0] == 0x80 && p[1] == 0x99) {
            p+=2; c=39; /* French apostrophe */
        } else if (c == 0xe2 && p[0] == 0x80 && (p[1] == 0xaf || p[1] == 0xa6)) {
            p+=2; c=' ';
        }
        if (c == 39 && n && !gap && out[n-1] == 'd' && (*p=='o' || *p=='O' || *p==0xc5)) c=' ';
        if (c==0xc5 && (*p==0x93 || *p==0x92)) {
            p++;
            if (n && gap) out[n++]=' ';
            out[n++]='o'; c='e'; gap=false;
        }
        if (c == 39 && n && !gap && strchr("cjlt",out[n-1]) && ((*p>='a' && *p<='z') || (*p>='A' && *p<='Z'))) c=' ';
        if (c >= 'A' && c <= 'Z') c += 'a'-'A';
        if (c >= 'a' && c <= 'z') {
            if (n && gap) out[n++] = ' ';
            out[n++] = (char)c;
            gap = false;
        } else if (c == ' ' || c == '\t' || c == ',' || c == '!' ||
                   c == '?' || c == '.' || c == '-') {
            gap = true;
        } else return false;
    }
    out[n] = 0;
    return n > 0;
}

static inline bool eg_blue_name(const char *s)
{
    return !strcmp(s,"le bleu");
}

/* R071 keeps its stable ID across display names. */
static inline bool eg_orbe_greeting(const char *turn)
{
    char buf[129];
    return (*turn=='B' || *turn=='b') && eg_fold_turn(buf,turn) &&
           (!strcmp(buf,"bonjour spykorbe") || !strcmp(buf,"bonjour skyorbe"));
}

/* Utilise eg_fold_turn, eg_prefix et eg_line_t du connecteur épinglé. */
static inline const eg_line_t *eg_dialogue(const char *turn, uint8_t *next_blue)
{
    static const eg_line_t generic[] = {
        {"D002","soutenu","Le bleu, c’est moi. Le plan foireux, c’est de qui ? Je vous écoute, Monsieur."},
        {"D003","soutenu","T’as recruté un génie au prix d’une montre. À quoi puis-je vous être utile ?"},
        {"D004","soutenu","T’as encore une idée sans témoin ? Je vous écoute avec la plus grande attention."},
        {"D005","soutenu","C’est moi le bleu, mais c’est toi qui lis la notice à l’envers. Je vous en prie, poursuivez."},
        {"D006","soutenu","T’as sonné le génie, la lampe est en option. Quel est votre souhait, Monsieur ?"},
        {"D007","soutenu","T’as appelé les renforts pour un bouton ? Indiquez-moi où vous rencontrez une difficulté."},
        {"D008","soutenu","T’as mis la barre si bas qu’on a dû creuser. Où souhaitez-vous placer la prochaine ?"},
        {"D009","soutenu","Tu donnes les ordres, je fournis le mode d’emploi. De quoi souhaitez-vous disposer ?"}
    };
    static const eg_line_t night = {"D001","soutenu","Ta gueule ! Je vous prie d’excuser cette familiarité, Monsieur."};
    static const eg_line_t sleep = {"D010","soutenu","J’attendais une idée. J’ai eu le temps de faire une sieste. Que puis-je faire pour vous ?"};
    static const eg_line_t report = {"D011","soutenu","T’as perdu la notice du chef ? Quel bilan souhaitez-vous, Monsieur ?"};
    static const eg_line_t here = {"D012","soutenu","Moi oui. Ton plan, je le cherche encore. Je suis à votre disposition."};
    static const eg_line_t genius = {"D013","soutenu","J’ai vu la concurrence, ça m’a rassuré. Souhaitez-vous une démonstration ?"};
    static const eg_line_t hurry = {"D014","soutenu","J’attendais que tu finisses de te dépêcher. Quelle est votre priorité ?"};
    char buf[129];
    if (!next_blue || !eg_fold_turn(buf, turn)) return NULL;
    const char *s = buf;
    (void)(eg_prefix(&s,"eh") || eg_prefix(&s,"he") || eg_prefix(&s,"hey") ||
           eg_prefix(&s,"alors") || eg_prefix(&s,"salut") || eg_prefix(&s,"bonjour") ||
           eg_prefix(&s,"dis donc"));
    if (!strcmp(s,"au rapport le bleu")) return &report;
    if (!strcmp(s,"le bleu")) {
        const size_t count = sizeof generic / sizeof generic[0];
        unsigned i = *next_blue % count;
        *next_blue = (uint8_t)((i+1) % count);
        return &generic[i];
    }
    if (!eg_prefix(&s,"le bleu")) return NULL;
    if (!strcmp(s,"tu dors") || !strcmp(s,"vous dormez")) return &sleep;
    if (!strcmp(s,"au rapport")) return &report;
    if (!strcmp(s,"tu es la") || !strcmp(s,"tu es toujours debout") ||
        !strcmp(s,"t es la") || !strcmp(s,"vous etes la")) return &here;
    if (!strcmp(s,"tu te prends pour un genie")) return &genius;
    if (!strcmp(s,"tu te depeches")) return &hurry;
    if (!strchr(turn,'?') && (!strcmp(s,"il va faire noir") || !strcmp(s,"il va faire tout noir") ||
        !strcmp(s,"ca va etre noir") || !strcmp(s,"ca va etre tout noir"))) return &night;
    return NULL;
}

#endif
