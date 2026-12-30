#include "ctap2.h"

#include <stdbool.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "minicbor.h"
#include "psa/crypto.h"
#include "sdkconfig.h"

#include "client_pin.h"
#include "cred_mgmt.h"
#include "cred_store.h"
#include "crypto_util.h"
#include "ctap2_common.h"
#include "ctaphid.h"
#include "status_led.h"
#include "usb_fido.h"

#define CMD_MAKE_CREDENTIAL 0x01
#define CMD_GET_ASSERTION 0x02
#define CMD_GET_INFO 0x04
#define CMD_CLIENT_PIN 0x06
#define CMD_RESET 0x07
#define CMD_GET_NEXT_ASSERTION 0x08
#define CMD_CREDENTIAL_MANAGEMENT 0x0A
#define CMD_SELECTION 0x0B

#define FLAG_USER_PRESENT 0x01
#define FLAG_USER_VERIFIED 0x04
#define FLAG_ATTESTED_CREDENTIAL 0x40
#define FLAG_EXTENSION_DATA 0x80

#define EXT_CRED_PROTECT "credProtect"
#define EXT_HMAC_SECRET "hmac-secret"

#define HASH_LEN 32
#define AUTH_HEADER_LEN 37 /* rpIdHash, flags, signCount */
#define AAGUID_LEN 16
#define COSE_KEY_MAX 80
#define ATTESTATION_EXT_MAX 40 /* {"credProtect": n, "hmac-secret": true} */
#define ASSERTION_EXT_MAX 100  /* {"hmac-secret": bytes} with a protocol 2 ciphertext */
#define SIGNATURE_MAX 72       /* DER-encoded ECDSA P-256 signature */
#define SALT_LEN 32

#define USER_PRESENCE_TIMEOUT_MS 30000
#define USER_PRESENCE_POLL_MS 10
#define KEEPALIVE_INTERVAL_MS 100
#define RESET_WINDOW_US (10 * 1000 * 1000)
#define NEXT_ASSERTION_TIMEOUT_US (30 * 1000 * 1000)

typedef struct {
    bool rk;
    bool uv;
    bool up;
} options_t;

typedef struct {
    bool present;
    const uint8_t *auth;
    size_t auth_len;
    bool have_protocol;
    uint64_t protocol;
} pin_param_t;

typedef struct {
    bool cred_protect_present;
    uint8_t cred_protect;
    bool hmac_secret;
} create_ext_t;

typedef struct {
    bool present;
    pin_secret_t secret;
    uint8_t salts[PIN_PLAINTEXT_MAX];
    size_t salts_len;
} hmac_request_t;

typedef struct {
    uint8_t rp_id_hash[HASH_LEN];
    uint8_t client_data_hash[HASH_LEN];
    uint8_t flags;
    bool details; /* disclose the user's names */
    hmac_request_t hmac;
} assert_ctx_t;

static const char *TAG = "ctap2";

static const uint8_t s_aaguid[AAGUID_LEN] = {
    0x65, 0xf0, 0x19, 0x0a, 0x64, 0x33, 0x4b, 0xbd, 0x8a, 0xfd, 0x9c, 0x05, 0xf3, 0xed, 0x0e, 0x64,
};

/* Kept for authenticatorGetNextAssertion. */
static struct {
    assert_ctx_t ctx;
    uint8_t slots[CRED_MAX_RESIDENT];
    size_t count;
    size_t next;
    int64_t deadline_us;
    uint32_t channel;
} s_assert;

/* Requests are handled one at a time on the CTAP task, so these can be static. */
static struct {
    cred_record_t rec;
    uint8_t auth[AUTH_HEADER_LEN + AAGUID_LEN + 2 + CRED_ID_LEN + COSE_KEY_MAX + ATTESTATION_EXT_MAX];
} *s_scratch;
#define s_rec (s_scratch->rec)
#define s_auth (s_scratch->auth)

static size_t der_put_int(uint8_t *out, const uint8_t value[32])
{
    size_t skip = 0;

    while (skip < 31 && value[skip] == 0) {
        skip++;
    }
    size_t len = 32 - skip;
    size_t pad = (value[skip] & 0x80) ? 1 : 0;

    out[0] = 0x02;
    out[1] = (uint8_t)(len + pad);
    out[2] = 0;
    memcpy(out + 2 + pad, value + skip, len);
    return 2 + pad + len;
}

static bool sign(psa_key_id_t key, const uint8_t *auth, size_t auth_len,
                 const uint8_t client_data_hash[HASH_LEN], uint8_t sig[SIGNATURE_MAX], size_t *sig_len)
{
    psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
    uint8_t hash[HASH_LEN];
    uint8_t raw[64];
    size_t n;

    if (psa_hash_setup(&op, PSA_ALG_SHA_256) != PSA_SUCCESS ||
            psa_hash_update(&op, auth, auth_len) != PSA_SUCCESS ||
            psa_hash_update(&op, client_data_hash, HASH_LEN) != PSA_SUCCESS ||
            psa_hash_finish(&op, hash, sizeof(hash), &n) != PSA_SUCCESS) {
        psa_hash_abort(&op);
        return false;
    }
    if (psa_sign_hash(key, PSA_ALG_ECDSA(PSA_ALG_SHA_256), hash, sizeof(hash),
                      raw, sizeof(raw), &n) != PSA_SUCCESS || n != sizeof(raw)) {
        return false;
    }

    size_t len = der_put_int(sig + 2, raw);
    len += der_put_int(sig + 2 + len, raw + 32);
    sig[0] = 0x30;
    sig[1] = (uint8_t)len;
    *sig_len = len + 2;
    return true;
}

