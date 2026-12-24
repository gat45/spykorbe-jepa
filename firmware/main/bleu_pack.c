/* bleu_pack.c 23/12 — voir bleu_pack.h. Packs : 2 derniers Mo de « files » (0xC30000) et partition « modeles » (0x1000000, 16 Mo).
 * Console : >pack (liste et CRC relus). */
#include "bleu_pack.h"
#include <stdio.h>
#include <string.h>
#include "esp_flash.h"
#include "esp_flash_chips/esp_flash_types.h"   /* struct esp_flash_t (os_func) */
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#define P_MAX 12
static const char *TAG = "pack";
typedef struct { char nom[16]; uint32_t off, taille, crc, rsv; } ent_t;
typedef struct { char magic[8]; uint32_t version, n; ent_t e[P_MAX]; uint32_t crc; } tete_t;
/* Deux packs au même format : les 2 derniers Mo de « files » (LLM, Engram, PicoTTS), et la partition « modeles »
 * (16 Mo du haut de la flash, 1.75C seulement : voix enregistrée, écoute). */
typedef struct { const char *part; uint32_t off, taille; } src_t;
static const src_t SRC[2] = { {"files", 2 * 1024 * 1024, 2 * 1024 * 1024}, {"modeles", 0, 16 * 1024 * 1024} };
typedef struct { ent_t e; const esp_partition_t *p; uint32_t base; } trouve_t;

static const esp_partition_t *part(unsigned k)
{
    static const esp_partition_t *p[2]; static bool vu[2];
    if (!vu[k]) { vu[k] = true; p[k] = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, SRC[k].part); }
    return p[k] && p[k]->size >= SRC[k].off + SRC[k].taille ? p[k] : NULL;
}
static bool tete(unsigned k, tete_t *t)
{
    const esp_partition_t *p = part(k);
    const uint32_t o = SRC[k].off, sz = SRC[k].taille;
    if (!p || esp_partition_read(p, o, t, 16) != ESP_OK || memcmp(t->magic, "BLEUPACK", 8) || t->version != 1 || !t->n || t->n > P_MAX) return false;
    size_t n = t->n * sizeof(ent_t); uint32_t crc;
    if (esp_partition_read(p, o + 16, t->e, n) != ESP_OK || esp_partition_read(p, o + 16 + n, &crc, 4) != ESP_OK) return false;
    if (esp_rom_crc32_le(0, (const uint8_t *)t, 16 + n) != crc) return false;
    for (unsigned i = 0; i < t->n; i++) {
        t->e[i].nom[15] = 0;
        if (t->e[i].off > sz || t->e[i].taille > sz - t->e[i].off) return false;
    }
    return true;
}
static bool trouve(const char *nom, trouve_t *r)
{
    for (unsigned k = 0; k < 2; k++) {
        tete_t t;
        if (!tete(k, &t)) continue;
        for (unsigned i = 0; i < t.n; i++) if (!strcmp(t.e[i].nom, nom)) { r->e = t.e[i]; r->p = part(k); r->base = SRC[k].off; return true; }
    }
    return false;
}
bool bleu_pack_a(const char *nom) { trouve_t r; return trouve(nom, &r); }
uint32_t bleu_pack_taille(const char *nom) { trouve_t r; return trouve(nom, &r) ? r.e.taille : 0; }
bool bleu_pack_lire(const char *nom, uint32_t off, void *buf, uint32_t n)
{
    static trouve_t r; static char dernier[16];   /* une seule tâche lit (la voix) : on garde la dernière entrée */
    if (strncmp(dernier, nom, sizeof dernier)) { if (!trouve(nom, &r)) return false; strlcpy(dernier, nom, sizeof dernier); }
    if (off > r.e.taille || n > r.e.taille - off) return false;
    return esp_partition_read(r.p, r.base + r.e.off + off, buf, n) == ESP_OK;
}
void *bleu_pack_load(const char *nom, size_t taille)
{
    trouve_t r;
    if (!trouve(nom, &r) || (taille && r.e.taille != taille)) { ESP_LOGW(TAG, "%s absent ou d'une autre taille", nom); return NULL; }
    void *d = heap_caps_malloc(r.e.taille, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!d) { ESP_LOGW(TAG, "%s : %u octets de PSRAM manquent", nom, (unsigned)r.e.taille); return NULL; }
    if (esp_partition_read(r.p, r.base + r.e.off, d, r.e.taille) != ESP_OK || esp_rom_crc32_le(0, d, r.e.taille) != r.e.crc) {
        ESP_LOGE(TAG, "%s : CRC faux", nom); heap_caps_free(d); return NULL;
    }
    return d;
}
bool bleu_pack_ou(const char *nom, size_t taille, const void **partition, uint32_t *off)
{
    trouve_t r; uint32_t c = 0;
    if (!trouve(nom, &r) || r.e.taille != taille) return false;
    uint8_t *b = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b) return false;
    bool ok = true;
    for (uint32_t o = 0; ok && o < r.e.taille; o += 4096) {
        uint32_t n = r.e.taille - o < 4096 ? r.e.taille - o : 4096;
        ok = esp_partition_read(r.p, r.base + r.e.off + o, b, n) == ESP_OK;
        c = esp_rom_crc32_le(c, b, n);
    }
    heap_caps_free(b);
    if (!ok || c != r.e.crc) { ESP_LOGE(TAG, "%s : CRC faux", nom); return false; }
    *partition = r.p; *off = r.base + r.e.off;
    return true;
}
const void *bleu_pack_map(const char *nom, uint32_t *h)
{
    trouve_t r; const void *p = NULL; esp_partition_mmap_handle_t mh;
    if (!trouve(nom, &r) || esp_partition_mmap(r.p, r.base + r.e.off, r.e.taille, ESP_PARTITION_MMAP_DATA, &p, &mh) != ESP_OK) return NULL;
    bleu_flash_lock();
    bool ok = esp_rom_crc32_le(0, p, r.e.taille) == r.e.crc;
    bleu_flash_unlock();
    if (!ok) { ESP_LOGE(TAG, "%s : CRC faux", nom); esp_partition_munmap(mh); return NULL; }
    *h = mh;
    return p;
}
void bleu_pack_unmap(uint32_t h) { esp_partition_munmap(h); }
void bleu_flash_lock(void) { esp_flash_default_chip->os_func->start(esp_flash_default_chip->os_func_data, 0); }
void bleu_flash_unlock(void) { esp_flash_default_chip->os_func->end(esp_flash_default_chip->os_func_data); }

