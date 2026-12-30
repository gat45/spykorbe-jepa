#include "client_pin.h"

#include <string.h>

#include "esp_timer.h"
#include "nvs.h"
#include "secure_store.h"
#include "psa/crypto.h"

#include "crypto_util.h"
#include "ctap2_common.h"

#define NVS_NAMESPACE "fido" /* shared with the credential store, so its reset clears the PIN */
#define KEY_PIN_HASH "pin_hash"
#define KEY_PIN_RETRIES "pin_retries"

#define SUB_GET_RETRIES 1
#define SUB_GET_KEY_AGREEMENT 2
#define SUB_SET_PIN 3
#define SUB_CHANGE_PIN 4
#define SUB_GET_PIN_TOKEN 5
#define SUB_GET_TOKEN_WITH_PERMISSIONS 9

#define COSE_ALG_ECDH_ES_HKDF_256 (-25)
#define PROTOCOL_COUNT 2
#define KEY_LEN 32
#define IV_LEN 16
#define PIN_HASH_LEN 16
#define PIN_TOKEN_LEN 32
#define PIN_BLOCK_LEN 64
#define PIN_MAX_BYTES 63
#define PIN_RETRIES_MAX 8
#define MISMATCH_LIMIT 3 /* consecutive wrong PINs before a power cycle is required */
#define SUPPORTED_PERMISSIONS (PIN_PERM_MAKE_CREDENTIAL | PIN_PERM_GET_ASSERTION | PIN_PERM_CRED_MGMT)
#define DEFINED_PERMISSIONS 0x3F
/* A new token must be used within this time, and expires after the maximum whatever happens. */
#define TOKEN_INITIAL_USE_US (30LL * 1000 * 1000)
#define TOKEN_MAX_AGE_US (600LL * 1000 * 1000)

typedef struct {
    uint64_t protocol;
    uint64_t subcommand;
    uint64_t permissions;
    bool have_protocol;
    bool have_subcommand;
    bool have_key;
    bool have_permissions;
    uint8_t x[PIN_COORD_LEN];
    uint8_t y[PIN_COORD_LEN];
    const uint8_t *pin_auth;
    size_t pin_auth_len;
    const uint8_t *new_pin_enc;
    size_t new_pin_enc_len;
    const uint8_t *pin_hash_enc;
    size_t pin_hash_enc_len;
    const char *rp_id;
    size_t rp_id_len;
} request_t;

static struct {
    uint8_t value[PIN_TOKEN_LEN];
    bool in_use;
    bool used;
    bool user_verified;
    bool rp_bound;
    uint8_t protocol;
    uint8_t permissions;
    uint8_t rp_id_hash[SHA256_LEN];
    int64_t issued_us;
} s_token;
static uint32_t s_token_generation;

static nvs_handle_t s_nvs;
static psa_key_id_t s_agreement_key[PROTOCOL_COUNT];
static uint8_t s_mismatches;

bool client_pin_protocol_supported(uint64_t protocol)
{
    return protocol == PIN_PROTOCOL_1 || protocol == PIN_PROTOCOL_2;
}

static void drop_agreement_keys(void)
{
    for (int i = 0; i < PROTOCOL_COUNT; i++) {
        if (s_agreement_key[i]) {
            psa_destroy_key(s_agreement_key[i]);
            s_agreement_key[i] = 0;
        }
    }
}

static bool new_agreement_keys(void)
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;

    drop_agreement_keys();
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDH);
    for (int i = 0; i < PROTOCOL_COUNT; i++) {
        if (psa_generate_key(&attr, &s_agreement_key[i]) != PSA_SUCCESS) {
            s_agreement_key[i] = 0;
            drop_agreement_keys();
            return false;
        }
    }
    return true;
}

static bool reset_token(void)
{
    crypto_wipe(&s_token, sizeof(s_token));
    s_token_generation++;
    return crypto_random(s_token.value, sizeof(s_token.value));
}

static bool token_live(void)
{
    if (!s_token.in_use) {
        return false;
    }
    int64_t age = esp_timer_get_time() - s_token.issued_us;
    if (age > TOKEN_MAX_AGE_US || (!s_token.used && age > TOKEN_INITIAL_USE_US)) {
        reset_token();
        return false;
    }
    return true;
}

