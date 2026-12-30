/* Minimal CBOR (RFC 8949) reader and writer for definite-length items. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MINICBOR_MAX_DEPTH 8

typedef enum {
    MINICBOR_UINT,
    MINICBOR_NEGINT,
    MINICBOR_BYTES,
    MINICBOR_TEXT,
    MINICBOR_ARRAY,
    MINICBOR_MAP,
    MINICBOR_TAG,
    MINICBOR_BOOL,
    MINICBOR_NULL,
    MINICBOR_OTHER,   /* undefined, other simple values, floats */
    MINICBOR_INVALID, /* end of input, truncated or malformed item */
} minicbor_type_t;

typedef struct {
    const uint8_t *p;
    const uint8_t *end;
} minicbor_reader_t;

void minicbor_reader_init(minicbor_reader_t *r, const uint8_t *buf, size_t len);

minicbor_type_t minicbor_peek(const minicbor_reader_t *r);

/* Getters return false and consume nothing unless the next item has the requested type and is well formed. */
bool minicbor_get_uint(minicbor_reader_t *r, uint64_t *value);
/* Accepts unsigned and negative integers that fit in int64_t. */
bool minicbor_get_int(minicbor_reader_t *r, int64_t *value);
bool minicbor_get_bytes(minicbor_reader_t *r, const uint8_t **data, size_t *len);
/* The text is not NUL-terminated and is not validated as UTF-8. */
bool minicbor_get_text(minicbor_reader_t *r, const char **text, size_t *len);
/* Consume an array or map header; the caller then reads count items or count pairs. */
bool minicbor_get_array(minicbor_reader_t *r, size_t *count);
bool minicbor_get_map(minicbor_reader_t *r, size_t *count);
bool minicbor_get_bool(minicbor_reader_t *r, bool *value);
bool minicbor_get_null(minicbor_reader_t *r);

bool minicbor_skip(minicbor_reader_t *r);

bool minicbor_text_equals(const char *text, size_t len, const char *str);

typedef struct {
    uint8_t *buf;
    size_t cap;
    size_t len;
    bool overflow;
} minicbor_writer_t;

void minicbor_writer_init(minicbor_writer_t *w, uint8_t *buf, size_t cap);

/* Writers never write past the buffer. After an overflow all further output is discarded. */
void minicbor_put_uint(minicbor_writer_t *w, uint64_t value);
void minicbor_put_int(minicbor_writer_t *w, int64_t value);
void minicbor_put_bytes(minicbor_writer_t *w, const uint8_t *data, size_t len);
void minicbor_put_text(minicbor_writer_t *w, const char *str);
void minicbor_put_text_len(minicbor_writer_t *w, const char *text, size_t len);
/* Write an array or map header; the caller then writes count items or count pairs. */
void minicbor_put_array(minicbor_writer_t *w, size_t count);
void minicbor_put_map(minicbor_writer_t *w, size_t count);
void minicbor_put_bool(minicbor_writer_t *w, bool value);
void minicbor_put_null(minicbor_writer_t *w);

bool minicbor_writer_ok(const minicbor_writer_t *w);

#ifdef __cplusplus
}
#endif
