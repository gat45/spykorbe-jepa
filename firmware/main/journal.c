/* Journal complet sur la carte (journal.py, 22/12).
 * Chaque ligne ESP_LOG va aussi dans un tampon PSRAM de 64 Kio. Toutes les 5 s, une tâche l'écrit dans
 * le premier Mo de la partition « files » (inutilisée sur la 1.75C sans avatar), en anneau de secteurs 4 Kio :
 * le plus ancien est effacé quand l'anneau est plein. Survit aux redémarrages. Aucune bibliothèque de fichiers,
 * table des partitions et NVS inchangés (hors clé « log » du namespace « bleu »).
 * Console USB : >log.status  >log.dump  >log.clear  >log.off  >log.on */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#define J_RING (64 * 1024)
#define J_SEC 4096
#define J_SIZE (1024 * 1024)
#define J_NSEC (J_SIZE / J_SEC)
#define J_MAGIC "JRNL"   /* 4 premiers octets de chaque secteur écrit */

static char *s_ring;
static volatile size_t s_head, s_tail;
static volatile unsigned s_lost, s_fail;
static volatile uint32_t s_written_b;   /* octets, pas Kio arrondis (bilan 22/12 P2) */
static volatile bool s_on = true;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static vprintf_like_t s_prev;
static const esp_partition_t *s_part;
static size_t s_pos;   /* prochain octet à écrire, dans [0, J_SIZE) */

static int j_vprintf(const char *fmt, va_list ap)
{
    if (s_on && s_ring) {
        char line[256];
        va_list cp;
        va_copy(cp, ap);
        int n = vsnprintf(line, sizeof line, fmt, cp);
        va_end(cp);
        if (n > (int)sizeof line - 1) n = sizeof line - 1;
        if (n > 0) {
            portENTER_CRITICAL_SAFE(&s_mux);
            size_t used = (s_head - s_tail + J_RING) % J_RING;
            if (used + n >= J_RING - 1) s_lost++;
            else for (int i = 0; i < n; i++) { s_ring[s_head] = line[i]; s_head = (s_head + 1) % J_RING; }
            portEXIT_CRITICAL_SAFE(&s_mux);
        }
    }
    return s_prev ? s_prev(fmt, ap) : vprintf(fmt, ap);
}

static bool j_sector_used(int sec)
{
    char m[4];
    return esp_partition_read(s_part, (size_t)sec * J_SEC, m, 4) == ESP_OK && !memcmp(m, J_MAGIC, 4);
}

/* Fin des données : le premier secteur libre qui suit un secteur écrit ; dans ce secteur, le premier 0xFF. */
static void j_find_end(void)
{
    int start = -1;
    for (int s = 0; s < J_NSEC; s++)
        if (j_sector_used(s) && !j_sector_used((s + 1) % J_NSEC)) { start = s; break; }
    if (start < 0) { s_pos = 0; return; }   /* vide (ou jamais formaté : on repart du début) */
    size_t base = (size_t)start * J_SEC, lo = 4, hi = J_SEC;
    uint8_t b[64];
    for (size_t off = 4; off < J_SEC; off += sizeof b) {
        esp_partition_read(s_part, base + off, b, sizeof b);
        for (size_t i = 0; i < sizeof b; i++) if (b[i] == 0xFF) { hi = off + i; goto done; }
    }
done:
    (void)lo;
    s_pos = base + hi;
    if (s_pos % J_SEC == 0) s_pos %= J_SIZE;
}

static bool j_write(const char *d, size_t n)
{
    while (n) {
        if (s_pos % J_SEC == 0) {   /* nouveau secteur : effacer, marquer, et effacer le suivant (fin visible) */
            int sec = s_pos / J_SEC;
            if (esp_partition_erase_range(s_part, (size_t)sec * J_SEC, J_SEC) != ESP_OK) return false;
            if (esp_partition_write(s_part, (size_t)sec * J_SEC, J_MAGIC, 4) != ESP_OK) return false;
            int nx = (sec + 1) % J_NSEC;
            if (j_sector_used(nx)) esp_partition_erase_range(s_part, (size_t)nx * J_SEC, J_SEC);
            s_pos += 4;
        }
        size_t room = J_SEC - s_pos % J_SEC, k = n < room ? n : room;
        if (esp_partition_write(s_part, s_pos, d, k) != ESP_OK) return false;
        s_pos = (s_pos + k) % J_SIZE;
        d += k; n -= k;
        s_written_b += k;
    }
    return true;
}