/* CTAP 2.1 HKDF-SHA-256: zero salt, one output block. */
static bool hkdf(const uint8_t z[KEY_LEN], const char *info, uint8_t out[KEY_LEN])
{
    static const uint8_t salt[KEY_LEN];
    static const uint8_t counter = 1;
    uint8_t prk[SHA256_LEN];

    bool ok = crypto_hmac_sha256(salt, sizeof(salt), z, KEY_LEN, NULL, 0, prk) &&
              crypto_hmac_sha256(prk, sizeof(prk), (const uint8_t *)info, strlen(info), &counter, 1, out);
    crypto_wipe(prk, sizeof(prk));
    return ok;
}

bool client_pin_decapsulate(uint64_t protocol, const uint8_t x[PIN_COORD_LEN],
                            const uint8_t y[PIN_COORD_LEN], pin_secret_t *secret)
{
    uint8_t peer[1 + 2 * PIN_COORD_LEN];
    uint8_t z[KEY_LEN];
    size_t n;
    bool ok = false;

    if (!client_pin_protocol_supported(protocol) || !s_agreement_key[protocol - 1]) {
        return false;
    }
    peer[0] = 0x04;
    memcpy(peer + 1, x, PIN_COORD_LEN);
    memcpy(peer + 1 + PIN_COORD_LEN, y, PIN_COORD_LEN);
    memset(secret, 0, sizeof(*secret));
    secret->protocol = (uint8_t)protocol;

    /* The key agreement rejects points that are not on the curve. */
    if (psa_raw_key_agreement(PSA_ALG_ECDH, s_agreement_key[protocol - 1], peer, sizeof(peer),
                              z, sizeof(z), &n) == PSA_SUCCESS && n == sizeof(z)) {
        if (protocol == PIN_PROTOCOL_1) {
            ok = crypto_sha256(z, sizeof(z), secret->key);
        } else {
            ok = hkdf(z, "CTAP2 HMAC key", secret->key) && hkdf(z, "CTAP2 AES key", secret->key + KEY_LEN);
        }
    }
    crypto_wipe(z, sizeof(z));
    if (!ok) {
        crypto_wipe(secret, sizeof(*secret));
    }
    return ok;
}

static bool aes_cbc(bool encrypt, const uint8_t key[KEY_LEN], const uint8_t iv[IV_LEN],
                    const uint8_t *in, size_t len, uint8_t *out)
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_cipher_operation_t op = PSA_CIPHER_OPERATION_INIT;
    psa_key_id_t id;
    size_t n = 0;
    size_t m = 0;

    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, KEY_LEN * 8);
    psa_set_key_usage_flags(&attr, encrypt ? PSA_KEY_USAGE_ENCRYPT : PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attr, PSA_ALG_CBC_NO_PADDING);
    if (psa_import_key(&attr, key, KEY_LEN, &id) != PSA_SUCCESS) {
        return false;
    }

    psa_status_t status = encrypt ? psa_cipher_encrypt_setup(&op, id, PSA_ALG_CBC_NO_PADDING)
                          : psa_cipher_decrypt_setup(&op, id, PSA_ALG_CBC_NO_PADDING);
    bool ok = status == PSA_SUCCESS &&
              psa_cipher_set_iv(&op, iv, IV_LEN) == PSA_SUCCESS &&
              psa_cipher_update(&op, in, len, out, len, &n) == PSA_SUCCESS &&
              psa_cipher_finish(&op, out + n, len - n, &m) == PSA_SUCCESS && n + m == len;
    if (!ok) {
        psa_cipher_abort(&op);
    }
    psa_destroy_key(id);
    return ok;
}

static const uint8_t *aes_key(const pin_secret_t *secret)
{
    return secret->protocol == PIN_PROTOCOL_1 ? secret->key : secret->key + KEY_LEN;
}

