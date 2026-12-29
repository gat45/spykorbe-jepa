#include "crypto_util.h"

#include "psa/crypto.h"

bool crypto_sha256(const uint8_t *data, size_t len, uint8_t out[SHA256_LEN])
{
    size_t n;

    return psa_hash_compute(PSA_ALG_SHA_256, data, len, out, SHA256_LEN, &n) == PSA_SUCCESS;
}

bool crypto_hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *a, size_t a_len,
                        const uint8_t *b, size_t b_len, uint8_t out[SHA256_LEN])
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
    psa_key_id_t id;
    size_t n;

    psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&attr, key_len * 8);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attr, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    if (psa_import_key(&attr, key, key_len, &id) != PSA_SUCCESS) {
        return false;
    }

    bool ok = psa_mac_sign_setup(&op, id, PSA_ALG_HMAC(PSA_ALG_SHA_256)) == PSA_SUCCESS &&
              (a_len == 0 || psa_mac_update(&op, a, a_len) == PSA_SUCCESS) &&
              (b_len == 0 || psa_mac_update(&op, b, b_len) == PSA_SUCCESS) &&
              psa_mac_sign_finish(&op, out, SHA256_LEN, &n) == PSA_SUCCESS && n == SHA256_LEN;
    if (!ok) {
        psa_mac_abort(&op);
        crypto_wipe(out, SHA256_LEN);
    }
    psa_destroy_key(id);
    return ok;
}

bool crypto_random(uint8_t *buf, size_t len)
{
    return psa_generate_random(buf, len) == PSA_SUCCESS;
}

bool crypto_equal(const uint8_t *a, const uint8_t *b, size_t len)
{
    uint8_t diff = 0;

    for (size_t i = 0; i < len; i++) {
        diff |= a[i] ^ b[i];
    }
    return diff == 0;
}

void crypto_wipe(void *buf, size_t len)
{
    volatile uint8_t *p = buf;

    while (len--) {
        *p++ = 0;
    }
}
