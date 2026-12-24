/* Notes .md pour Muse + réglages en direct (notes.py, 22/12).
 * Notes : 3 Mo de la partition « files » à partir de 1 Mo (le journal prend le premier Mo).
 *   Secteur d'index à 1 Mo (32 entrées), données à partir de 1 Mo + 4 Kio, ajoutées à la suite.
 *   Console USB : >md.begin=<nom>  >md.data=<base64>  >md.end  >md.list  >md.cat=<nom>  >md.rm=<nom>  >md.clear
 *   Une note réécrite remplace la précédente (même nom). Chaque note commence sur un secteur effacé.
 *   md.clear efface aussi les données. Muse et md.cat lisent au plus N_READ octets par note.
 *   Muse : outil Link « bleu.notes » (lecture, 3 Kio au plus par réponse ; « cherche » = lignes contenant un mot).
 *   23/12 : verrou (console USB et Muse en même temps), compactage quand la zone est pleine.
 * Réglages : >tune.list  >tune.<nom>=<valeur>  (gardés en NVS « bleu », clés t_<nom>).
 * API locale : >api.on / >api.off, ou outil Link « bleu.api » (NVS bleu/api). api_bleu.py la respecte. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_partition.h"
#include "nvs.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <ctype.h>

#define N_BASE (1024 * 1024)
#define N_DATA (N_BASE + 4096)
#define N_END (2 * 1024 * 1024 - 8192)   /* 23/12 : puis 2 secteurs pour l'état du JEPA (journal.c), puis les modèles (bleu_pack.c) */
#define N_MAX 32
#define N_READ 3072
typedef struct { char magic[4]; char name[24]; uint32_t off, len; } note_t;   /* 36 octets ; magic "NOTE", effacé = 0xFF */

static const esp_partition_t *s_p;
static SemaphoreHandle_t s_mx;   /* 23/12 : console et Muse écrivent l'index */
#define LOCK() do { if (s_mx) xSemaphoreTake(s_mx, portMAX_DELAY); } while (0)
#define UNLOCK() do { if (s_mx) xSemaphoreGive(s_mx); } while (0)
static EXT_RAM_BSS_ATTR note_t s_idx[N_MAX];   /* PSRAM (bilan P6) */
static int s_n;
static uint32_t s_free = N_DATA;
static char s_cur[24];
static uint32_t s_cur_off, s_cur_len;
static bool s_writing;
static volatile bool s_api = false;   /* opt-in : >api.on ou outil bleu.api */

/* ---- réglages en direct ---- */
float bleu_t_world = 1.5f, bleu_t_faces = .25f;
int bleu_t_first = 60, bleu_t_idle = 20, bleu_t_bored = 75;
static const struct { const char *name; char type; void *p; float lo, hi; } s_tune[] = {
    {"world", 'f', &bleu_t_world, .1f, 10},   /* seuil de surprise du monde pour un clin d'œil */
    {"faces", 'f', &bleu_t_faces, .01f, 2},   /* seuil de surprise des faces pour une réplique */
    {"first", 'i', &bleu_t_first, 10, 3600},  /* s avant la première initiative */
    {"idle", 'i', &bleu_t_idle, 5, 3600},     /* s de repos avant une initiative */
    {"bored", 'i', &bleu_t_bored, 20, 7200},  /* s de calme avant une proposition */
};

static void nv_set(const char *k, const void *v, size_t n)
{
    nvs_handle_t h;
    if (nvs_open("bleu", NVS_READWRITE, &h) == ESP_OK) { nvs_set_blob(h, k, v, n); nvs_commit(h); nvs_close(h); }
}
static bool nv_get(nvs_handle_t h, const char *k, void *v, size_t n) { size_t l = n; return nvs_get_blob(h, k, v, &l) == ESP_OK && l == n; }

bool bleu_api_on(void) { return s_api; }
void bleu_api_set(bool on) { uint8_t v = on; s_api = on; nv_set("api", &v, 1); }