bool client_pin_encrypt(const pin_secret_t *secret, const uint8_t *in, size_t len,
                        uint8_t *out, size_t *out_len)
{
    static const uint8_t zero_iv[IV_LEN];

    if (len == 0 || len > PIN_PLAINTEXT_MAX || len % 16 != 0) {
        return false;
    }
    if (secret->protocol == PIN_PROTOCOL_1) {
        *out_len = len;
        return aes_cbc(true, aes_key(secret), zero_iv, in, len, out);
    }
    *out_len = IV_LEN + len;
    return crypto_random(out, IV_LEN) && aes_cbc(true, aes_key(secret), out, in, len, out + IV_LEN);
}

bool client_pin_decrypt(const pin_secret_t *secret, const uint8_t *in, size_t len,
                        uint8_t *out, size_t *out_len)
{
    static const uint8_t zero_iv[IV_LEN];
    const uint8_t *iv = zero_iv;

    if (secret->protocol == PIN_PROTOCOL_2) {
        if (len < IV_LEN) {
            return false;
        }
        iv = in;
        in += IV_LEN;
        len -= IV_LEN;
    }
    if (len == 0 || len > PIN_PLAINTEXT_MAX || len % 16 != 0) {
        return false;
    }
    *out_len = len;
    return aes_cbc(false, aes_key(secret), iv, in, len, out);
}

bool client_pin_check_auth(const pin_secret_t *secret, const uint8_t *a, size_t a_len,
                           const uint8_t *b, size_t b_len, const uint8_t *sig, size_t sig_len)
{
    uint8_t mac[SHA256_LEN];
    /* Protocol 1 truncates the MAC to 16 bytes; protocol 2 uses all of it. */
    size_t want = secret->protocol == PIN_PROTOCOL_1 ? 16 : SHA256_LEN;

    bool ok = sig_len == want &&
              crypto_hmac_sha256(secret->key, KEY_LEN, a, a_len, b, b_len, mac) &&
              crypto_equal(mac, sig, want);
    crypto_wipe(mac, sizeof(mac));
    return ok;
}

bool client_pin_verify_token(uint64_t protocol, const uint8_t *a, size_t a_len,
                             const uint8_t *b, size_t b_len, const uint8_t *sig, size_t sig_len)
{
    pin_secret_t token = {0};

    if (!token_live() || protocol != s_token.protocol) {
        return false;
    }
    token.protocol = s_token.protocol;
    memcpy(token.key, s_token.value, PIN_TOKEN_LEN);
    bool ok = client_pin_check_auth(&token, a, a_len, b, b_len, sig, sig_len);
    crypto_wipe(&token, sizeof(token));
    if (ok) {
        s_token.used = true;
    }
    return ok;
}

bool client_pin_token_permits(uint8_t permission, const uint8_t rp_id_hash[32], pin_rp_rule_t rule)
{
    if (!token_live() || !s_token.user_verified || !(s_token.permissions & permission)) {
        return false;
    }
    if (rule == PIN_RP_UNBOUND_ONLY) {
        return !s_token.rp_bound;
    }
    if (s_token.rp_bound) {
        return crypto_equal(s_token.rp_id_hash, rp_id_hash, SHA256_LEN);
    }
    if (rule == PIN_RP_BIND) {
        memcpy(s_token.rp_id_hash, rp_id_hash, SHA256_LEN);
        s_token.rp_bound = true;
    }
    return true;
}

uint32_t client_pin_token_generation(void)
{
    return s_token_generation;
}

void client_pin_token_consume(void)
{
    s_token.user_verified = false;
    s_token.permissions = 0;
}

/* ESP_ERR_NVS_NOT_FOUND means no PIN; any other error is an unreadable state, not "no PIN". */
static esp_err_t load_pin_hash(uint8_t hash[PIN_HASH_LEN])
{
    size_t len = PIN_HASH_LEN;
    esp_err_t err = passkey_get_blob(s_nvs, KEY_PIN_HASH, hash, &len);

    if (err == ESP_OK && len != PIN_HASH_LEN) {
        err = ESP_ERR_INVALID_SIZE;
    }
    return err;
}

