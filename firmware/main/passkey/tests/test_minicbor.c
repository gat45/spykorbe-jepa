#include <stdio.h>
#include <string.h>

#include "minicbor.h"

static int s_failures;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            s_failures++;                                              \
        }                                                              \
    } while (0)

static void check_encoding(const minicbor_writer_t *w, const uint8_t *want, size_t want_len)
{
    CHECK(minicbor_writer_ok(w));
    CHECK(w->len == want_len);
    CHECK(w->len == want_len && memcmp(w->buf, want, want_len) == 0);
}

/* Encodings from RFC 8949 appendix A. */
static void test_writer_vectors(void)
{
    uint8_t buf[64];
    minicbor_writer_t w;

#define VECTOR(call, ...)                                   \
    do {                                                    \
        const uint8_t want[] = {__VA_ARGS__};               \
        minicbor_writer_init(&w, buf, sizeof(buf));         \
        call;                                               \
        check_encoding(&w, want, sizeof(want));             \
    } while (0)

    VECTOR(minicbor_put_uint(&w, 0), 0x00);
    VECTOR(minicbor_put_uint(&w, 23), 0x17);
    VECTOR(minicbor_put_uint(&w, 24), 0x18, 0x18);
    VECTOR(minicbor_put_uint(&w, 1000), 0x19, 0x03, 0xe8);
    VECTOR(minicbor_put_uint(&w, 1000000), 0x1a, 0x00, 0x0f, 0x42, 0x40);
    VECTOR(minicbor_put_uint(&w, 1000000000000ull), 0x1b, 0x00, 0x00, 0x00, 0xe8, 0xd4, 0xa5, 0x10, 0x00);
    VECTOR(minicbor_put_uint(&w, UINT64_MAX), 0x1b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff);
    VECTOR(minicbor_put_int(&w, -1), 0x20);
    VECTOR(minicbor_put_int(&w, -7), 0x26);
    VECTOR(minicbor_put_int(&w, -100), 0x38, 0x63);
    VECTOR(minicbor_put_int(&w, -1000), 0x39, 0x03, 0xe7);
    VECTOR(minicbor_put_int(&w, INT64_MIN), 0x3b, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff);
    VECTOR(minicbor_put_bytes(&w, (const uint8_t *)"\x01\x02\x03\x04", 4), 0x44, 0x01, 0x02, 0x03, 0x04);
    VECTOR(minicbor_put_bytes(&w, NULL, 0), 0x40);
    VECTOR(minicbor_put_text(&w, "IETF"), 0x64, 0x49, 0x45, 0x54, 0x46);
    VECTOR(minicbor_put_text(&w, ""), 0x60);
    VECTOR(minicbor_put_bool(&w, false), 0xf4);
    VECTOR(minicbor_put_bool(&w, true), 0xf5);
    VECTOR(minicbor_put_null(&w), 0xf6);
    VECTOR({ minicbor_put_array(&w, 3); minicbor_put_uint(&w, 1); minicbor_put_uint(&w, 2); minicbor_put_uint(&w, 3); },
           0x83, 0x01, 0x02, 0x03);
    VECTOR({ minicbor_put_map(&w, 2); minicbor_put_text(&w, "a"); minicbor_put_uint(&w, 1);
             minicbor_put_text(&w, "b"); minicbor_put_array(&w, 2); minicbor_put_uint(&w, 2); minicbor_put_uint(&w, 3); },
           0xa2, 0x61, 0x61, 0x01, 0x61, 0x62, 0x82, 0x02, 0x03);
#undef VECTOR
}

static void test_writer_overflow(void)
{
    uint8_t buf[4] = {0xaa, 0xaa, 0xaa, 0xaa};
    minicbor_writer_t w;

    minicbor_writer_init(&w, buf, 3);
    minicbor_put_uint(&w, 1);
    CHECK(minicbor_writer_ok(&w));
    minicbor_put_text(&w, "abc"); /* needs 4 bytes, 2 left */
    CHECK(!minicbor_writer_ok(&w));
    minicbor_put_uint(&w, 2); /* would fit, but the writer stays failed */
    CHECK(!minicbor_writer_ok(&w));
    /* The head of the failed item may have been written, but never past the buffer. */
    CHECK(w.len <= 3);
    CHECK(buf[3] == 0xaa);
}