static size_t put_auth_header(uint8_t *out, const uint8_t rp_id_hash[HASH_LEN], uint8_t flags, uint32_t count)
{
    memcpy(out, rp_id_hash, HASH_LEN);
    out[32] = flags;
    out[33] = count >> 24;
    out[34] = count >> 16;
    out[35] = count >> 8;
    out[36] = count;
    return AUTH_HEADER_LEN;
}

void ctap2_put_cose_key(minicbor_writer_t *w, const uint8_t public_key[COSE_PUBLIC_KEY_LEN])
{
    minicbor_put_map(w, 5);
    minicbor_put_int(w, 1); /* kty: EC2 */
    minicbor_put_int(w, 2);
    minicbor_put_int(w, 3); /* alg */
    minicbor_put_int(w, COSE_ALG_ES256);
    minicbor_put_int(w, -1); /* crv: P-256 */
    minicbor_put_int(w, 1);
    minicbor_put_int(w, -2); /* x */
    minicbor_put_bytes(w, public_key + 1, 32);
    minicbor_put_int(w, -3); /* y */
    minicbor_put_bytes(w, public_key + 33, 32);
}

/* Truncates on a UTF-8 character boundary. */
static void copy_text(char dst[CRED_TEXT_MAX + 1], const char *src, size_t len)
{
    if (len > CRED_TEXT_MAX) {
        len = CRED_TEXT_MAX;
        while (len > 0 && ((uint8_t)src[len] & 0xC0) == 0x80) {
            len--;
        }
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static bool s_touch_requested;
/* The command's purpose was the button press itself, whatever status it reports. */
static bool s_touch_was_goal;

static bool button_pressed(void)
{
    return gpio_get_level(CONFIG_PASSKEY_BUTTON_GPIO) == 0;
}

/* A button held down beforehand does not count. */
static uint8_t ctap2_wait_user_presence(const char *action, const char *rp, size_t rp_len)
{
    unsigned release_samples=0, press_samples=0;
    if (!passkey_ui_prompt(action,rp,rp_len)) return ERR_OTHER;

    ESP_LOGI(TAG, "waiting for button press");
    s_touch_requested = true;
    status_led_set(STATUS_LED_TOUCH);
    for (int ms = 0; ms < USER_PRESENCE_TIMEOUT_MS; ms += USER_PRESENCE_POLL_MS) {
        if (ms % KEEPALIVE_INTERVAL_MS == 0 && ctaphid_keepalive(CTAPHID_STATUS_UPNEEDED)) {
            return ERR_KEEPALIVE_CANCEL;
        }
        if (!usb_fido_mounted()) return ERR_KEEPALIVE_CANCEL;
        if (!button_pressed()) {
            if (release_samples<3) release_samples++;
            press_samples=0;
        } else if (release_samples>=3) {
            if (++press_samples>=3) {
                status_led_set(STATUS_LED_WORKING);
                return CTAP2_OK;
            }
        } else release_samples=0;
        vTaskDelay(pdMS_TO_TICKS(USER_PRESENCE_POLL_MS));
    }
    return ERR_USER_ACTION_TIMEOUT;
}

/* An empty pinUvAuthParam is a touch probe. Returns CTAP2_OK if the request is not one. */
static uint8_t handle_selection_probe(const pin_param_t *pin)
{
    if (!pin->present || pin->auth_len != 0) {
        return CTAP2_OK;
    }
    uint8_t status = ctap2_wait_user_presence("Selection de la cle",NULL,0);
    if (status != CTAP2_OK) {
        return status;
    }
    s_touch_was_goal = true;
    return client_pin_is_set() ? ERR_PIN_INVALID : ERR_PIN_NOT_SET;
}

/* A request without pinUvAuthParam is not an error here: *verified stays false. */
static uint8_t verify_pin(const pin_param_t *pin, const uint8_t client_data_hash[HASH_LEN],
                          uint8_t permission, const uint8_t rp_id_hash[HASH_LEN], bool *verified)
{
    *verified = false;
    if (!pin->present) {
        return CTAP2_OK;
    }
    if (!pin->have_protocol) {
        return ERR_MISSING_PARAMETER;
    }
    if (!client_pin_protocol_supported(pin->protocol)) {
        return ERR_INVALID_PARAMETER;
    }
    if (!client_pin_verify_token(pin->protocol, client_data_hash, HASH_LEN, NULL, 0,
                                 pin->auth, pin->auth_len) ||
            !client_pin_token_permits(permission, rp_id_hash, PIN_RP_BIND)) {
        return ERR_PIN_AUTH_INVALID;
    }
    *verified = true;
    return CTAP2_OK;
}

static uint8_t parse_rp(minicbor_reader_t *r, const char **id, size_t *id_len)
{
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        const char *key;
        size_t key_len;

        TRY(minicbor_get_text(r, &key, &key_len));
        if (minicbor_text_equals(key, key_len, "id")) {
            TRY(minicbor_get_text(r, id, id_len));
        } else {
            TRY(minicbor_skip(r));
        }
    }
    return CTAP2_OK;
}

uint8_t ctap2_parse_user(minicbor_reader_t *r, cred_record_t *rec)
{
    bool have_id = false;
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        const char *key;
        const char *text;
        size_t key_len;
        size_t len;

        TRY(minicbor_get_text(r, &key, &key_len));
        if (minicbor_text_equals(key, key_len, "id")) {
            const uint8_t *id;

            TRY(minicbor_get_bytes(r, &id, &len));
            if (len == 0 || len > CRED_USER_ID_MAX) {
                return ERR_INVALID_LENGTH;
            }
            memcpy(rec->user_id, id, len);
            rec->user_id_len = (uint8_t)len;
            have_id = true;
        } else if (minicbor_text_equals(key, key_len, "name")) {
            TRY(minicbor_get_text(r, &text, &len));
            copy_text(rec->user_name, text, len);
        } else if (minicbor_text_equals(key, key_len, "displayName")) {
            TRY(minicbor_get_text(r, &text, &len));
            copy_text(rec->user_display_name, text, len);
        } else {
            TRY(minicbor_skip(r));
        }
    }
    return have_id ? CTAP2_OK : ERR_MISSING_PARAMETER;
}

