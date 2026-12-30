#include "minicbor.h"

#include <string.h>

#define MAJOR_UINT 0
#define MAJOR_NEGINT 1
#define MAJOR_BYTES 2
#define MAJOR_TEXT 3
#define MAJOR_ARRAY 4
#define MAJOR_MAP 5
#define MAJOR_TAG 6
#define MAJOR_SIMPLE 7

#define SIMPLE_FALSE 20
#define SIMPLE_TRUE 21
#define SIMPLE_NULL 22

typedef struct {
    uint8_t major;
    uint8_t info;
    uint64_t arg;
} head_t;

static bool read_head(const uint8_t **pp, const uint8_t *end, head_t *h)
{
    const uint8_t *p = *pp;

    if (p >= end) {
        return false;
    }
    uint8_t initial = *p++;
    h->major = initial >> 5;
    h->info = initial & 0x1f;

    if (h->info < 24) {
        h->arg = h->info;
    } else if (h->info <= 27) {
        size_t n = (size_t)1 << (h->info - 24);
        if ((size_t)(end - p) < n) {
            return false;
        }
        h->arg = 0;
        while (n--) {
            h->arg = (h->arg << 8) | *p++;
        }
    } else {
        return false; /* reserved or indefinite length */
    }
    *pp = p;
    return true;
}

static bool skip_item(const uint8_t **pp, const uint8_t *end, int depth)
{
    head_t h;

    if (depth > MINICBOR_MAX_DEPTH || !read_head(pp, end, &h)) {
        return false;
    }
    size_t left = (size_t)(end - *pp);

    switch (h.major) {
    case MAJOR_BYTES:
    case MAJOR_TEXT:
        if (h.arg > left) {
            return false;
        }
        *pp += h.arg;
        return true;
    case MAJOR_ARRAY:
    case MAJOR_MAP: {
        /* Every item takes at least one byte, so larger counts cannot be valid. */
        uint64_t items = h.major == MAJOR_MAP ? h.arg * 2 : h.arg;
        if (h.arg > left || items > left) {
            return false;
        }
        while (items--) {
            if (!skip_item(pp, end, depth + 1)) {
                return false;
            }
        }
        return true;
    }
    case MAJOR_TAG:
        return skip_item(pp, end, depth + 1);
    default:
        return true;
    }
}

void minicbor_reader_init(minicbor_reader_t *r, const uint8_t *buf, size_t len)
{
    r->p = buf;
    r->end = buf + len;
}

minicbor_type_t minicbor_peek(const minicbor_reader_t *r)
{
    const uint8_t *p = r->p;
    head_t h;

    if (!read_head(&p, r->end, &h)) {
        return MINICBOR_INVALID;
    }
    switch (h.major) {
    case MAJOR_UINT:
        return MINICBOR_UINT;
    case MAJOR_NEGINT:
        return MINICBOR_NEGINT;
    case MAJOR_BYTES:
        return MINICBOR_BYTES;
    case MAJOR_TEXT:
        return MINICBOR_TEXT;
    case MAJOR_ARRAY:
        return MINICBOR_ARRAY;
    case MAJOR_MAP:
        return MINICBOR_MAP;
    case MAJOR_TAG:
        return MINICBOR_TAG;
    default:
        if (h.info == SIMPLE_FALSE || h.info == SIMPLE_TRUE) {
            return MINICBOR_BOOL;
        }
        return h.info == SIMPLE_NULL ? MINICBOR_NULL : MINICBOR_OTHER;
    }
}

bool minicbor_get_uint(minicbor_reader_t *r, uint64_t *value)
{
    const uint8_t *p = r->p;
    head_t h;

    if (!read_head(&p, r->end, &h) || h.major != MAJOR_UINT) {
        return false;
    }
    *value = h.arg;
    r->p = p;
    return true;
}

bool minicbor_get_int(minicbor_reader_t *r, int64_t *value)
{
    const uint8_t *p = r->p;
    head_t h;

    if (!read_head(&p, r->end, &h) || h.arg > (uint64_t)INT64_MAX) {
        return false;
    }
    if (h.major == MAJOR_UINT) {
        *value = (int64_t)h.arg;
    } else if (h.major == MAJOR_NEGINT) {
        *value = -1 - (int64_t)h.arg;
    } else {
        return false;
    }
    r->p = p;
    return true;
}

static bool get_string(minicbor_reader_t *r, uint8_t major, const uint8_t **data, size_t *len)
{
    const uint8_t *p = r->p;
    head_t h;

    if (!read_head(&p, r->end, &h) || h.major != major || h.arg > (size_t)(r->end - p)) {
        return false;
    }
    *data = p;
    *len = (size_t)h.arg;
    r->p = p + h.arg;
    return true;
}

bool minicbor_get_bytes(minicbor_reader_t *r, const uint8_t **data, size_t *len)
{
    return get_string(r, MAJOR_BYTES, data, len);
}