void bleu_flash_console(void);   /* plus bas */
bool bleu_pack_console(const char *line)
{
    if (!strcmp(line, "flash")) { bleu_flash_console(); return true; }
    if (strcmp(line, "pack")) return false;
    for (unsigned k = 0; k < 2; k++) {
        tete_t t;
        if (!part(k)) { printf("@pack %s : partition absente\n", SRC[k].part); continue; }
        if (!tete(k, &t)) { printf("@pack %s : vide\n", SRC[k].part); continue; }
        for (unsigned i = 0; i < t.n; i++) {
            uint32_t c = 0; static uint8_t b[4096]; int64_t t0 = esp_timer_get_time();
            for (uint32_t o = 0; o < t.e[i].taille; o += sizeof b) {
                uint32_t n = t.e[i].taille - o < sizeof b ? t.e[i].taille - o : sizeof b;
                if (esp_partition_read(part(k), SRC[k].off + t.e[i].off + o, b, n) != ESP_OK) break;
                c = esp_rom_crc32_le(c, b, n);
            }
            printf("@pack %s/%s taille=%u crc=%s ms=%u\n", SRC[k].part, t.e[i].nom, (unsigned)t.e[i].taille, c == t.e[i].crc ? "ok" : "FAUX", (unsigned)((esp_timer_get_time() - t0) / 1000));
        }
    }
    return true;
}

/* ---- Bilan de la flash de 32 Mo pour la page Mesures (24/12) ----
 * Occupé = amorce et table + image de l'application qui tourne + NVS utilisée + LittleFS utilisés + les deux packs de
 * modèles + la file hors ligne (réservée). Libre = le reste, dont la 2e place d'application (mises à jour). */