/* A missing counter means no attempt was ever recorded; an unreadable one counts as blocked. */
static uint8_t get_retries(void)
{
    uint8_t retries;
    esp_err_t err = passkey_get_u8(s_nvs, KEY_PIN_RETRIES, &retries);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        /* The PIN setter persists retries before the hash. A missing
         * counter alongside a PIN is corruption, never a free retry reset. */
        return client_pin_is_set() ? 0 : PIN_RETRIES_MAX;
    }
    return err == ESP_OK && retries <= PIN_RETRIES_MAX ? retries : 0;
}

static bool set_retries(uint8_t retries)
{
    return passkey_set_u8(s_nvs, KEY_PIN_RETRIES, retries) == ESP_OK && nvs_commit(s_nvs) == ESP_OK;
}

static uint8_t check_pin(const pin_secret_t *secret, const uint8_t *pin_hash_enc, size_t len)
{
    uint8_t stored[PIN_HASH_LEN];
    uint8_t given[PIN_PLAINTEXT_MAX];
    size_t given_len = 0;
    uint8_t status;

    esp_err_t err = load_pin_hash(stored);
    uint8_t retries = get_retries();
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        status = ERR_PIN_NOT_SET;
    } else if (err != ESP_OK) {
        status = ERR_OTHER;
    } else if (retries == 0) {
        status = ERR_PIN_BLOCKED;
    } else if (s_mismatches >= MISMATCH_LIMIT) {
        status = ERR_PIN_AUTH_BLOCKED;
    } else if (!set_retries(retries - 1)) {
        /* The attempt is counted before comparing, so cutting power cannot win a free guess. */
        status = ERR_OTHER;
    } else if (!client_pin_decrypt(secret, pin_hash_enc, len, given, &given_len) ||
               given_len != PIN_HASH_LEN || !crypto_equal(stored, given, PIN_HASH_LEN)) {
        s_mismatches++;
        /* Fresh keys force the platform to redo key agreement before the next guess. */
        new_agreement_keys();
        if (retries - 1 == 0) {
            status = ERR_PIN_BLOCKED;
        } else {
            status = s_mismatches >= MISMATCH_LIMIT ? ERR_PIN_AUTH_BLOCKED : ERR_PIN_INVALID;
        }
    } else {
        s_mismatches = 0;
        status = set_retries(PIN_RETRIES_MAX) ? CTAP2_OK : ERR_OTHER;
    }

    crypto_wipe(stored, sizeof(stored));
    crypto_wipe(given, sizeof(given));
    return status;
}

/* Byte length of the UTF-8 string in buf, or -1 if invalid or the zero padding is not clean. */
static int pin_length(const uint8_t *buf, size_t len, size_t *code_points)
{
    size_t i = 0;

    *code_points = 0;
    while (i < len && buf[i] != 0) {
        uint8_t lead = buf[i];
        size_t extra;
        uint32_t cp;
        uint32_t min;

        if (lead < 0x80) {
            extra = 0;
            cp = lead;
            min = 0;
        } else if ((lead & 0xE0) == 0xC0) {
            extra = 1;
            cp = lead & 0x1F;
            min = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            extra = 2;
            cp = lead & 0x0F;
            min = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            extra = 3;
            cp = lead & 0x07;
            min = 0x10000;
        } else {
            return -1;
        }
        if (extra > len - i - 1) {
            return -1;
        }
        for (size_t j = 1; j <= extra; j++) {
            if ((buf[i + j] & 0xC0) != 0x80) {
                return -1;
            }
            cp = (cp << 6) | (buf[i + j] & 0x3F);
        }
        if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return -1;
        }
        i += 1 + extra;
        (*code_points)++;
    }
    for (size_t j = i; j < len; j++) {
        if (buf[j] != 0) {
            return -1;
        }
    }
    return (int)i;
}

