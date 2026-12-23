#include "orbe_bpe.h"
#include "orbe_bpe_merges.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

/* Découpage identique à CHUNK_RE de lang-fr/bpe.py :
 *   " ?\w+" | " ?[^\w\s]+" | "\s"
 * \w est Unicode côté Python : lettres, chiffres, underscore. On classe les
 * points de code UTF-8 en trois familles : mot, espace, autre. */
enum { CLS_WORD = 0, CLS_SPACE = 1, CLS_OTHER = 2 };

static uint32_t decode_utf8(const unsigned char *s, size_t len, size_t i, size_t *n)
{
    unsigned c = s[i];
    if (c < 0x80) {
        *n = 1;
        return c;
    }
    size_t need;
    uint32_t cp;
    if ((c & 0xE0) == 0xC0) {
        need = 2;
        cp = c & 0x1Fu;
    } else if ((c & 0xF0) == 0xE0) {
        need = 3;
        cp = c & 0x0Fu;
    } else if ((c & 0xF8) == 0xF0) {
        need = 4;
        cp = c & 0x07u;
    } else {
        *n = 1;
        return 0xFFFD;
    }
    if (i + need > len) {
        *n = 1;
        return 0xFFFD;
    }
    for (size_t k = 1; k < need; k++) {
        if ((s[i + k] & 0xC0) != 0x80) {
            *n = 1;
            return 0xFFFD;
        }
        cp = (cp << 6) | (s[i + k] & 0x3Fu);
    }
    *n = need;
    return cp;
}

static int cp_class(uint32_t cp)
{
    if (cp == 0x20 || (cp >= 0x09 && cp <= 0x0D) || (cp >= 0x1C && cp <= 0x1F) ||
        cp == 0x85 || cp == 0xA0) {
        return CLS_SPACE;
    }
    if ((cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') ||
        (cp >= 'a' && cp <= 'z') || cp == '_') {
        return CLS_WORD;
    }
    if (cp < 0x80) {
        return CLS_OTHER;
    }
    /* Espaces Unicode courants. */
    if ((cp >= 0x2000 && cp <= 0x200A) || cp == 0x1680 || cp == 0x2028 ||
        cp == 0x2029 || cp == 0x202F || cp == 0x205F || cp == 0x3000) {
        return CLS_SPACE;
    }
    /* Ponctuation / symboles Unicode courants (guillemets, tirets, ...). */
    if ((cp >= 0x00A1 && cp <= 0x00BF && cp != 0xAA && cp != 0xB9) ||
        cp == 0x00D7 || cp == 0x00F7 ||
        (cp >= 0x2000 && cp <= 0x206F) ||
        (cp >= 0x20A0 && cp <= 0x20CF) ||
        (cp >= 0x2100 && cp <= 0x2BFF) ||
        cp == 0xFFFD) {
        return CLS_OTHER;
    }
    /* Lettres latines étendues et alphabets courants. */
    return CLS_WORD;
}

static size_t encode_chunk(const unsigned char *s, size_t len, int *out, size_t cap,
                           size_t *written)
{
    int *seq = (int *)malloc(len * sizeof(int));
    if (seq == NULL) {
        return SIZE_MAX;
    }
    for (size_t i = 0; i < len; i++) {
        seq[i] = s[i];
    }
    size_t n = len;
    for (size_t m = 0; m < ORBE_BPE_MERGE_COUNT; m++) {
        uint16_t a = ORBE_BPE_MERGE_A[m];
        uint16_t b = ORBE_BPE_MERGE_B[m];
        size_t w = 0;
        for (size_t i = 0; i < n;) {
            if (i + 1 < n && seq[i] == (int)a && seq[i + 1] == (int)b) {
                seq[w++] = 256 + (int)m;
                i += 2;
            } else {
                seq[w++] = seq[i];
                i++;
            }
        }
        n = w;
    }
    if (*written + n > cap) {
        free(seq);
        return SIZE_MAX;
    }
    for (size_t i = 0; i < n; i++) {
        out[*written + i] = seq[i];
    }
    *written += n;
    free(seq);
    return 0;
}

size_t orbe_encode(const char *text, size_t len, int *out_ids, size_t cap)
{
    if (text == NULL || (len > 0 && out_ids == NULL)) {
        return SIZE_MAX;
    }
    const unsigned char *s = (const unsigned char *)text;
    size_t pos = 0;
    size_t written = 0;
    while (pos < len) {
        size_t blen = 0;
        uint32_t cp = decode_utf8(s, len, pos, &blen);
        int cls = cp_class(cp);
        size_t start = pos;
        size_t end;
        if (cp == ' ') {
            size_t nextlen = 0;
            if (pos + blen < len) {
                uint32_t ncp = decode_utf8(s, len, pos + blen, &nextlen);
                int ncls = cp_class(ncp);
                if (ncls == CLS_WORD || ncls == CLS_OTHER) {
                    end = pos + blen + nextlen;
                    while (end < len) {
                        size_t l2 = 0;
                        uint32_t c2 = decode_utf8(s, len, end, &l2);
                        if (cp_class(c2) != ncls) {
                            break;
                        }
                        end += l2;
                    }
                } else {
                    end = pos + blen;
                }
            } else {
                end = pos + blen;
            }
        } else if (cls == CLS_SPACE) {
            end = pos + blen;
        } else {
            end = pos + blen;
            while (end < len) {
                size_t l2 = 0;
                uint32_t c2 = decode_utf8(s, len, end, &l2);
                if (cp_class(c2) != cls) {
                    break;
                }
                end += l2;
            }
        }
        if (encode_chunk(s + start, end - start, out_ids, cap, &written) != 0) {
            return SIZE_MAX;
        }
        pos = end;
    }
    return written;
}
