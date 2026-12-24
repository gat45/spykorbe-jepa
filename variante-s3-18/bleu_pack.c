/* bleu_pack.c (variante S3-18 / SD) 24/12 — packs BLEUPACK v1 :
 *  - flash : 2 derniers Mo de « files » (0xC30000 : LLM, Engram, PicoTTS) et partition « modeles » si elle existe ;
 *  - SD    : /sdcard/orbe/modeles.bin (voix enregistrée, gabarits DTW) et /sdcard/orbe/experts.bin (repli).
 * Les lectures SD passent par stdio (pas de mmap) ; bleu_pack_map reste réservé à la flash. */
#include "bleu_pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_flash.h"
#include "esp_flash_chips/esp_flash_types.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#define P_MAX 12
#define SD_DIR "/sdcard/orbe"
static const char *TAG = "pack";
typedef struct { char nom[16]; uint32_t off, taille, crc, rsv; } ent_t;
typedef struct { char magic[8]; uint32_t version, n; ent_t e[P_MAX]; uint32_t crc; } tete_t;
typedef struct { const char *part; uint32_t off, taille; } src_t;
static const src_t SRC[2] = { {"files", 2 * 1024 * 1024, 2 * 1024 * 1024}, {"modeles", 0, 16 * 1024 * 1024} };
static const char *const SD_PACKS[2] = { SD_DIR "/modeles.bin", SD_DIR "/experts.bin" };
typedef struct { ent_t e; const esp_partition_t *p; uint32_t base; char sd[64]; } trouve_t;

static const esp_partition_t *part(unsigned k)
{
    static const esp_partition_t *p[2]; static bool vu[2];
    if (!vu[k]) { vu[k] = true; p[k] = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, SRC[k].part); }
    return p[k] && p[k]->size >= SRC[k].off + SRC[k].taille ? p[k] : NULL;
}
static bool tete_ok(tete_t *t, uint32_t sz)
{
    if (memcmp(t->magic, "BLEUPACK", 8) || t->version != 1 || !t->n || t->n > P_MAX) return false;
    for (unsigned i = 0; i < t->n; i++) {
        t->e[i].nom[15] = 0;
        if (t->e[i].off > sz || t->e[i].taille > sz - t->e[i].off) return false;
    }
    return true;
}
static bool tete(unsigned k, tete_t *t)
{
    const esp_partition_t *p = part(k);
    const uint32_t o = SRC[k].off, sz = SRC[k].taille;
    if (!p || esp_partition_read(p, o, t, 16) != ESP_OK || memcmp(t->magic, "BLEUPACK", 8)) return false;
    size_t n = P_MAX * sizeof(ent_t); uint32_t crc;
    if (esp_partition_read(p, o + 16, t->e, n) != ESP_OK) return false;
    if (t->n < 1 || t->n > P_MAX) return false;
    n = t->n * sizeof(ent_t);
    if (esp_partition_read(p, o + 16 + n, &crc, 4) != ESP_OK) return false;
    if (esp_rom_crc32_le(0, (const uint8_t *)t, 16 + n) != crc) return false;
    return tete_ok(t, sz);
}
static bool sd_tete(const char *path, tete_t *t, long *fsize)
{
    FILE *f = fopen(path, "rb"); if (!f) return false;
    bool ok = false;
    if (fseek(f, 0, SEEK_END) == 0) {
        long sz = ftell(f); if (fsize) *fsize = sz;
        if (sz > 0 && fseek(f, 0, SEEK_SET) == 0 && fread(t, 1, 16, f) == 16 && !memcmp(t->magic, "BLEUPACK", 8) && t->version == 1 && t->n >= 1 && t->n <= P_MAX) {
            size_t n = t->n * sizeof(ent_t); uint32_t crc;
            if (fread(t->e, 1, n, f) == n && fread(&crc, 1, 4, f) == 4 && esp_rom_crc32_le(0, (const uint8_t *)t, 16 + n) == crc && tete_ok(t, (uint32_t)sz)) ok = true;
        }
    }
    fclose(f); return ok;
}
static bool trouve(const char *nom, trouve_t *r)
{
    for (unsigned k = 0; k < 2; k++) {
        tete_t t;
        if (!tete(k, &t)) continue;
        for (unsigned i = 0; i < t.n; i++) if (!strcmp(t.e[i].nom, nom)) { r->e = t.e[i]; r->p = part(k); r->base = SRC[k].off; r->sd[0] = 0; return true; }
    }
    for (unsigned k = 0; k < 2; k++) {
        tete_t t; long sz = 0;
        if (!sd_tete(SD_PACKS[k], &t, &sz)) continue;
        for (unsigned i = 0; i < t.n; i++) if (!strcmp(t.e[i].nom, nom)) { r->e = t.e[i]; r->p = NULL; r->base = 0; strlcpy(r->sd, SD_PACKS[k], sizeof r->sd); return true; }
    }
    return false;
}
static bool lire_sd(const char *path, uint32_t off, void *buf, uint32_t n)
{
    FILE *f = fopen(path, "rb"); if (!f) return false;
    bool ok = fseek(f, (long)off, SEEK_SET) == 0 && fread(buf, 1, n, f) == n;
    fclose(f); return ok;
}
bool bleu_pack_a(const char *nom) { trouve_t r; return trouve(nom, &r); }
uint32_t bleu_pack_taille(const char *nom) { trouve_t r; return trouve(nom, &r) ? r.e.taille : 0; }
bool bleu_pack_lire(const char *nom, uint32_t off, void *buf, uint32_t n)
{
    static trouve_t r; static char dernier[16];
    if (strncmp(dernier, nom, sizeof dernier)) { if (!trouve(nom, &r)) return false; strlcpy(dernier, nom, sizeof dernier); }
    if (off > r.e.taille || n > r.e.taille - off) return false;
    if (!r.p) return lire_sd(r.sd, r.e.off + off, buf, n);
    return esp_partition_read(r.p, r.base + r.e.off + off, buf, n) == ESP_OK;
}
void *bleu_pack_load(const char *nom, size_t taille)
{
    trouve_t r;
    if (!trouve(nom, &r) || (taille && r.e.taille != taille)) { ESP_LOGW(TAG, "%s absent ou d'une autre taille", nom); return NULL; }
    void *d = heap_caps_malloc(r.e.taille, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!d) { ESP_LOGW(TAG, "%s : %u octets de PSRAM manquent", nom, (unsigned)r.e.taille); return NULL; }
    bool ok = r.p ? esp_partition_read(r.p, r.base + r.e.off, d, r.e.taille) == ESP_OK : lire_sd(r.sd, r.e.off, d, r.e.taille);
    if (!ok || esp_rom_crc32_le(0, d, r.e.taille) != r.e.crc) {
        ESP_LOGE(TAG, "%s : %s", nom, ok ? "CRC faux" : "lecture impossible"); heap_caps_free(d); return NULL;
    }
    return d;
}
bool bleu_pack_ou(const char *nom, size_t taille, const void **partition, uint32_t *off)
{
    trouve_t r; uint32_t c = 0;
    if (!trouve(nom, &r) || !r.p || r.e.taille != taille) return false;   /* flash uniquement (mmap/partition) */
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
    if (!trouve(nom, &r) || !r.p) return NULL;   /* SD : non mmapable ; passer par bleu_pack_load */
    if (esp_partition_mmap(r.p, r.base + r.e.off, r.e.taille, ESP_PARTITION_MMAP_DATA, &p, &mh) != ESP_OK) return NULL;
    bleu_flash_lock();
    bool ok = esp_rom_crc32_le(0, p, r.e.taille) == r.e.crc;
    bleu_flash_unlock();
    if (!ok) { ESP_LOGE(TAG, "%s : CRC faux", nom); esp_partition_munmap(mh); return NULL; }
    *h = mh; return p;
}
void bleu_pack_unmap(uint32_t h) { esp_partition_munmap(h); }
void bleu_flash_lock(void) { esp_flash_default_chip->os_func->start(esp_flash_default_chip->os_func_data, 0); }
void bleu_flash_unlock(void) { esp_flash_default_chip->os_func->end(esp_flash_default_chip->os_func_data); }

