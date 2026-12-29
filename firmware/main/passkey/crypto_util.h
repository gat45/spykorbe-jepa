#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SHA256_LEN 32

bool crypto_sha256(const uint8_t *data, size_t len, uint8_t out[SHA256_LEN]);

/* HMAC-SHA256(key, a || b). b may be NULL when b_len is 0. */
bool crypto_hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *a, size_t a_len,
                        const uint8_t *b, size_t b_len, uint8_t out[SHA256_LEN]);

bool crypto_random(uint8_t *buf, size_t len);

/* Constant-time comparison. */
bool crypto_equal(const uint8_t *a, const uint8_t *b, size_t len);

void crypto_wipe(void *buf, size_t len);