#include "bleu_stats.h"
#include "esp_app_format.h"
/* LittleFS n'est lié que dans certains profils : appel faible, absent = partition comptée pleine. */
extern esp_err_t esp_littlefs_info(const char *label, size_t *total, size_t *used) __attribute__((weak));
#include "esp_ota_ops.h"
#include "nvs.h"
static uint32_t image_taille(const esp_partition_t *p)
{
    esp_image_header_t h; esp_image_segment_header_t g;
    if (!p || esp_partition_read(p, 0, &h, sizeof h) != ESP_OK || h.magic != ESP_IMAGE_HEADER_MAGIC || h.segment_count > 16) return p ? p->size : 0;
    uint32_t o = sizeof h;
    for (unsigned i = 0; i < h.segment_count; i++) {
        if (esp_partition_read(p, o, &g, sizeof g) != ESP_OK || g.data_len > p->size) return p->size;
        o += sizeof g + g.data_len;
    }
    o = (o + 16) & ~15u;   /* somme de contrôle */
    if (h.hash_appended) o += 32;
    return o < p->size ? o : p->size;
}
void bleu_flash_bilan(bleu_flash_t *f)
{
    memset(f, 0, sizeof *f);
    if (esp_flash_get_size(NULL, &f->puce) != ESP_OK) f->puce = 32u << 20;
    f->systeme = 0x20000;   /* amorce, table, NVS, otadata, phy : comptés entiers jusqu'à l'application */
    const esp_partition_t *app = esp_ota_get_running_partition();
    f->app = image_taille(app); f->app_place = app ? app->size : 0;
    nvs_stats_t st;
    if (nvs_get_stats(NULL, &st) == ESP_OK) { f->nvs = st.used_entries * 32; f->nvs_total = st.total_entries * 32; }
    static const char *const fs[2] = {"apps", "files"};
    for (int i = 0; i < 2; i++) {
        size_t tot = 0, us = 0;
        const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, fs[i]);
        if (!esp_littlefs_info || esp_littlefs_info(fs[i], &tot, &us) != ESP_OK) us = p ? p->size - (i ? SRC[0].taille : 0) : 0;   /* non monté : compté plein */
        f->fichiers += us;
    }
    for (unsigned k = 0; k < 2; k++) {
        tete_t t;
        if (!tete(k, &t)) continue;
        uint32_t fin = 16 + t.n * sizeof(ent_t) + 4;
        for (unsigned i = 0; i < t.n; i++) {
            const ent_t *e = &t.e[i];
            if (e->off + e->taille > fin) fin = e->off + e->taille;
            if (!strcmp(e->nom, "transformer") || !strcmp(e->nom, "engram")) f->llm += e->taille;
            else if (!strncmp(e->nom, "voix", 4)) f->voix += e->taille;
            else f->autres += e->taille;
        }
        f->packs += fin; f->packs_place += SRC[k].taille;
    }
    const esp_partition_t *q = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "mg_queue");
    f->file = q ? q->size : 0;
    f->vivant = 512u * 1024;   /* état vivant de l'Orbe : 2 x 256 Kio en queue de « modeles » (avatar/vivant.h) */
    uint32_t occ = f->systeme + f->app + f->nvs + f->fichiers + f->packs + f->file + f->vivant;
    f->occupe = occ < f->puce ? occ : f->puce;
}
void bleu_flash_console(void)   /* >flash : les chiffres de la vue SAVOIR */
{
    bleu_flash_t f; bleu_flash_bilan(&f);
    unsigned a, b, c, d, e, gv, gn; bleu_ecoute_axes(&a, &b, &c, &d, &e); bleu_gout_axes(&gv, &gn);
    printf("@flash puce=%u occupe=%u libre=%u systeme=%u app=%u/%u nvs=%u/%u fichiers=%u packs=%u/%u llm=%u voix=%u autres=%u file=%u\n",
           (unsigned)f.puce, (unsigned)f.occupe, (unsigned)(f.puce - f.occupe), (unsigned)f.systeme, (unsigned)f.app, (unsigned)f.app_place,
           (unsigned)f.nvs, (unsigned)f.nvs_total, (unsigned)f.fichiers, (unsigned)f.packs, (unsigned)f.packs_place, (unsigned)f.llm,
           (unsigned)f.voix, (unsigned)f.autres, (unsigned)f.file);
    printf("@savoir ecoute=%u/%u prof=%s %u/%u phrases=%u gouts=%u/%u\n", a, b, bleu_prof_actif() ? "oui" : "non", c, d, e, gv, gn);
}