static uint8_t parse_cred_params(minicbor_reader_t *r, bool *es256)
{
    size_t n;

    TRY(minicbor_get_array(r, &n));
    for (size_t i = 0; i < n; i++) {
        bool public_key = false;
        int64_t alg = 0;
        size_t m;

        TRY(minicbor_get_map(r, &m));
        for (size_t j = 0; j < m; j++) {
            const char *key;
            size_t key_len;

            TRY(minicbor_get_text(r, &key, &key_len));
            if (minicbor_text_equals(key, key_len, "alg")) {
                TRY(minicbor_get_int(r, &alg));
            } else if (minicbor_text_equals(key, key_len, "type")) {
                const char *type;
                size_t type_len;

                TRY(minicbor_get_text(r, &type, &type_len));
                public_key = minicbor_text_equals(type, type_len, "public-key");
            } else {
                TRY(minicbor_skip(r));
            }
        }
        if (public_key && alg == COSE_ALG_ES256) {
            *es256 = true;
        }
    }
    return CTAP2_OK;
}

static uint8_t parse_options(minicbor_reader_t *r, options_t *opt)
{
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        const char *key;
        size_t key_len;
        bool value;

        TRY(minicbor_get_text(r, &key, &key_len));
        TRY(minicbor_get_bool(r, &value));
        if (minicbor_text_equals(key, key_len, "rk")) {
            opt->rk = value;
        } else if (minicbor_text_equals(key, key_len, "uv")) {
            opt->uv = value;
        } else if (minicbor_text_equals(key, key_len, "up")) {
            opt->up = value;
        }
    }
    return CTAP2_OK;
}

static uint8_t parse_create_extensions(minicbor_reader_t *r, create_ext_t *ext)
{
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        const char *key;
        size_t key_len;

        TRY(minicbor_get_text(r, &key, &key_len));
        if (minicbor_text_equals(key, key_len, EXT_CRED_PROTECT)) {
            uint64_t level;

            TRY(minicbor_get_uint(r, &level));
            if (level < CRED_PROTECT_UV_OPTIONAL || level > CRED_PROTECT_UV_REQUIRED) {
                return ERR_INVALID_PARAMETER;
            }
            ext->cred_protect_present = true;
            ext->cred_protect = (uint8_t)level;
        } else if (minicbor_text_equals(key, key_len, EXT_HMAC_SECRET)) {
            TRY(minicbor_get_bool(r, &ext->hmac_secret));
        } else {
            TRY(minicbor_skip(r));
        }
    }
    return CTAP2_OK;
}

static uint8_t parse_hmac_secret(minicbor_reader_t *r, hmac_request_t *hmac)
{
    uint8_t x[PIN_COORD_LEN];
    uint8_t y[PIN_COORD_LEN];
    const uint8_t *salt_enc = NULL;
    const uint8_t *salt_auth = NULL;
    size_t salt_enc_len = 0;
    size_t salt_auth_len = 0;
    uint64_t protocol = PIN_PROTOCOL_1; /* the default when the platform names none */
    bool have_key = false;
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        uint64_t key;
        uint8_t status = CTAP2_OK;

        TRY(minicbor_get_uint(r, &key));
        switch (key) {
        case 1:
            status = client_pin_parse_key_agreement(r, x, y);
            have_key = status == CTAP2_OK;
            break;
        case 2:
            TRY(minicbor_get_bytes(r, &salt_enc, &salt_enc_len));
            break;
        case 3:
            TRY(minicbor_get_bytes(r, &salt_auth, &salt_auth_len));
            break;
        case 4:
            TRY(minicbor_get_uint(r, &protocol));
            break;
        default:
            TRY(minicbor_skip(r));
            break;
        }
        if (status != CTAP2_OK) {
            return status;
        }
    }

    if (!have_key || !salt_enc || !salt_auth) {
        return ERR_MISSING_PARAMETER;
    }
    if (!client_pin_decapsulate(protocol, x, y, &hmac->secret)) {
        return ERR_INVALID_PARAMETER;
    }
    if (!client_pin_check_auth(&hmac->secret, salt_enc, salt_enc_len, NULL, 0, salt_auth, salt_auth_len)) {
        return ERR_PIN_AUTH_INVALID;
    }
    if (!client_pin_decrypt(&hmac->secret, salt_enc, salt_enc_len, hmac->salts, &hmac->salts_len) ||
            (hmac->salts_len != SALT_LEN && hmac->salts_len != 2 * SALT_LEN)) {
        return ERR_INVALID_PARAMETER;
    }
    hmac->present = true;
    return CTAP2_OK;
}