static uint8_t store_new_pin(const pin_secret_t *secret, const uint8_t *new_pin_enc, size_t len)
{
    uint8_t pin[PIN_PLAINTEXT_MAX];
    uint8_t hash[SHA256_LEN];
    size_t pin_block_len = 0;
    size_t code_points;
    uint8_t status = ERR_OTHER;

    /* The new PIN arrives padded with zero bytes to exactly 64 bytes. */
    if (!client_pin_decrypt(secret, new_pin_enc, len, pin, &pin_block_len) ||
            pin_block_len != PIN_BLOCK_LEN) {
        status = ERR_INVALID_PARAMETER;
        goto out;
    }
    int pin_len = pin_length(pin, pin_block_len, &code_points);
    if (pin_len < 0 || code_points < PIN_MIN_CODE_POINTS || pin_len > PIN_MAX_BYTES) {
        status = ERR_PIN_POLICY_VIOLATION;
        goto out;
    }

    /* Counter before hash, so a new PIN never sits next to a stale counter. */
    if (reset_token() && crypto_sha256(pin, (size_t)pin_len, hash) &&
            set_retries(PIN_RETRIES_MAX) &&
            passkey_set_blob(s_nvs, KEY_PIN_HASH, hash, PIN_HASH_LEN) == ESP_OK &&
            nvs_commit(s_nvs) == ESP_OK) {
        s_mismatches = 0;
        status = CTAP2_OK;
    }

out:
    crypto_wipe(pin, sizeof(pin));
    crypto_wipe(hash, sizeof(hash));
    return status;
}

uint8_t client_pin_parse_key_agreement(minicbor_reader_t *r, uint8_t x[PIN_COORD_LEN],
                                       uint8_t y[PIN_COORD_LEN])
{
    bool have_x = false;
    bool have_y = false;
    bool have_kty = false;
    bool have_crv = false;
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        int64_t label;

        TRY(minicbor_get_int(r, &label));
        if (label == 1 || label == -1 || label == 3) {
            int64_t value;
            /* kty must be EC2, crv P-256, and alg, if given, ECDH-ES+HKDF-256. */
            int64_t want = label == 1 ? 2 : label == -1 ? 1 : COSE_ALG_ECDH_ES_HKDF_256;

            TRY(minicbor_get_int(r, &value));
            if (value != want) {
                return ERR_INVALID_PARAMETER;
            }
            if (label == 1) {
                have_kty = true;
            } else if (label == -1) {
                have_crv = true;
            }
        } else if (label == -2 || label == -3) {
            const uint8_t *coord;
            size_t len;

            TRY(minicbor_get_bytes(r, &coord, &len));
            if (len != PIN_COORD_LEN) {
                return ERR_INVALID_PARAMETER;
            }
            memcpy(label == -2 ? x : y, coord, PIN_COORD_LEN);
            if (label == -2) {
                have_x = true;
            } else {
                have_y = true;
            }
        } else {
            TRY(minicbor_skip(r));
        }
    }
    return have_x && have_y && have_kty && have_crv ? CTAP2_OK : ERR_MISSING_PARAMETER;
}

static uint8_t get_retries_response(minicbor_writer_t *w)
{
    minicbor_put_map(w, 2);
    minicbor_put_uint(w, 3); /* pinRetries */
    minicbor_put_uint(w, get_retries());
    minicbor_put_uint(w, 4); /* powerCycleState */
    minicbor_put_bool(w, s_mismatches >= MISMATCH_LIMIT);
    return CTAP2_OK;
}

static uint8_t get_key_agreement(const request_t *req, minicbor_writer_t *w)
{
    uint8_t public_key[1 + 2 * PIN_COORD_LEN];
    size_t n;

    if (!s_agreement_key[req->protocol - 1] ||
            psa_export_public_key(s_agreement_key[req->protocol - 1], public_key, sizeof(public_key),
                                  &n) != PSA_SUCCESS || n != sizeof(public_key)) {
        return ERR_OTHER;
    }
    minicbor_put_map(w, 1);
    minicbor_put_uint(w, 1); /* keyAgreement */
    minicbor_put_map(w, 5);
    minicbor_put_int(w, 1); /* kty: EC2 */
    minicbor_put_int(w, 2);
    minicbor_put_int(w, 3); /* alg */
    minicbor_put_int(w, COSE_ALG_ECDH_ES_HKDF_256);
    minicbor_put_int(w, -1); /* crv: P-256 */
    minicbor_put_int(w, 1);
    minicbor_put_int(w, -2);
    minicbor_put_bytes(w, public_key + 1, PIN_COORD_LEN);
    minicbor_put_int(w, -3);
    minicbor_put_bytes(w, public_key + 1 + PIN_COORD_LEN, PIN_COORD_LEN);
    return CTAP2_OK;
}