bool bleu_pack_console(const char *line)
{
    if (strcmp(line, "pack")) return false;
    for (unsigned k = 0; k < 2; k++) {
        tete_t t;
        if (!part(k)) { printf("@pack %s : partition absente\n", SRC[k].part); continue; }
        if (!tete(k, &t)) { printf("@pack %s : vide\n", SRC[k].part); continue; }
        for (unsigned i = 0; i < t.n; i++) {
            uint32_t c = 0; static uint8_t b[4096];
            for (uint32_t o = 0; o < t.e[i].taille; o += sizeof b) {
                uint32_t n = t.e[i].taille - o < sizeof b ? t.e[i].taille - o : sizeof b;
                if (esp_partition_read(part(k), SRC[k].off + t.e[i].off + o, b, n) != ESP_OK) break;
                c = esp_rom_crc32_le(c, b, n);
            }
            printf("@pack %s/%s taille=%u crc=%s\n", SRC[k].part, t.e[i].nom, (unsigned)t.e[i].taille, c == t.e[i].crc ? "ok" : "FAUX");
        }
    }
    for (unsigned k = 0; k < 2; k++) {
        tete_t t; long sz = 0;
        if (!sd_tete(SD_PACKS[k], &t, &sz)) { printf("@pack sd:%s : absent\n", SD_PACKS[k]); continue; }
        for (unsigned i = 0; i < t.n; i++) {
            uint32_t c = 0; static uint8_t b[4096];
            for (uint32_t o = 0; o < t.e[i].taille; o += sizeof b) {
                uint32_t n = t.e[i].taille - o < sizeof b ? t.e[i].taille - o : sizeof b;
                if (!lire_sd(SD_PACKS[k], t.e[i].off + o, b, n)) { c = ~0u; break; }
                c = esp_rom_crc32_le(c, b, n);
            }
            printf("@pack sd:%s/%s taille=%u crc=%s\n", SD_PACKS[k], t.e[i].nom, (unsigned)t.e[i].taille, c == t.e[i].crc ? "ok" : "FAUX");
        }
    }
    fflush(stdout); return true;
}