static uint8_t parse_assert_extensions(minicbor_reader_t *r, hmac_request_t *hmac)
{
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        const char *key;
        size_t key_len;

        TRY(minicbor_get_text(r, &key, &key_len));
        if (minicbor_text_equals(key, key_len, EXT_HMAC_SECRET)) {
            uint8_t status = parse_hmac_secret(r, hmac);
            if (status != CTAP2_OK) {
                return status;
            }
        } else {
            TRY(minicbor_skip(r));
        }
    }
    return CTAP2_OK;
}

/*
 * *match is the first credential ID issued here for the relying party, or NULL. A credential
 * requiring user verification is invisible without it. Points into the request buffer.
 */
static uint8_t scan_descriptor_list(minicbor_reader_t *r, const uint8_t rp_id_hash[HASH_LEN],
                                    bool verified, const uint8_t **match, size_t *count)
{
    size_t n;

    *match = NULL;
    TRY(minicbor_get_array(r, &n));
    *count = n;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *id = NULL;
        size_t id_len = 0;
        bool public_key = false;
        cred_info_t info;
        size_t m;

        TRY(minicbor_get_map(r, &m));
        for (size_t j = 0; j < m; j++) {
            const char *key;
            size_t key_len;

            TRY(minicbor_get_text(r, &key, &key_len));
            if (minicbor_text_equals(key, key_len, "id")) {
                TRY(minicbor_get_bytes(r, &id, &id_len));
            } else if (minicbor_text_equals(key, key_len, "type")) {
                const char *type;
                size_t type_len;

                TRY(minicbor_get_text(r, &type, &type_len));
                public_key = minicbor_text_equals(type, type_len, "public-key");
            } else {
                TRY(minicbor_skip(r));
            }
        }
        if (!id) {
            return ERR_MISSING_PARAMETER;
        }
        if (public_key && !*match && cred_lookup(id, id_len, rp_id_hash, &info) &&
                (verified || info.protect != CRED_PROTECT_UV_REQUIRED)) {
            *match = id;
        }
    }
    return CTAP2_OK;
}

static uint8_t put_attestation(minicbor_writer_t *w, psa_key_id_t key,
                               const uint8_t client_data_hash[HASH_LEN], bool resident,
                               uint8_t flags, const create_ext_t *ext)
{
    uint8_t public_key[COSE_PUBLIC_KEY_LEN];
    uint8_t sig[SIGNATURE_MAX];
    minicbor_writer_t data;
    uint32_t count;
    size_t sig_len;
    size_t n;
    size_t ext_count = (ext->cred_protect_present ? 1 : 0) + (ext->hmac_secret ? 1 : 0);

    if (psa_export_public_key(key, public_key, sizeof(public_key), &n) != PSA_SUCCESS ||
            n != sizeof(public_key) || cred_next_sign_count(&count) != ESP_OK) {
        return ERR_OTHER;
    }

    flags |= FLAG_ATTESTED_CREDENTIAL | (ext_count ? FLAG_EXTENSION_DATA : 0);
    size_t len = put_auth_header(s_auth, s_rec.rp_id_hash, flags, count);
    memcpy(s_auth + len, s_aaguid, AAGUID_LEN);
    len += AAGUID_LEN;
    s_auth[len++] = CRED_ID_LEN >> 8;
    s_auth[len++] = CRED_ID_LEN & 0xff;
    memcpy(s_auth + len, s_rec.cred_id, CRED_ID_LEN);
    len += CRED_ID_LEN;

    minicbor_writer_init(&data, s_auth + len, sizeof(s_auth) - len);
    ctap2_put_cose_key(&data, public_key);
    if (ext_count) {
        minicbor_put_map(&data, ext_count);
        if (ext->cred_protect_present) {
            minicbor_put_text(&data, EXT_CRED_PROTECT);
            minicbor_put_uint(&data, s_rec.cred_protect);
        }
        if (ext->hmac_secret) {
            minicbor_put_text(&data, EXT_HMAC_SECRET);
            minicbor_put_bool(&data, true);
        }
    }
    if (!minicbor_writer_ok(&data)) {
        return ERR_OTHER;
    }
    len += data.len;

    if (!sign(key, s_auth, len, client_data_hash, sig, &sig_len)) {
        return ERR_OTHER;
    }
    if (resident) {
        esp_err_t err = cred_resident_save(&s_rec);
        if (err != ESP_OK) {
            return err == ESP_ERR_NO_MEM ? ERR_KEY_STORE_FULL : ERR_OTHER;
        }
    }

    /* Self attestation: the statement is signed with the credential's own key. */
    minicbor_put_map(w, 3);
    minicbor_put_uint(w, 1);
    minicbor_put_text(w, "packed");
    minicbor_put_uint(w, 2);
    minicbor_put_bytes(w, s_auth, len);
    minicbor_put_uint(w, 3);
    minicbor_put_map(w, 2);
    minicbor_put_text(w, "alg");
    minicbor_put_int(w, COSE_ALG_ES256);
    minicbor_put_text(w, "sig");
    minicbor_put_bytes(w, sig, sig_len);
    return CTAP2_OK;
}