static void j_flush(void)
{
    static char chunk[1024];
    if (!s_part) return;
    for (;;) {
        size_t n = 0;
        portENTER_CRITICAL(&s_mux);
        while (s_tail != s_head && n < sizeof chunk) {
            char c = s_ring[s_tail];
            chunk[n++] = c == (char)0xFF ? '?' : c;   /* 0xFF marque la fin des données */
            s_tail = (s_tail + 1) % J_RING;
        }
        portEXIT_CRITICAL(&s_mux);
        if (!n) break;
        if (!j_write(chunk, n)) { s_fail++; break; }
    }
}

/* 23/12 : l'état appris du JEPA (bleu_jepa.h), deux secteurs en alternance juste avant les modèles.
 * C'est cette tâche qui écrit la flash ; le calcul se fait dans la tâche de l'Orbe (échange par copie). */
#define JP_OFF (2 * 1024 * 1024 - 8192)
#define JP_MAGIC 0x4a504232u   /* « JPB2 » (stats incluses) : à changer si BleuJepaAcquis change de sens à taille égale */
#define JP_EVERY_S 1800
typedef struct { uint32_t magic, seq, size, crc; } jp_hdr_t;
extern size_t bleu_jepa_size(void); extern void *bleu_jepa_buffer(void); extern bool bleu_jepa_ask(void);
extern bool bleu_jepa_copy_ready(void); extern void bleu_jepa_written(bool ok); extern void bleu_jepa_loaded(void);
extern bool bleu_jepa_buffer_sane(void);
static uint32_t s_jp_seq;
/* 24/12 : la séquence n'est retenue qu'APRÈS lecture, CRC, parité et santé des poids.
   Un secteur 0 corrompu (seq 8) ne doit pas faire écrire seq 9 dans le secteur 1 sain (seq 7) :
   s_jp_seq reste 7, la prochaine sauvegarde (seq 8, pair -> secteur 0) écrase le corrompu. */
static void jp_load(void)
{
    jp_hdr_t h[2];
    for (int k = 0; k < 2; k++) if (esp_partition_read(s_part, JP_OFF + k * J_SEC, &h[k], sizeof h[k]) != ESP_OK) h[k].magic = 0;
    for (int pass = 0; pass < 2; pass++) {   /* le plus récent valide, sinon l'autre */
        int k = -1;
        for (int i = 0; i < 2; i++) if (h[i].magic == JP_MAGIC && h[i].size == bleu_jepa_size() && (k < 0 || h[i].seq > h[k].seq)) k = i;
        if (k < 0) return;
        if ((h[k].seq & 1u) == (unsigned)k
            && esp_partition_read(s_part, JP_OFF + k * J_SEC + sizeof(jp_hdr_t), bleu_jepa_buffer(), h[k].size) == ESP_OK
            && esp_rom_crc32_le(0, bleu_jepa_buffer(), h[k].size) == h[k].crc
            && bleu_jepa_buffer_sane()) {
            if (h[k].seq > s_jp_seq) s_jp_seq = h[k].seq;
            bleu_jepa_loaded();
            ESP_LOGI("journal", "JEPA repris (sauvegarde %u)", (unsigned)h[k].seq);
            return;
        }
        ESP_LOGW("journal", "JEPA secteur %d invalide (seq %u, magic %08x)", k, (unsigned)h[k].seq, (unsigned)h[k].magic);
        h[k].magic = 0;
    }
}
static void jp_tick(void)
{
    static int64_t next = JP_EVERY_S * 1000000LL;
    int64_t t = esp_timer_get_time();
    if (t >= next && bleu_jepa_ask()) next = t + JP_EVERY_S * 1000000LL;
    if (!bleu_jepa_copy_ready()) return;
    if (!bleu_jepa_buffer_sane()) {
        bleu_jepa_written(false);
        ESP_LOGW("journal", "JEPA snapshot invalide, pas d'effacement");
        return;
    }
    jp_hdr_t h = {JP_MAGIC, s_jp_seq + 1, bleu_jepa_size(), esp_rom_crc32_le(0, bleu_jepa_buffer(), bleu_jepa_size())};
    size_t off = JP_OFF + (h.seq & 1) * J_SEC;
    bool ok = esp_partition_erase_range(s_part, off, J_SEC) == ESP_OK
        && esp_partition_write(s_part, off + sizeof h, bleu_jepa_buffer(), h.size) == ESP_OK
        && esp_partition_write(s_part, off, &h, sizeof h) == ESP_OK;   /* l'en-tête en dernier : coupure = ancien état */
    if (ok) s_jp_seq = h.seq;
    bleu_jepa_written(ok);
    ESP_LOGI("journal", "JEPA %s (%u)", ok ? "sauve" : "NON sauve", (unsigned)h.seq);
}