static uint8_t set_pin(const request_t *req)
{
    pin_secret_t secret;
    uint8_t status;

    if (!req->have_key || !req->pin_auth || !req->new_pin_enc) {
        return ERR_MISSING_PARAMETER;
    }
    if (client_pin_is_set()) {
        return ERR_PIN_AUTH_INVALID; /* an existing PIN can only be changed */
    }
    if (!client_pin_decapsulate(req->protocol, req->x, req->y, &secret)) {
        return ERR_INVALID_PARAMETER;
    }
    if (!client_pin_check_auth(&secret, req->new_pin_enc, req->new_pin_enc_len, NULL, 0,
                               req->pin_auth, req->pin_auth_len)) {
        status = ERR_PIN_AUTH_INVALID;
    } else {
        status = store_new_pin(&secret, req->new_pin_enc, req->new_pin_enc_len);
    }
    crypto_wipe(&secret, sizeof(secret));
    return status;
}

static uint8_t change_pin(const request_t *req)
{
    pin_secret_t secret;
    uint8_t status;

    if (!req->have_key || !req->pin_auth || !req->new_pin_enc || !req->pin_hash_enc) {
        return ERR_MISSING_PARAMETER;
    }
    if (!client_pin_decapsulate(req->protocol, req->x, req->y, &secret)) {
        return ERR_INVALID_PARAMETER;
    }
    if (!client_pin_check_auth(&secret, req->new_pin_enc, req->new_pin_enc_len,
                               req->pin_hash_enc, req->pin_hash_enc_len,
                               req->pin_auth, req->pin_auth_len)) {
        status = ERR_PIN_AUTH_INVALID;
    } else {
        status = check_pin(&secret, req->pin_hash_enc, req->pin_hash_enc_len);
        if (status == CTAP2_OK) {
            status = store_new_pin(&secret, req->new_pin_enc, req->new_pin_enc_len);
        }
    }
    crypto_wipe(&secret, sizeof(secret));
    return status;
}

static uint8_t get_token(const request_t *req, minicbor_writer_t *w)
{
    uint8_t token_enc[PIN_CIPHERTEXT_MAX];
    uint8_t rp_id_hash[SHA256_LEN];
    uint8_t permissions;
    pin_secret_t secret;
    size_t token_enc_len;
    uint8_t status;

    if (!req->have_key || !req->pin_hash_enc) {
        return ERR_MISSING_PARAMETER;
    }
    if (req->subcommand == SUB_GET_PIN_TOKEN) {
        /* The legacy command takes no permissions and grants the two a CTAP 2.0 platform needs. */
        if (req->have_permissions || req->rp_id) {
            return ERR_INVALID_PARAMETER;
        }
        permissions = PIN_PERM_MAKE_CREDENTIAL | PIN_PERM_GET_ASSERTION;
    } else {
        if (!req->have_permissions) {
            return ERR_MISSING_PARAMETER;
        }
        if (req->permissions == 0) {
            return ERR_INVALID_PARAMETER;
        }
        if (req->permissions & DEFINED_PERMISSIONS & ~SUPPORTED_PERMISSIONS) {
            return ERR_UNAUTHORIZED_PERMISSION;
        }
        permissions = (uint8_t)(req->permissions & SUPPORTED_PERMISSIONS);
        if ((permissions & (PIN_PERM_MAKE_CREDENTIAL | PIN_PERM_GET_ASSERTION)) && !req->rp_id) {
            return ERR_MISSING_PARAMETER;
        }
    }
    if (req->rp_id && !crypto_sha256((const uint8_t *)req->rp_id, req->rp_id_len, rp_id_hash)) {
        return ERR_OTHER;
    }
    if (!client_pin_decapsulate(req->protocol, req->x, req->y, &secret)) {
        return ERR_INVALID_PARAMETER;
    }

    status = check_pin(&secret, req->pin_hash_enc, req->pin_hash_enc_len);
    if (status == CTAP2_OK) {
        /* A new token replaces any earlier one, whichever protocol it was issued under. */
        if (reset_token() &&
                client_pin_encrypt(&secret, s_token.value, PIN_TOKEN_LEN, token_enc, &token_enc_len)) {
            s_token.in_use = true;
            s_token.user_verified = true;
            s_token.protocol = (uint8_t)req->protocol;
            s_token.permissions = permissions;
            s_token.issued_us = esp_timer_get_time();
            if (req->rp_id) {
                memcpy(s_token.rp_id_hash, rp_id_hash, SHA256_LEN);
                s_token.rp_bound = true;
            }
            minicbor_put_map(w, 1);
            minicbor_put_uint(w, 2); /* pinUvAuthToken */
            minicbor_put_bytes(w, token_enc, token_enc_len);
        } else {
            reset_token();
            status = ERR_OTHER;
        }
    }
    crypto_wipe(&secret, sizeof(secret));
    return status;
}