static uint8_t make_credential(minicbor_reader_t *r, minicbor_writer_t *w)
{
    const uint8_t *client_data_hash = NULL;
    size_t client_data_hash_len = 0;
    const char *rp_id = NULL;
    size_t rp_id_len = 0;
    minicbor_reader_t exclude_list = {0};
    bool have_exclude_list = false;
    bool have_user = false;
    bool have_params = false;
    bool es256 = false;
    pin_param_t pin = {0};
    create_ext_t ext = {0};
    options_t opt = {.up = true};
    uint8_t status;
    size_t n;

    memset(&s_rec, 0, sizeof(s_rec));
    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        uint64_t key;

        TRY(minicbor_get_uint(r, &key));
        status = CTAP2_OK;
        switch (key) {
        case 1:
            TRY(minicbor_get_bytes(r, &client_data_hash, &client_data_hash_len));
            break;
        case 2:
            status = parse_rp(r, &rp_id, &rp_id_len);
            break;
        case 3:
            status = ctap2_parse_user(r, &s_rec);
            have_user = true;
            break;
        case 4:
            status = parse_cred_params(r, &es256);
            have_params = true;
            break;
        case 5:
            exclude_list = *r;
            have_exclude_list = true;
            TRY(minicbor_skip(r));
            break;
        case 6:
            status = parse_create_extensions(r, &ext);
            break;
        case 7:
            status = parse_options(r, &opt);
            break;
        case 8:
            TRY(minicbor_get_bytes(r, &pin.auth, &pin.auth_len));
            pin.present = true;
            break;
        case 9:
            TRY(minicbor_get_uint(r, &pin.protocol));
            pin.have_protocol = true;
            break;
        default:
            TRY(minicbor_skip(r));
            break;
        }
        if (status != CTAP2_OK) {
            return status;
        }
    }

    status = handle_selection_probe(&pin);
    if (status != CTAP2_OK) {
        return status;
    }
    if (!client_data_hash || !rp_id || !have_user || !have_params) {
        return ERR_MISSING_PARAMETER;
    }
    if (client_data_hash_len != HASH_LEN) {
        return ERR_INVALID_LENGTH;
    }
    if (!es256) {
        return ERR_UNSUPPORTED_ALGORITHM;
    }
    if (pin.present) {
        opt.uv = false; /* pinUvAuthParam takes precedence over the uv option */
    }
    if (opt.uv || !opt.up) {
        /* There is no built-in user verification, and presence cannot be waived. */
        return ERR_INVALID_OPTION;
    }
    if (!crypto_sha256((const uint8_t *)rp_id, rp_id_len, s_rec.rp_id_hash)) {
        return ERR_OTHER;
    }
    copy_text(s_rec.rp_id, rp_id, rp_id_len);
    s_rec.cred_protect = ext.cred_protect_present ? ext.cred_protect : CRED_PROTECT_UV_OPTIONAL;

    bool verified;
    status = verify_pin(&pin, client_data_hash, PIN_PERM_MAKE_CREDENTIAL, s_rec.rp_id_hash, &verified);
    if (status != CTAP2_OK) {
        return status;
    }
    /* Once a PIN exists, only non-discoverable credentials may be created without it. */
    if (!verified && opt.rk && client_pin_is_set()) {
        return ERR_PIN_REQUIRED;
    }

    if (have_exclude_list) {
        const uint8_t *match;
        size_t count;

        status = scan_descriptor_list(&exclude_list, s_rec.rp_id_hash, verified, &match, &count);
        if (status != CTAP2_OK) {
            return status;
        }
        if (match) {
            status = ctap2_wait_user_presence("Enregistrer une passkey",rp_id,rp_id_len);
            return status != CTAP2_OK ? status : ERR_CREDENTIAL_EXCLUDED;
        }
    }

    if (opt.rk && !cred_resident_has_room(&s_rec)) {
        return ERR_KEY_STORE_FULL;
    }

    status = ctap2_wait_user_presence("Enregistrer une passkey",rp_id,rp_id_len);
    if (status != CTAP2_OK) {
        return status;
    }
    if (verified) {
        /* A token authorises one user-present operation. */
        client_pin_token_consume();
    }

    psa_key_id_t key;
    if (cred_create(s_rec.rp_id_hash, opt.rk, s_rec.cred_protect, s_rec.cred_id, &key) != ESP_OK) {
        return ERR_OTHER;
    }
    status = put_attestation(w, key, client_data_hash, opt.rk,
                             FLAG_USER_PRESENT | (verified ? FLAG_USER_VERIFIED : 0), &ext);
    psa_destroy_key(key);
    return status;
}

