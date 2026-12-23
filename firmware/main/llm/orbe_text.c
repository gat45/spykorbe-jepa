#include "orbe_text.h"
#include "orbe_tokens.h"
#include <stdbool.h>
#include <stdint.h>

size_t orbe_detokenize(const int *ids, int n, char *out, size_t cap)
{
    if (out == NULL || cap == 0) {
        return SIZE_MAX;
    }
    out[0] = '\0';
    if (n < 0 || (n > 0 && ids == NULL)) {
        return SIZE_MAX;
    }
    size_t w = 0;
    bool bad = false;
    for (int i = 0; i < n; i++) {
        int id = ids[i];
        if (id < 0 || id >= ORBE_TOKEN_COUNT) {
            bad = true;
            continue;
        }
        size_t off = ORBE_TOKEN_OFF[id];
        size_t len = (size_t)ORBE_TOKEN_OFF[id + 1] - off;
        if (len >= cap - w) {
            out[0] = '\0';
            return SIZE_MAX;
        }
        for (size_t j = 0; j < len; j++) {
            char c = ORBE_TOKEN_DATA[off + j];
            if (c != '\0') {
                out[w++] = c;
            }
        }
    }
    out[w] = '\0';
    return bad ? SIZE_MAX : w;
}