esp_err_t client_pin_init(void)
{
    esp_err_t err = nvs_open_from_partition("fido_nvs", passkey_namespace(), NVS_READWRITE, &s_nvs);

    if (err != ESP_OK) {
        return err;
    }
    return client_pin_reset();
}

esp_err_t client_pin_reset(void)
{
    s_mismatches = 0;
    return new_agreement_keys() && reset_token() ? ESP_OK : ESP_FAIL;
}

bool client_pin_is_set(void)
{
    uint8_t hash[PIN_HASH_LEN];

    /* An unreadable PIN counts as set, so a storage fault cannot remove the PIN requirement. */
    bool set = load_pin_hash(hash) != ESP_ERR_NVS_NOT_FOUND;
    crypto_wipe(hash, sizeof(hash));
    return set;
}

uint8_t client_pin_command(minicbor_reader_t *r, minicbor_writer_t *w)
{
    request_t req = {0};
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        uint64_t key;
        uint8_t status = CTAP2_OK;

        TRY(minicbor_get_uint(r, &key));
        switch (key) {
        case 1:
            TRY(minicbor_get_uint(r, &req.protocol));
            req.have_protocol = true;
            break;
        case 2:
            TRY(minicbor_get_uint(r, &req.subcommand));
            req.have_subcommand = true;
            break;
        case 3:
            status = client_pin_parse_key_agreement(r, req.x, req.y);
            req.have_key = status == CTAP2_OK;
            break;
        case 4:
            TRY(minicbor_get_bytes(r, &req.pin_auth, &req.pin_auth_len));
            break;
        case 5:
            TRY(minicbor_get_bytes(r, &req.new_pin_enc, &req.new_pin_enc_len));
            break;
        case 6:
            TRY(minicbor_get_bytes(r, &req.pin_hash_enc, &req.pin_hash_enc_len));
            break;
        case 9:
            TRY(minicbor_get_uint(r, &req.permissions));
            req.have_permissions = true;
            break;
        case 10:
            TRY(minicbor_get_text(r, &req.rp_id, &req.rp_id_len));
            break;
        default:
            TRY(minicbor_skip(r));
            break;
        }
        if (status != CTAP2_OK) {
            return status;
        }
    }

    if (!req.have_subcommand) {
        return ERR_MISSING_PARAMETER;
    }
    if (req.subcommand == SUB_GET_RETRIES) {
        return get_retries_response(w);
    }
    if (!req.have_protocol) {
        return ERR_MISSING_PARAMETER;
    }
    if (!client_pin_protocol_supported(req.protocol)) {
        return ERR_INVALID_PARAMETER;
    }

    switch (req.subcommand) {
    case SUB_GET_KEY_AGREEMENT:
        return get_key_agreement(&req, w);
    case SUB_SET_PIN:
        return set_pin(&req);
    case SUB_CHANGE_PIN:
        return change_pin(&req);
    case SUB_GET_PIN_TOKEN:
    case SUB_GET_TOKEN_WITH_PERMISSIONS:
        return get_token(&req, w);
    default:
        return ERR_INVALID_SUBCOMMAND;
    }
}