static void test_reader_roundtrip(void)
{
    uint8_t buf[128];
    minicbor_writer_t w;
    minicbor_reader_t r;

    minicbor_writer_init(&w, buf, sizeof(buf));
    minicbor_put_map(&w, 4);
    minicbor_put_uint(&w, 1);
    minicbor_put_bytes(&w, (const uint8_t *)"\xde\xad", 2);
    minicbor_put_uint(&w, 2);
    minicbor_put_map(&w, 1);
    minicbor_put_text(&w, "id");
    minicbor_put_text(&w, "example.com");
    minicbor_put_uint(&w, 3);
    minicbor_put_array(&w, 2);
    minicbor_put_int(&w, -7);
    minicbor_put_bool(&w, true);
    minicbor_put_uint(&w, 4);
    minicbor_put_null(&w);
    CHECK(minicbor_writer_ok(&w));

    minicbor_reader_init(&r, buf, w.len);
    size_t n;
    uint64_t u;
    int64_t i;
    bool b;
    const uint8_t *bytes;
    const char *text;
    size_t len;

    CHECK(minicbor_peek(&r) == MINICBOR_MAP);
    CHECK(!minicbor_get_array(&r, &n)); /* wrong type consumes nothing */
    CHECK(minicbor_get_map(&r, &n) && n == 4);

    CHECK(minicbor_get_uint(&r, &u) && u == 1);
    CHECK(minicbor_peek(&r) == MINICBOR_BYTES);
    CHECK(minicbor_get_bytes(&r, &bytes, &len) && len == 2 && bytes[0] == 0xde && bytes[1] == 0xad);

    CHECK(minicbor_get_uint(&r, &u) && u == 2);
    CHECK(minicbor_get_map(&r, &n) && n == 1);
    CHECK(minicbor_get_text(&r, &text, &len) && minicbor_text_equals(text, len, "id"));
    CHECK(minicbor_get_text(&r, &text, &len) && minicbor_text_equals(text, len, "example.com"));
    CHECK(!minicbor_text_equals(text, len, "example.co"));
    CHECK(!minicbor_text_equals(text, len, "example.com."));

    CHECK(minicbor_get_uint(&r, &u) && u == 3);
    CHECK(minicbor_get_array(&r, &n) && n == 2);
    CHECK(minicbor_peek(&r) == MINICBOR_NEGINT);
    CHECK(!minicbor_get_uint(&r, &u));
    CHECK(minicbor_get_int(&r, &i) && i == -7);
    CHECK(minicbor_peek(&r) == MINICBOR_BOOL);
    CHECK(minicbor_get_bool(&r, &b) && b);

    CHECK(minicbor_get_uint(&r, &u) && u == 4);
    CHECK(minicbor_peek(&r) == MINICBOR_NULL);
    CHECK(minicbor_get_null(&r));

    CHECK(minicbor_peek(&r) == MINICBOR_INVALID);
    CHECK(r.p == r.end);

    minicbor_reader_init(&r, buf, w.len);
    CHECK(minicbor_skip(&r) && r.p == r.end);

    for (size_t cut = 0; cut < w.len; cut++) {
        minicbor_reader_init(&r, buf, cut);
        CHECK(!minicbor_skip(&r));
        CHECK(r.p == buf);
    }
}