static bool put_hmac_secret(const assert_ctx_t *ctx, const uint8_t *cred_id,
                            uint8_t *out, size_t cap, size_t *out_len)
{
    uint8_t cred_random[CRED_SECRET_LEN];
    uint8_t output[2 * SALT_LEN];
    uint8_t enc[PIN_CIPHERTEXT_MAX];
    minicbor_writer_t w;
    size_t enc_len;
    const hmac_request_t *hmac = &ctx->hmac;

    /* Verified and unverified users get unrelated secrets. */
    bool ok = cred_hmac_secret(cred_id, ctx->rp_id_hash, (ctx->flags & FLAG_USER_VERIFIED) != 0, cred_random) &&
              crypto_hmac_sha256(cred_random, sizeof(cred_random), hmac->salts, SALT_LEN, NULL, 0, output) &&
              (hmac->salts_len == SALT_LEN ||
               crypto_hmac_sha256(cred_random, sizeof(cred_random), hmac->salts + SALT_LEN, SALT_LEN,
                                  NULL, 0, output + SALT_LEN)) &&
              client_pin_encrypt(&hmac->secret, output, hmac->salts_len, enc, &enc_len);
    crypto_wipe(cred_random, sizeof(cred_random));
    crypto_wipe(output, sizeof(output));
    if (!ok) {
        return false;
    }

    minicbor_writer_init(&w, out, cap);
    minicbor_put_map(&w, 1);
    minicbor_put_text(&w, EXT_HMAC_SECRET);
    minicbor_put_bytes(&w, enc, enc_len);
    *out_len = w.len;
    return minicbor_writer_ok(&w);
}

/*
 * Signs and writes one assertion. rec is the credential's resident record,
 * or NULL to omit the user. total of 0 or 1 omits numberOfCredentials.
 */
static uint8_t put_assertion(minicbor_writer_t *w, const assert_ctx_t *ctx, const uint8_t *cred_id,
                             const cred_record_t *rec, size_t total)
{
    uint8_t auth[AUTH_HEADER_LEN + ASSERTION_EXT_MAX];
    uint8_t sig[SIGNATURE_MAX];
    size_t auth_len = AUTH_HEADER_LEN;
    uint8_t flags = ctx->flags;
    psa_key_id_t key;
    uint32_t count;
    size_t sig_len;

    if (!cred_open_key(cred_id, CRED_ID_LEN, ctx->rp_id_hash, &key)) {
        return ERR_NO_CREDENTIALS;
    }
    bool ok = true;
    if (ctx->hmac.present) {
        size_t ext_len = 0;

        ok = put_hmac_secret(ctx, cred_id, auth + AUTH_HEADER_LEN, ASSERTION_EXT_MAX, &ext_len);
        auth_len += ext_len;
        flags |= FLAG_EXTENSION_DATA;
    }
    ok = ok && cred_next_sign_count(&count) == ESP_OK;
    if (ok) {
        put_auth_header(auth, ctx->rp_id_hash, flags, count);
        ok = sign(key, auth, auth_len, ctx->client_data_hash, sig, &sig_len);
    }
    psa_destroy_key(key);
    if (!ok) {
        return ERR_OTHER;
    }

    minicbor_put_map(w, 3 + (rec ? 1 : 0) + (total > 1 ? 1 : 0));
    minicbor_put_uint(w, 1);
    minicbor_put_map(w, 2);
    minicbor_put_text(w, "id");
    minicbor_put_bytes(w, cred_id, CRED_ID_LEN);
    minicbor_put_text(w, "type");
    minicbor_put_text(w, "public-key");
    minicbor_put_uint(w, 2);
    minicbor_put_bytes(w, auth, auth_len);
    minicbor_put_uint(w, 3);
    minicbor_put_bytes(w, sig, sig_len);
    if (rec) {
        /* Names may only be disclosed after user verification. */
        bool name = ctx->details && rec->user_name[0] != '\0';
        bool display_name = ctx->details && rec->user_display_name[0] != '\0';

        minicbor_put_uint(w, 4);
        minicbor_put_map(w, 1 + (name ? 1 : 0) + (display_name ? 1 : 0));
        minicbor_put_text(w, "id");
        minicbor_put_bytes(w, rec->user_id, rec->user_id_len);
        if (name) {
            minicbor_put_text(w, "name");
            minicbor_put_text(w, rec->user_name);
        }
        if (display_name) {
            minicbor_put_text(w, "displayName");
            minicbor_put_text(w, rec->user_display_name);
        }
    }
    if (total > 1) {
        minicbor_put_uint(w, 5);
        minicbor_put_uint(w, total);
    }
    return CTAP2_OK;
}

static void clear_assertion_state(void)
{
    crypto_wipe(&s_assert, sizeof(s_assert));
}