bool minicbor_get_text(minicbor_reader_t *r, const char **text, size_t *len)
{
    return get_string(r, MAJOR_TEXT, (const uint8_t **)text, len);
}

static bool get_container(minicbor_reader_t *r, uint8_t major, size_t *count)
{
    const uint8_t *p = r->p;
    head_t h;

    /* Every item takes at least one byte, so larger counts cannot be valid. */
    if (!read_head(&p, r->end, &h) || h.major != major || h.arg > (size_t)(r->end - p)) {
        return false;
    }
    *count = (size_t)h.arg;
    r->p = p;
    return true;
}

bool minicbor_get_array(minicbor_reader_t *r, size_t *count)
{
    return get_container(r, MAJOR_ARRAY, count);
}

bool minicbor_get_map(minicbor_reader_t *r, size_t *count)
{
    return get_container(r, MAJOR_MAP, count);
}

bool minicbor_get_bool(minicbor_reader_t *r, bool *value)
{
    const uint8_t *p = r->p;
    head_t h;

    if (!read_head(&p, r->end, &h) || h.major != MAJOR_SIMPLE ||
            (h.info != SIMPLE_FALSE && h.info != SIMPLE_TRUE)) {
        return false;
    }
    *value = h.info == SIMPLE_TRUE;
    r->p = p;
    return true;
}

bool minicbor_get_null(minicbor_reader_t *r)
{
    const uint8_t *p = r->p;
    head_t h;

    if (!read_head(&p, r->end, &h) || h.major != MAJOR_SIMPLE || h.info != SIMPLE_NULL) {
        return false;
    }
    r->p = p;
    return true;
}

bool minicbor_skip(minicbor_reader_t *r)
{
    const uint8_t *p = r->p;

    if (!skip_item(&p, r->end, 0)) {
        return false;
    }
    r->p = p;
    return true;
}

bool minicbor_text_equals(const char *text, size_t len, const char *str)
{
    return strlen(str) == len && (len == 0 || memcmp(text, str, len) == 0);
}

void minicbor_writer_init(minicbor_writer_t *w, uint8_t *buf, size_t cap)
{
    w->buf = buf;
    w->cap = cap;
    w->len = 0;
    w->overflow = false;
}

static void put_raw(minicbor_writer_t *w, const uint8_t *data, size_t len)
{
    if (w->overflow || len > w->cap - w->len) {
        w->overflow = true;
        return;
    }
    if (len) {
        memcpy(w->buf + w->len, data, len);
        w->len += len;
    }
}

static void put_head(minicbor_writer_t *w, uint8_t major, uint64_t arg)
{
    uint8_t head[9];
    size_t n;

    if (arg < 24) {
        head[0] = (uint8_t)arg;
        n = 0;
    } else if (arg <= UINT8_MAX) {
        head[0] = 24;
        n = 1;
    } else if (arg <= UINT16_MAX) {
        head[0] = 25;
        n = 2;
    } else if (arg <= UINT32_MAX) {
        head[0] = 26;
        n = 4;
    } else {
        head[0] = 27;
        n = 8;
    }
    head[0] |= major << 5;
    for (size_t i = 0; i < n; i++) {
        head[1 + i] = (uint8_t)(arg >> (8 * (n - 1 - i)));
    }
    put_raw(w, head, 1 + n);
}

void minicbor_put_uint(minicbor_writer_t *w, uint64_t value)
{
    put_head(w, MAJOR_UINT, value);
}

void minicbor_put_int(minicbor_writer_t *w, int64_t value)
{
    if (value >= 0) {
        put_head(w, MAJOR_UINT, (uint64_t)value);
    } else {
        put_head(w, MAJOR_NEGINT, ~(uint64_t)value);
    }
}

void minicbor_put_bytes(minicbor_writer_t *w, const uint8_t *data, size_t len)
{
    put_head(w, MAJOR_BYTES, len);
    put_raw(w, data, len);
}

void minicbor_put_text_len(minicbor_writer_t *w, const char *text, size_t len)
{
    put_head(w, MAJOR_TEXT, len);
    put_raw(w, (const uint8_t *)text, len);
}

void minicbor_put_text(minicbor_writer_t *w, const char *str)
{
    minicbor_put_text_len(w, str, strlen(str));
}

void minicbor_put_array(minicbor_writer_t *w, size_t count)
{
    put_head(w, MAJOR_ARRAY, count);
}

void minicbor_put_map(minicbor_writer_t *w, size_t count)
{
    put_head(w, MAJOR_MAP, count);
}

void minicbor_put_bool(minicbor_writer_t *w, bool value)
{
    put_head(w, MAJOR_SIMPLE, value ? SIMPLE_TRUE : SIMPLE_FALSE);
}

void minicbor_put_null(minicbor_writer_t *w)
{
    put_head(w, MAJOR_SIMPLE, SIMPLE_NULL);
}

bool minicbor_writer_ok(const minicbor_writer_t *w)
{
    return !w->overflow;
}