static void j_task(void *arg)
{
    if (s_part->size >= JP_OFF + 2 * J_SEC) jp_load();
    vTaskDelay(pdMS_TO_TICKS(3000));
    ESP_LOGI("journal", "=== démarrage, raison %d", (int)esp_reset_reason());
    for (;;) {
        if (s_on) j_flush();
        if (s_part->size >= JP_OFF + 2 * J_SEC) jp_tick();
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void journal_start(void)
{
    nvs_handle_t h;
    uint8_t v = 1;
    if (nvs_open("bleu", NVS_READONLY, &h) == ESP_OK) { nvs_get_u8(h, "log", &v); nvs_close(h); }
    s_on = v != 0;
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "files");
    if (!s_part || s_part->size < J_SIZE) { s_part = NULL; return; }
    j_find_end();
    s_ring = heap_caps_malloc(J_RING, MALLOC_CAP_SPIRAM);
    if (!s_ring) return;
    s_prev = esp_log_set_vprintf(j_vprintf);
    /* Pile interne : l'écriture flash coupe le cache. */
    xTaskCreatePinnedToCore(j_task, "journal", 3072, NULL, 1, NULL, 0);
}

static void j_save(uint8_t v)
{
    nvs_handle_t h;
    if (nvs_open("bleu", NVS_READWRITE, &h) == ESP_OK) { nvs_set_u8(h, "log", v); nvs_commit(h); nvs_close(h); }
}

static void j_dump(void)
{
    char buf[256];
    int cur = s_pos / J_SEC;
    for (int i = 1; i <= J_NSEC; i++) {   /* du plus ancien au plus récent */
        int sec = (cur + i) % J_NSEC;
        if (!j_sector_used(sec)) continue;
        for (size_t off = 4; off < J_SEC; off += sizeof buf) {
            if (esp_partition_read(s_part, (size_t)sec * J_SEC + off, buf, sizeof buf) != ESP_OK) break;
            size_t n = 0;
            while (n < sizeof buf && buf[n] != (char)0xFF) n++;
            fwrite(buf, 1, n, stdout);
            if (n < sizeof buf) break;
        }
        fflush(stdout);
        vTaskDelay(1);
    }
}

bool journal_console(const char *line)
{
    if (strncmp(line, "log.", 4)) return false;
    if (!strcmp(line, "log.status")) {
        int used = 0;
        for (int s = 0; s_part && s < J_NSEC; s++) used += j_sector_used(s);
        printf("@log on=%d part=%d secteurs_kb=%d of=%d pos=%u wrap=%d pending_b=%u lost=%u fail=%u written_kb=%u\n", s_on,
               s_part != NULL, used * 4, J_SIZE / 1024, (unsigned)s_pos, used >= J_NSEC - 1,
               (unsigned)((s_head - s_tail + J_RING) % J_RING), s_lost, s_fail, (unsigned)(s_written_b / 1024));
    } else if (!strcmp(line, "log.dump")) {
        if (!s_part) return true;
        j_flush();
        printf("@log dump begin\n");
        j_dump();
        printf("\n@log dump end\n");
    } else if (!strcmp(line, "log.clear")) {
        if (s_part) { esp_partition_erase_range(s_part, 0, J_SIZE); s_pos = 0; }
        s_lost = 0; s_fail = 0; s_written_b = 0;
        printf("@log cleared\n");
    } else if (!strcmp(line, "log.off")) { s_on = false; j_save(0); printf("@log off\n"); }
    else if (!strcmp(line, "log.on")) { s_on = true; j_save(1); printf("@log on\n"); }
    else return false;
    return true;
}