static uint8_t get_assertion(minicbor_reader_t *r, minicbor_writer_t *w)
{
    assert_ctx_t *ctx = &s_assert.ctx;
    const uint8_t *client_data_hash = NULL;
    size_t client_data_hash_len = 0;
    const char *rp_id = NULL;
    size_t rp_id_len = 0;
    minicbor_reader_t allow_list = {0};
    bool have_allow_list = false;
    pin_param_t pin = {0};
    options_t opt = {.up = true};
    uint8_t status;
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        uint64_t key;

        TRY(minicbor_get_uint(r, &key));
        status = CTAP2_OK;
        switch (key) {
        case 1:
            TRY(minicbor_get_text(r, &rp_id, &rp_id_len));
            break;
        case 2:
            TRY(minicbor_get_bytes(r, &client_data_hash, &client_data_hash_len));
            break;
        case 3:
            allow_list = *r;
            have_allow_list = true;
            TRY(minicbor_skip(r));
            break;
        case 4:
            status = parse_assert_extensions(r, &ctx->hmac);
            break;
        case 5:
            status = parse_options(r, &opt);
            break;
        case 6:
            TRY(minicbor_get_bytes(r, &pin.auth, &pin.auth_len));
            pin.present = true;
            break;
        case 7:
            TRY(minicbor_get_uint(r, &pin.protocol));
            pin.have_protocol = true;
            break;
        default:
            TRY(minicbor_skip(r));
            break;
        }
        if (status != CTAP2_OK) {
            return status;
        }
    }

    status = handle_selection_probe(&pin);
    if (status != CTAP2_OK) {
        return status;
    }
    if (!rp_id || !client_data_hash) {
        return ERR_MISSING_PARAMETER;
    }
    if (client_data_hash_len != HASH_LEN) {
        return ERR_INVALID_LENGTH;
    }
    if (pin.present) {
        opt.uv = false; /* pinUvAuthParam takes precedence over the uv option */
    }
    if (opt.uv || !opt.up) {
        return ERR_INVALID_OPTION;
    }
    if (opt.rk || (ctx->hmac.present && !opt.up)) {
        return ERR_UNSUPPORTED_OPTION;
    }
    if (!crypto_sha256((const uint8_t *)rp_id, rp_id_len, ctx->rp_id_hash)) {
        return ERR_OTHER;
    }
    memcpy(ctx->client_data_hash, client_data_hash, HASH_LEN);

    bool verified;
    status = verify_pin(&pin, client_data_hash, PIN_PERM_GET_ASSERTION, ctx->rp_id_hash, &verified);
    if (status != CTAP2_OK) {
        return status;
    }

    const uint8_t *cred_id = NULL;
    const cred_record_t *rec = NULL;
    size_t allowed = 0;
    size_t total = 1;

    if (have_allow_list) {
        status = scan_descriptor_list(&allow_list, ctx->rp_id_hash, verified, &cred_id, &allowed);
        if (status != CTAP2_OK) {
            return status;
        }
    }
    if (allowed > 0) {
        if (!cred_id) {
            return ERR_NO_CREDENTIALS;
        }
        if (cred_resident_slot(cred_id, &s_rec) >= 0) {
            rec = &s_rec;
        }
    } else {
        total = cred_resident_find(ctx->rp_id_hash, verified, s_assert.slots);
        if (total == 0) {
            return ERR_NO_CREDENTIALS;
        }
        if (!cred_resident_load(s_assert.slots[0], &s_rec)) {
            return ERR_OTHER;
        }
        cred_id = s_rec.cred_id;
        rec = &s_rec;
    }

    ctx->flags = verified ? FLAG_USER_VERIFIED : 0;
    if (opt.up) {
        status = ctap2_wait_user_presence("Connexion",rp_id,rp_id_len);
        if (status != CTAP2_OK) {
            return status;
        }
        ctx->flags |= FLAG_USER_PRESENT;
        if (verified) {
            /* A token authorises one user-present operation. */
            client_pin_token_consume();
        }
    }

    /* Names help the platform show an account picker; they need user verification. */
    ctx->details = verified && total > 1;
    status = put_assertion(w, ctx, cred_id, rec, total);
    if (status == CTAP2_OK && total > 1) {
        s_assert.count = total;
        s_assert.next = 1;
        s_assert.deadline_us = esp_timer_get_time() + NEXT_ASSERTION_TIMEOUT_US;
        s_assert.channel = ctaphid_active_channel();
    }
    return status;
}

static uint8_t get_next_assertion(minicbor_writer_t *w)
{
    /* Only the channel that ran authenticatorGetAssertion may continue it. */
    if (s_assert.next >= s_assert.count || esp_timer_get_time() > s_assert.deadline_us ||
            s_assert.channel != ctaphid_active_channel()) {
        clear_assertion_state();
        return ERR_NOT_ALLOWED;
    }
    if (!cred_resident_load(s_assert.slots[s_assert.next], &s_rec)) {
        clear_assertion_state();
        return ERR_OTHER;
    }
    s_assert.next++;
    s_assert.deadline_us = esp_timer_get_time() + NEXT_ASSERTION_TIMEOUT_US;
    uint8_t status = put_assertion(w, &s_assert.ctx, s_rec.cred_id, &s_rec, 0);
    if (status != CTAP2_OK || s_assert.next >= s_assert.count) {
        /* Nothing more to return: drop the request's secrets now. */
        clear_assertion_state();
    }
    return status;
}