static void test_reader_int_limits(void)
{
    const uint8_t max_uint[] = {0x1b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const uint8_t min_int[] = {0x3b, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const uint8_t below_min[] = {0x3b, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    minicbor_reader_t r;
    uint64_t u;
    int64_t i;

    minicbor_reader_init(&r, max_uint, sizeof(max_uint));
    CHECK(!minicbor_get_int(&r, &i)); /* does not fit in int64_t */
    CHECK(minicbor_get_uint(&r, &u) && u == UINT64_MAX);

    minicbor_reader_init(&r, min_int, sizeof(min_int));
    CHECK(minicbor_get_int(&r, &i) && i == INT64_MIN);

    minicbor_reader_init(&r, below_min, sizeof(below_min));
    CHECK(!minicbor_get_int(&r, &i));
}

static void test_reader_malformed(void)
{
    const uint8_t indefinite_array[] = {0x9f, 0x01, 0xff};
    const uint8_t reserved_info[] = {0x1c};
    const uint8_t long_bytes[] = {0x45, 0x01, 0x02}; /* claims 5 bytes, has 2 */
    const uint8_t huge_array[] = {0x9b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const uint8_t huge_map[] = {0xbb, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01};
    const uint8_t tagged[] = {0xc1, 0x1a, 0x51, 0x4b, 0x67, 0xb0}; /* 1(1363896240) */
    const uint8_t floating[] = {0xfb, 0x3f, 0xf1, 0x99, 0x99, 0x99, 0x99, 0x99, 0x9a}; /* 1.1 */
    uint8_t deep[MINICBOR_MAX_DEPTH + 3];
    minicbor_reader_t r;
    const uint8_t *bytes;
    size_t n;

    minicbor_reader_init(&r, indefinite_array, sizeof(indefinite_array));
    CHECK(minicbor_peek(&r) == MINICBOR_INVALID);
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, reserved_info, sizeof(reserved_info));
    CHECK(minicbor_peek(&r) == MINICBOR_INVALID);

    minicbor_reader_init(&r, long_bytes, sizeof(long_bytes));
    CHECK(!minicbor_get_bytes(&r, &bytes, &n));
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, huge_array, sizeof(huge_array));
    CHECK(!minicbor_get_array(&r, &n));
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, huge_map, sizeof(huge_map));
    CHECK(!minicbor_get_map(&r, &n));
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, tagged, sizeof(tagged));
    CHECK(minicbor_peek(&r) == MINICBOR_TAG);
    CHECK(minicbor_skip(&r) && r.p == r.end);

    minicbor_reader_init(&r, floating, sizeof(floating));
    CHECK(minicbor_peek(&r) == MINICBOR_OTHER);
    CHECK(minicbor_skip(&r) && r.p == r.end);

    /* Nesting one level past the limit is rejected; at the limit it is accepted. */
    memset(deep, 0x81, sizeof(deep));
    deep[MINICBOR_MAX_DEPTH + 1] = 0x00;
    minicbor_reader_init(&r, deep, MINICBOR_MAX_DEPTH + 2);
    CHECK(!minicbor_skip(&r));
    deep[MINICBOR_MAX_DEPTH] = 0x00;
    minicbor_reader_init(&r, deep, MINICBOR_MAX_DEPTH + 1);
    CHECK(minicbor_skip(&r) && r.p == r.end);
}

static void test_reader_wrong_type(void)
{
    const uint8_t text[] = {0x61, 'a'};
    const uint8_t simple[] = {0xf7}; /* undefined */
    const uint8_t uint1[] = {0x01};
    minicbor_reader_t r;
    uint64_t u;
    int64_t i;
    bool b = false;
    size_t n;
    const uint8_t *bytes;
    const char *str;

    minicbor_reader_init(&r, text, sizeof(text));
    CHECK(!minicbor_get_uint(&r, &u));
    CHECK(!minicbor_get_int(&r, &i));
    CHECK(!minicbor_get_bytes(&r, &bytes, &n));
    CHECK(!minicbor_get_array(&r, &n));
    CHECK(!minicbor_get_map(&r, &n));
    CHECK(!minicbor_get_bool(&r, &b));
    CHECK(!minicbor_get_null(&r));
    CHECK(r.p == text);
    CHECK(minicbor_get_text(&r, &str, &n) && n == 1 && str[0] == 'a');

    minicbor_reader_init(&r, simple, sizeof(simple));
    CHECK(minicbor_peek(&r) == MINICBOR_OTHER);
    CHECK(!minicbor_get_bool(&r, &b));
    CHECK(!minicbor_get_null(&r));
    CHECK(r.p == simple);

    minicbor_reader_init(&r, uint1, sizeof(uint1));
    CHECK(!minicbor_get_text(&r, &str, &n));
    CHECK(r.p == uint1);
}