static void idx_load(void)
{
    s_n = 0; s_free = N_DATA;
    if (!s_p) return;
    for (int i = 0; i < N_MAX; i++) {
        note_t e;
        if (esp_partition_read(s_p, N_BASE + i * sizeof e, &e, sizeof e) != ESP_OK || memcmp(e.magic, "NOTE", 4)) break;
        e.name[23] = 0;
        s_idx[s_n++] = e;
        if (e.off + e.len > s_free) s_free = (e.off + e.len + 4095) & ~4095u;   /* note suivante : secteur neuf */
    }
}

void notes_start(void)
{
    if (!s_mx) s_mx = xSemaphoreCreateMutex();
    s_p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "files");
    if (s_p && s_p->size < N_END) s_p = NULL;
    idx_load();
    nvs_handle_t h;
    if (nvs_open("bleu", NVS_READONLY, &h) == ESP_OK) {
        uint8_t a;
        if (nv_get(h, "api", &a, 1)) s_api = a;
        for (size_t i = 0; i < sizeof s_tune / sizeof *s_tune; i++) {
            char k[16]; snprintf(k, sizeof k, "t_%s", s_tune[i].name);
            float f; int n;
            if (s_tune[i].type == 'f' && nv_get(h, k, &f, sizeof f)) *(float *)s_tune[i].p = f;
            if (s_tune[i].type == 'i' && nv_get(h, k, &n, sizeof n)) *(int *)s_tune[i].p = n;
        }
        nvs_close(h);
    }
}