static uint8_t get_info(minicbor_writer_t *w)
{
    minicbor_put_map(w, 11);

    minicbor_put_uint(w, 1); /* versions */
    minicbor_put_array(w, 2);
    minicbor_put_text(w, "FIDO_2_0");
    minicbor_put_text(w, "FIDO_2_1");

    minicbor_put_uint(w, 2); /* extensions */
    minicbor_put_array(w, 2);
    minicbor_put_text(w, EXT_CRED_PROTECT);
    minicbor_put_text(w, EXT_HMAC_SECRET);

    minicbor_put_uint(w, 3); /* aaguid */
    minicbor_put_bytes(w, s_aaguid, sizeof(s_aaguid));

    minicbor_put_uint(w, 4); /* options, in canonical key order */
    minicbor_put_map(w, 6);
    minicbor_put_text(w, "rk");
    minicbor_put_bool(w, true);
    minicbor_put_text(w, "up");
    minicbor_put_bool(w, true);
    minicbor_put_text(w, "credMgmt");
    minicbor_put_bool(w, true);
    minicbor_put_text(w, "clientPin");
    minicbor_put_bool(w, client_pin_is_set());
    minicbor_put_text(w, "pinUvAuthToken");
    minicbor_put_bool(w, true);
    minicbor_put_text(w, "makeCredUvNotRqd");
    minicbor_put_bool(w, true);

    minicbor_put_uint(w, 5); /* maxMsgSize */
    minicbor_put_uint(w, CTAPHID_MAX_MESSAGE_SIZE);

    minicbor_put_uint(w, 6); /* pinUvAuthProtocols, preferred first */
    minicbor_put_array(w, 2);
    minicbor_put_uint(w, PIN_PROTOCOL_2);
    minicbor_put_uint(w, PIN_PROTOCOL_1);

    minicbor_put_uint(w, 8); /* maxCredentialIdLength */
    minicbor_put_uint(w, CRED_ID_LEN);

    minicbor_put_uint(w, 9); /* transports */
    minicbor_put_array(w, 1);
    minicbor_put_text(w, "usb");

    minicbor_put_uint(w, 10); /* algorithms */
    minicbor_put_array(w, 1);
    minicbor_put_map(w, 2);
    minicbor_put_text(w, "alg");
    minicbor_put_int(w, COSE_ALG_ES256);
    minicbor_put_text(w, "type");
    minicbor_put_text(w, "public-key");

    minicbor_put_uint(w, 13); /* minPINLength */
    minicbor_put_uint(w, PIN_MIN_CODE_POINTS);

    minicbor_put_uint(w, 20); /* remainingDiscoverableCredentials */
    minicbor_put_uint(w, CRED_MAX_RESIDENT - cred_resident_count());
    return CTAP2_OK;
}

static uint8_t reset(void)
{
    /* Only accepted shortly after power-up. */
    if (esp_timer_get_time() > RESET_WINDOW_US) {
        return ERR_NOT_ALLOWED;
    }
    uint8_t status = ctap2_wait_user_presence("EFFACER TOUTES LES PASSKEYS",NULL,0);
    if (status != CTAP2_OK) {
        return status;
    }
    /* The PIN state is renewed even if erasing failed, so no old token survives. */
    esp_err_t store = cred_store_reset();
    esp_err_t pin = client_pin_reset();
    if (store != ESP_OK || pin != ESP_OK) {
        return ERR_OTHER;
    }
    ESP_LOGW(TAG, "all credentials erased");
    return CTAP2_OK;
}

esp_err_t ctap2_init(void)
{
    s_scratch = heap_caps_calloc(1, sizeof(*s_scratch), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_scratch) return ESP_ERR_NO_MEM;
    esp_err_t err = cred_mgmt_init();
    if (err != ESP_OK) return err;
    const gpio_config_t button = {
        .pin_bit_mask = BIT64(CONFIG_PASSKEY_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };

    return gpio_config(&button);
}

size_t ctap2_handle(const uint8_t *req, size_t req_len, uint8_t *resp, size_t resp_cap)
{
    minicbor_reader_t r;
    minicbor_writer_t w;
    uint8_t status;

    if (!req || !req_len || !resp || !resp_cap) return 0;
    minicbor_reader_init(&r, req + 1, req_len - 1);
    minicbor_writer_init(&w, resp + 1, resp_cap - 1);
    s_touch_requested = false;
    s_touch_was_goal = false;

    /* Any other command ends a pending enumeration. */
    if (req[0] != CMD_GET_NEXT_ASSERTION) {
        clear_assertion_state();
    }
    if (req[0] != CMD_CREDENTIAL_MANAGEMENT) {
        cred_mgmt_clear_state();
    }

    switch (req[0]) {
    case CMD_MAKE_CREDENTIAL:
        status = make_credential(&r, &w);
        break;
    case CMD_GET_ASSERTION:
        status = get_assertion(&r, &w);
        if (status != CTAP2_OK || s_assert.count == 0) {
            clear_assertion_state();
        }
        break;
    case CMD_GET_INFO:
        status = get_info(&w);
        break;
    case CMD_CLIENT_PIN:
        status = client_pin_command(&r, &w);
        break;
    case CMD_RESET:
        status = reset();
        break;
    case CMD_GET_NEXT_ASSERTION:
        status = get_next_assertion(&w);
        break;
    case CMD_CREDENTIAL_MANAGEMENT:
        status = cred_mgmt_command(&r, &w);
        if (status != CTAP2_OK) {
            cred_mgmt_clear_state();
        }
        break;
    case CMD_SELECTION:
        status = ctap2_wait_user_presence("Selection de la cle",NULL,0);
        break;
    default:
        status = ERR_INVALID_COMMAND;
        break;
    }

    if (status == CTAP2_OK && !minicbor_writer_ok(&w)) {
        status = ERR_OTHER;
    }
    /* The LED reports button-driven commands and rejected PINs only. */
    if (s_touch_requested) {
        status_led_set(status == CTAP2_OK || s_touch_was_goal ? STATUS_LED_SUCCESS : STATUS_LED_DENIED);
    } else if (status == ERR_PIN_INVALID || status == ERR_PIN_BLOCKED || status == ERR_PIN_AUTH_BLOCKED) {
        status_led_set(STATUS_LED_DENIED);
    }
    resp[0] = status;
    return status == CTAP2_OK ? 1 + w.len : 1;
}