static void test_reader_empty_and_truncated(void)
{
    const uint8_t trunc_head[] = {0x19, 0x03}; /* 16-bit argument, one byte present */
    const uint8_t array_short[] = {0x82, 0x01}; /* claims two items, has one */
    const uint8_t map_short[] = {0xa1, 0x01}; /* claims one pair, has one item */
    const uint8_t tag_only[] = {0xc1};
    const uint8_t empty_array[] = {0x80};
    const uint8_t empty_text[] = {0x60};
    minicbor_reader_t r;
    uint64_t u;
    size_t n;
    const char *str;
    bool b;

    minicbor_reader_init(&r, NULL, 0);
    CHECK(minicbor_peek(&r) == MINICBOR_INVALID);
    CHECK(!minicbor_get_uint(&r, &u));
    CHECK(!minicbor_get_bool(&r, &b));
    CHECK(!minicbor_get_null(&r));
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, trunc_head, sizeof(trunc_head));
    CHECK(minicbor_peek(&r) == MINICBOR_INVALID);
    CHECK(!minicbor_get_uint(&r, &u));
    CHECK(!minicbor_skip(&r));
    CHECK(r.p == trunc_head);

    minicbor_reader_init(&r, array_short, sizeof(array_short));
    CHECK(!minicbor_get_array(&r, &n)); /* more items than bytes left */
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, map_short, sizeof(map_short));
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, tag_only, sizeof(tag_only));
    CHECK(minicbor_peek(&r) == MINICBOR_TAG);
    CHECK(!minicbor_skip(&r));

    minicbor_reader_init(&r, empty_array, sizeof(empty_array));
    CHECK(minicbor_get_array(&r, &n) && n == 0 && r.p == r.end);
    minicbor_reader_init(&r, empty_text, sizeof(empty_text));
    CHECK(minicbor_get_text(&r, &str, &n) && n == 0 && r.p == r.end);
}

static void test_reader_skip_each_type(void)
{
    const uint8_t items[] = {
        0x18, 0x64,                   /* 100 */
        0x20,                         /* -1 */
        0x42, 0x01, 0x02,             /* h'0102' */
        0x62, 'h', 'i',               /* "hi" */
        0x82, 0x01, 0x02,             /* [1, 2] */
        0xa1, 0x01, 0x02,             /* {1: 2} */
        0xc0, 0x61, 'x',              /* 0("x") */
        0xf5, 0xf6, 0xf7,             /* true, null, undefined */
        0xf9, 0x3c, 0x00,             /* 1.0 as half float */
        0xfa, 0x3f, 0x80, 0x00, 0x00, /* 1.0 as single float */
        0xf8, 0x20,                   /* simple(32) */
    };
    minicbor_reader_t r;
    size_t count = 0;

    minicbor_reader_init(&r, items, sizeof(items));
    while (r.p < r.end && minicbor_skip(&r)) {
        count++;
    }
    CHECK(count == 13);
    CHECK(r.p == r.end);
}

static void test_container_depth(void)
{
    uint8_t buf[MINICBOR_MAX_DEPTH + 3];
    minicbor_reader_t r;

    /* Tags count towards the depth limit. */
    memset(buf, 0xc1, sizeof(buf));
    buf[MINICBOR_MAX_DEPTH + 1] = 0x00;
    minicbor_reader_init(&r, buf, MINICBOR_MAX_DEPTH + 2);
    CHECK(!minicbor_skip(&r));
    buf[MINICBOR_MAX_DEPTH] = 0x00;
    minicbor_reader_init(&r, buf, MINICBOR_MAX_DEPTH + 1);
    CHECK(minicbor_skip(&r) && r.p == r.end);

    /* Map keys and values nest too. */
    uint8_t maps[2 * (MINICBOR_MAX_DEPTH + 1) + 1];
    size_t n = 0;
    for (int d = 0; d < MINICBOR_MAX_DEPTH + 1; d++) {
        maps[n++] = 0xa1;
        maps[n++] = 0x00;
    }
    maps[n++] = 0x00;
    minicbor_reader_init(&r, maps, n);
    CHECK(!minicbor_skip(&r));
    minicbor_reader_init(&r, maps + 2, n - 2);
    CHECK(minicbor_skip(&r) && r.p == r.end);
}