static int b64v(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

static bool write_raw(uint32_t off, const void *d, size_t n)
{
    /* Secteur neuf : effacé avant la première écriture (les données vont toujours vers l'avant). */
    for (uint32_t s = (off + 4095) & ~4095u; s < off + n; s += 4096)
        if (esp_partition_erase_range(s_p, s, 4096) != ESP_OK) return false;
    return esp_partition_write(s_p, off, d, n) == ESP_OK;
}

static bool idx_write(void)   /* réécrit tout l'index (remplacement, suppression) */
{
    if (esp_partition_erase_range(s_p, N_BASE, 4096) != ESP_OK) return false;
    return !s_n || esp_partition_write(s_p, N_BASE, s_idx, s_n * sizeof(note_t)) == ESP_OK;
}
static void idx_drop(const char *name)
{
    int w = 0;
    for (int i = 0; i < s_n; i++) if (strcmp(s_idx[i].name, name)) s_idx[w++] = s_idx[i];
    s_n = w;
}
static bool write_raw(uint32_t off, const void *d, size_t n);
static bool notes_compact(void)   /* recopie les notes vivantes au début de la zone (versions mortes récupérées) */
{
    uint32_t live = 0;
    for (int i = 0; i < s_n; i++) live += (s_idx[i].len + 4095) & ~4095u;
    if (live >= s_free - N_DATA) return false;   /* rien à gagner */
    char *b = heap_caps_malloc(live ? live : 1, MALLOC_CAP_SPIRAM);
    if (!b) { printf("@md compactage impossible (mémoire, %u Kio vivants)\n", (unsigned)(live / 1024)); return false; }
    uint32_t o = 0; bool ok = true;
    for (int i = 0; i < s_n && ok; i++) {
        ok = esp_partition_read(s_p, s_idx[i].off, b + o, s_idx[i].len) == ESP_OK;
        s_idx[i].off = N_DATA + o; o += (s_idx[i].len + 4095) & ~4095u;
    }
    /* coupure de courant ici = notes perdues : on ne compacte que quand c'est nécessaire */
    ok = ok && esp_partition_erase_range(s_p, N_DATA, (s_free - N_DATA + 4095) & ~4095u) == ESP_OK;
    for (int i = 0, oo = 0; i < s_n && ok; i++) {
        ok = !s_idx[i].len || esp_partition_write(s_p, s_idx[i].off, b + oo, s_idx[i].len) == ESP_OK;
        oo += (s_idx[i].len + 4095) & ~4095u;
    }
    free(b);
    ok = ok && idx_write();
    idx_load();
    printf("@md compactage %s, libre_kb=%u\n", ok ? "ok" : "ERREUR", (unsigned)((N_END - s_free) / 1024));
    return ok;
}
static const note_t *find(const char *name)
{
    for (int i = s_n - 1; i >= 0; i--) if (!strcmp(s_idx[i].name, name)) return &s_idx[i];   /* la plus récente */
    return NULL;
}

/* Texte des notes pour Muse : une note (nom) ou toutes, tronqué à cap octets. */
static size_t notes_text_u(const char *name, char *out, size_t cap)
{
    size_t w = 0;
    if (!s_p || !cap) return 0;
    for (int i = 0; i < s_n && w + 1 < cap; i++) {
        const note_t *e = &s_idx[i];
        if (name && *name ? strcmp(e->name, name) : find(e->name) != e) continue;
        if (!name || !*name) w += snprintf(out + w, cap - w, "\n## %s\n", e->name);
        if (w >= cap) break;
        size_t n = e->len < cap - 1 - w ? e->len : cap - 1 - w;
        if (esp_partition_read(s_p, e->off, out + w, n) != ESP_OK) break;
        w += n;
    }
    if (w >= cap) w = cap - 1;
    out[w] = 0;
    return w;
}

static bool notes_console_u(const char *line)
{
    if (!strncmp(line, "tune.", 5)) {
        if (!strcmp(line, "tune.list")) {
            printf("@tune world=%.3f faces=%.3f first=%d idle=%d bored=%d api=%d\n", bleu_t_world, bleu_t_faces,
                   bleu_t_first, bleu_t_idle, bleu_t_bored, s_api);
            return true;
        }
        const char *eq = strchr(line + 5, '=');
        if (!eq) return false;
        for (size_t i = 0; i < sizeof s_tune / sizeof *s_tune; i++) {
            if (strlen(s_tune[i].name) != (size_t)(eq - line - 5) || strncmp(line + 5, s_tune[i].name, eq - line - 5)) continue;
            char *end; float v = strtof(eq + 1, &end);
            if (end == eq + 1 || *end || v < s_tune[i].lo || v > s_tune[i].hi || (s_tune[i].type == 'i' && v != (float)(int)v)) { printf("@tune refus %s\n", s_tune[i].name); return true; }
            char k[16]; snprintf(k, sizeof k, "t_%s", s_tune[i].name);
            if (s_tune[i].type == 'f') { *(float *)s_tune[i].p = v; nv_set(k, &v, sizeof v); }
            else { int n = (int)v; *(int *)s_tune[i].p = n; nv_set(k, &n, sizeof n); }
            printf("@tune %s=%g\n", s_tune[i].name, v);
            return true;
        }
        printf("@tune inconnu\n");
        return true;
    }
    if (!strcmp(line, "api.on") || !strcmp(line, "api.off")) { bleu_api_set(line[5] == 'n'); printf("@api %s\n", s_api ? "on" : "off"); return true; }
    if (!strncmp(line, "sd.", 3)) {   /* 25/12 : écrire un fichier sur la SD depuis la console (orbe/lettres.lmo...) */
        static FILE *sdf; static char spath[96]; static uint32_t sdn;
        if (!strncmp(line, "sd.begin=", 9)) {
            const char *q = line + 9;
            if (!q[0] || q[0] == '/' || strstr(q, "..")) { printf("@sd nom relatif sans .. attendu (ex. orbe/lettres.lmo)\n"); return true; }
            if (sdf) { fclose(sdf); sdf = NULL; }
            snprintf(spath, sizeof spath, "/sdcard/%s", q);
            sdf = fopen(spath, "wb"); sdn = 0;
            printf(sdf ? "@sd begin %s\n" : "@sd open refuse %s\n", spath);
            return true;
        }
        if (!strncmp(line, "sd.data=", 8)) {
            if (!sdf) { printf("@sd pas de sd.begin\n"); return true; }
            uint8_t buf[180]; size_t n = 0; int acc = 0, bits = 0;
            for (const char *c = line + 8; *c; c++) {
                int v = b64v(*c); if (v < 0) continue;
                acc = (acc << 6) | v; bits += 6;
                if (bits >= 8) { bits -= 8; if (n < sizeof buf) buf[n++] = (uint8_t)((acc >> bits) & 0xFF); }
            }
            if (fwrite(buf, 1, n, sdf) != n) { printf("@sd erreur ecriture\n"); return true; }
            sdn += (uint32_t)n; printf("@sd ok %u\n", (unsigned)sdn);
            return true;
        }
        if (!strcmp(line, "sd.end")) {
            if (!sdf) { printf("@sd pas de sd.begin\n"); return true; }
            bool ok = fflush(sdf) == 0; fclose(sdf); sdf = NULL;
            printf("@sd saved %s %u octets%s\n", spath, (unsigned)sdn, ok ? "" : " (flush erreur)");
            return true;
        }
        return false;
    }
    if (strncmp(line, "md.", 3)) return false;
    if (!s_p) { printf("@md pas de partition\n"); return true; }
    if (!strncmp(line, "md.begin=", 9)) {
        if (N_END - s_free < 256 * 1024) notes_compact();
        snprintf(s_cur, sizeof s_cur, "%s", line + 9);
        bool same = false; for (int i = 0; i < s_n; i++) same |= !strcmp(s_idx[i].name, s_cur);
        s_cur_len = 0; s_writing = s_cur[0] && (s_n < N_MAX || same) && s_free < N_END;
        s_cur_off = s_free;
        printf(s_writing ? "@md begin %s\n" : "@md refus (index plein ou nom vide)\n", s_cur);
    } else if (!strncmp(line, "md.data=", 8)) {
        if (!s_writing) { printf("@md pas de md.begin\n"); return true; }
        uint8_t buf[192]; size_t n = 0; int acc = 0, bits = 0;
        for (const char *c = line + 8; *c && n < sizeof buf; c++) {
            int v = b64v(*c); if (v < 0) continue;
            acc = (acc << 6) | v; bits += 6;
            if (bits >= 8) { bits -= 8; buf[n++] = (acc >> bits) & 0xFF; }
        }
        if (s_cur_off + s_cur_len + n > N_END || !write_raw(s_cur_off + s_cur_len, buf, n)) {
            s_writing = false; s_free = (s_cur_off + s_cur_len + 4095) & ~4095u;   /* rien de réutilisé à moitié */
            printf("@md erreur écriture (note abandonnée)\n"); return true; }
        s_cur_len += n;
        printf(s_cur_len > N_READ ? "@md ok %u (au-delà de %d octets, Muse ne lira que le début)\n" : "@md ok %u\n", (unsigned)s_cur_len, N_READ);
    } else if (!strcmp(line, "md.end")) {
        if (!s_writing) { printf("@md pas de md.begin\n"); return true; }
        note_t e = {{'N', 'O', 'T', 'E'}, {0}, s_cur_off, s_cur_len};
        snprintf(e.name, sizeof e.name, "%s", s_cur);
        idx_drop(e.name);
        s_idx[s_n++] = e;
        s_writing = false;
        if (!idx_write()) printf("@md erreur index\n");
        idx_load();
        printf("@md saved %s %u octets\n", e.name, (unsigned)e.len);
    } else if (!strcmp(line, "md.list")) {
        printf("@md list n=%d libre_kb=%u :", s_n, (unsigned)((N_END - s_free) / 1024));
        for (int i = 0; i < s_n; i++) if (find(s_idx[i].name) == &s_idx[i]) printf(" %s(%u)", s_idx[i].name, (unsigned)s_idx[i].len);
        printf("\n");
    } else if (!strncmp(line, "md.cat=", 7)) {
        const note_t *e = find(line + 7);
        printf("@md cat begin\n");
        for (uint32_t o = 0; e && o < e->len; o += 256) {   /* en morceaux : pas de tampon de 4 Kio */
            char t[256]; uint32_t n = e->len - o < 256 ? e->len - o : 256;
            if (esp_partition_read(s_p, e->off + o, t, n) != ESP_OK) break;
            fwrite(t, 1, n, stdout);
        }
        printf("\n@md cat end\n");
    } else if (!strncmp(line, "md.rm=", 6)) {
        int before = s_n; idx_drop(line + 6);
        if (s_n != before) idx_write();
        printf("@md rm %s %s\n", line + 6, s_n != before ? "ok" : "absent");
    } else if (!strcmp(line, "md.clear")) {
        esp_partition_erase_range(s_p, N_BASE, s_free > N_BASE ? s_free - N_BASE : 4096);   /* index et données (confidentialité) */
        idx_load();
        printf("@md cleared (données effacées)\n");
    } else return false;
    return true;
}

/* refs.py 22/12 : ajoute du texte à la fin d'une note (base de références que Muse enrichit). */
static bool notes_append_u(const char *name, const char *txt)
{
    if (!s_p || !name || !*name || !txt || s_writing) return false;
    const note_t *o = find(name);
    size_t old = o ? o->len : 0, n = strlen(txt);
    if (old + n > 64 * 1024) return false;
    bool same = o != NULL;
    if (!same && s_n >= N_MAX) return false;
    uint32_t off = (s_free + 4095) & ~4095u;
    if (off + old + n > N_END && notes_compact()) { o = find(name); off = s_free; }
    if (off + old + n > N_END) return false;
    char *b = heap_caps_malloc(old + n, MALLOC_CAP_SPIRAM);
    if (!b) return false;
    bool ok = (!old || esp_partition_read(s_p, o->off, b, old) == ESP_OK);
    memcpy(b + old, txt, n);
    ok = ok && write_raw(off, b, old + n);
    free(b);
    s_free = (off + old + n + 4095) & ~4095u;
    if (!ok) return false;
    note_t e = {{'N', 'O', 'T', 'E'}, {0}, off, (uint32_t)(old + n)};
    snprintf(e.name, sizeof e.name, "%s", name);
    idx_drop(e.name);
    s_idx[s_n++] = e;
    ok = idx_write();
    idx_load();
    return ok;
}

/* ---- 23/12 : recherche et accès verrouillé ---- */
static bool has_word(const char *l, size_t n, const char *q)   /* q dans la ligne, sans casse */
{
    size_t m = strlen(q);
    for (size_t i = 0; i + m <= n; i++) {
        size_t k = 0;
        while (k < m && tolower((unsigned char)l[i + k]) == tolower((unsigned char)q[k])) k++;
        if (k == m) return true;
    }
    return false;
}
static size_t notes_find_u(const char *q, char *out, size_t cap)
{
    size_t w = 0;
    if (!s_p || !cap) return 0;
    out[0] = 0;
    if (!q || strlen(q) < 2) return 0;
    for (int i = 0; i < s_n; i++) {
        const note_t *e = &s_idx[i];
        uint32_t len = e->len < 128 * 1024 ? e->len : 128 * 1024;
        char *b = heap_caps_malloc(len + 1, MALLOC_CAP_SPIRAM);
        if (!b) break;
        if (esp_partition_read(s_p, e->off, b, len) == ESP_OK)
            for (uint32_t a = 0; a < len; ) {
                uint32_t z = a; while (z < len && b[z] != '\n') z++;
                if (has_word(b + a, z - a, q) && w + (z - a) + 40 < cap)
                    w += snprintf(out + w, cap - w, "%s: %.*s\n", e->name, (int)(z - a), b + a);
                a = z + 1;
            }
        free(b);
    }
    return w;
}
size_t notes_text(const char *name, char *out, size_t cap) { LOCK(); size_t n = notes_text_u(name, out, cap); UNLOCK(); return n; }
size_t notes_find(const char *q, char *out, size_t cap) { LOCK(); size_t n = notes_find_u(q, out, cap); UNLOCK(); return n; }
bool notes_append(const char *name, const char *txt) { LOCK(); bool ok = notes_append_u(name, txt); UNLOCK(); return ok; }
bool orb_weights_console(const char *line);
bool bleu_llm_console(const char *line);
bool bleu_pack_console(const char *line);
bool bleu_voix_console(const char *line);
bool bleu_ecoute_console(const char *line);
bool bleu_prof_console(const char *line);
bool notes_console(const char *line)
{
    if (!strncmp(line, "w.", 2)) return orb_weights_console(line);
    if (bleu_pack_console(line) || bleu_voix_console(line) || bleu_ecoute_console(line) || bleu_prof_console(line)) return true;
    if (!strncmp(line, "llm.", 4)) return bleu_llm_console(line);   /* llm/bleu_llm.c */   /* weights.py (manquait : w.* inconnu) */
    if (!strncmp(line, "md.find=", 8)) {
        char *t = heap_caps_malloc(N_READ, MALLOC_CAP_SPIRAM);
        if (t) { notes_find(line + 8, t, N_READ); printf("@md find begin\n%s@md find end\n", t); free(t); }
        return true;
    }
    LOCK(); bool r = notes_console_u(line); UNLOCK(); return r;
}