static void test_writer_edges(void)
{
    uint8_t buf[16];
    uint8_t guard[3] = {0xaa, 0xaa, 0xaa};
    minicbor_writer_t w;

    /* Exact fit succeeds. */
    minicbor_writer_init(&w, buf, 3);
    minicbor_put_text_len(&w, "ab", 2);
    CHECK(minicbor_writer_ok(&w) && w.len == 3);
    minicbor_put_null(&w);
    CHECK(!minicbor_writer_ok(&w) && w.len == 3);

    /* Zero capacity accepts nothing, with and without a buffer. */
    minicbor_writer_init(&w, NULL, 0);
    minicbor_put_bool(&w, true);
    CHECK(!minicbor_writer_ok(&w) && w.len == 0);
    minicbor_writer_init(&w, guard, 0);
    minicbor_put_array(&w, 0);
    CHECK(!minicbor_writer_ok(&w) && guard[0] == 0xaa);

    /* Every writer reports overflow when only one byte is left for a longer item. */
    minicbor_writer_init(&w, buf, 1);
    minicbor_put_uint(&w, 500);
    CHECK(!minicbor_writer_ok(&w));
    minicbor_writer_init(&w, buf, 1);
    minicbor_put_int(&w, -500);
    CHECK(!minicbor_writer_ok(&w));
    minicbor_writer_init(&w, buf, 1);
    minicbor_put_bytes(&w, (const uint8_t *)"\x01", 1);
    CHECK(!minicbor_writer_ok(&w));
    minicbor_writer_init(&w, buf, 1);
    minicbor_put_array(&w, 24);
    CHECK(!minicbor_writer_ok(&w));
    minicbor_writer_init(&w, buf, 1);
    minicbor_put_map(&w, 24);
    CHECK(!minicbor_writer_ok(&w));
    CHECK(w.len == 0);

    /* put_text_len writes embedded NUL bytes. */
    minicbor_writer_init(&w, buf, sizeof(buf));
    minicbor_put_text_len(&w, "a\0b", 3);
    CHECK(minicbor_writer_ok(&w) && w.len == 4 && buf[0] == 0x63 && buf[2] == 0x00 && buf[3] == 'b');

    /* Header length boundaries for strings and containers. */
    uint8_t big[300];
    uint8_t out[310];
    memset(big, 'x', sizeof(big));
    minicbor_writer_init(&w, out, sizeof(out));
    minicbor_put_bytes(&w, big, 255);
    CHECK(minicbor_writer_ok(&w) && w.len == 257 && out[0] == 0x58 && out[1] == 0xff);
    minicbor_writer_init(&w, out, sizeof(out));
    minicbor_put_bytes(&w, big, 256);
    CHECK(minicbor_writer_ok(&w) && w.len == 259 && out[0] == 0x59 && out[1] == 0x01 && out[2] == 0x00);
    minicbor_writer_init(&w, out, sizeof(out));
    minicbor_put_array(&w, 24);
    minicbor_put_map(&w, 65536);
    CHECK(minicbor_writer_ok(&w) && w.len == 7 && out[0] == 0x98 && out[1] == 0x18 && out[2] == 0xba);
}

static void test_roundtrip_values(void)
{
    const uint64_t uints[] = {0, 23, 24, 255, 256, 65535, 65536, UINT32_MAX, (uint64_t)UINT32_MAX + 1, UINT64_MAX};
    const int64_t ints[] = {0, -1, -24, -25, -256, -257, -65536, -65537, INT64_MIN, INT64_MAX, -4294967296ll};
    uint8_t buf[16];
    minicbor_writer_t w;
    minicbor_reader_t r;

    for (size_t k = 0; k < sizeof(uints) / sizeof(uints[0]); k++) {
        uint64_t u = 0;
        minicbor_writer_init(&w, buf, sizeof(buf));
        minicbor_put_uint(&w, uints[k]);
        minicbor_reader_init(&r, buf, w.len);
        CHECK(minicbor_get_uint(&r, &u) && u == uints[k] && r.p == r.end);
    }
    for (size_t k = 0; k < sizeof(ints) / sizeof(ints[0]); k++) {
        int64_t i = 0;
        minicbor_writer_init(&w, buf, sizeof(buf));
        minicbor_put_int(&w, ints[k]);
        minicbor_reader_init(&r, buf, w.len);
        CHECK(minicbor_get_int(&r, &i) && i == ints[k] && r.p == r.end);
    }
}

static void test_text_equals(void)
{
    CHECK(minicbor_text_equals("abc", 3, "abc"));
    CHECK(minicbor_text_equals("abc", 0, ""));
    CHECK(minicbor_text_equals(NULL, 0, ""));
    CHECK(!minicbor_text_equals(NULL, 0, "a"));
    CHECK(!minicbor_text_equals("abc", 2, "abc"));
    CHECK(!minicbor_text_equals("abc", 3, "abd"));
    CHECK(!minicbor_text_equals("a\0b", 3, "a"));
}

int main(void)
{
    test_writer_vectors();
    test_writer_overflow();
    test_reader_roundtrip();
    test_reader_int_limits();
    test_reader_malformed();
    test_reader_wrong_type();
    test_reader_empty_and_truncated();
    test_reader_skip_each_type();
    test_container_depth();
    test_writer_edges();
    test_roundtrip_values();
    test_text_equals();

    if (s_failures) {
        printf("%d check(s) failed\n", s_failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
