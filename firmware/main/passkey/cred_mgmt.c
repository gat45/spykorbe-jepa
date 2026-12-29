#include "cred_mgmt.h"

#include <stdbool.h>
#include <string.h>

#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "psa/crypto.h"

#include "client_pin.h"
#include "cred_store.h"
#include "ctap2_common.h"
#include "ctaphid.h"

#define SUB_GET_METADATA 1
#define SUB_RPS_BEGIN 2
#define SUB_RPS_NEXT 3
#define SUB_CREDS_BEGIN 4
#define SUB_CREDS_NEXT 5
#define SUB_DELETE 6
#define SUB_UPDATE_USER 7

#define HASH_LEN 32
#define ENUMERATION_TIMEOUT_US (30 * 1000 * 1000)

typedef struct {
    uint64_t subcommand;
    bool have_subcommand;
    const uint8_t *params; /* subCommandParams as sent, which is what the platform authenticates */
    size_t params_len;
    const uint8_t *rp_id_hash;
    const uint8_t *cred_id;
    size_t cred_id_len;
    bool have_user;
    uint64_t protocol;
    bool have_protocol;
    const uint8_t *auth;
    size_t auth_len;
} request_t;

static struct {
    uint8_t subcommand; /* the GetNext subcommand that continues it, or 0 */
    uint8_t slots[CRED_MAX_RESIDENT];
    size_t count;
    size_t next;
    int64_t deadline_us; /* for the whole enumeration */
    uint32_t channel;
    uint32_t token_generation;
    bool rp_scoped;
    uint8_t rp_id_hash[HASH_LEN];
} s_enum;

/* Requests are handled one at a time on the CTAP task, so these can be static. */
static struct {
    cred_record_t rec, user;
    uint8_t rp_hashes[CRED_MAX_RESIDENT][HASH_LEN];
} *s_scratch;
#define s_rec (s_scratch->rec)
#define s_user (s_scratch->user)
#define s_rp_hashes (s_scratch->rp_hashes)
esp_err_t cred_mgmt_init(void)
{
    s_scratch = heap_caps_calloc(1, sizeof(*s_scratch), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return s_scratch ? ESP_OK : ESP_ERR_NO_MEM;
}

void cred_mgmt_clear_state(void)
{
    memset(&s_enum, 0, sizeof(s_enum));
}

static void start_enumeration(uint8_t next_subcommand, size_t count, const uint8_t *rp_id_hash)
{
    s_enum.token_generation = client_pin_token_generation();
    s_enum.rp_scoped = rp_id_hash != NULL;
    if (rp_id_hash) {
        memcpy(s_enum.rp_id_hash, rp_id_hash, HASH_LEN);
    }
    s_enum.subcommand = next_subcommand;
    s_enum.count = count;
    s_enum.next = 1;
    s_enum.deadline_us = esp_timer_get_time() + ENUMERATION_TIMEOUT_US;
    s_enum.channel = ctaphid_active_channel();
}

/* The token that started the enumeration must still be the live one and still permit it. */
static bool enumeration_authorised(void)
{
    if (s_enum.token_generation != client_pin_token_generation()) {
        return false;
    }
    if (s_enum.rp_scoped) {
        return client_pin_token_permits(PIN_PERM_CRED_MGMT, s_enum.rp_id_hash, PIN_RP_MATCH);
    }
    return client_pin_token_permits(PIN_PERM_CRED_MGMT, NULL, PIN_RP_UNBOUND_ONLY);
}

static uint8_t next_record(uint8_t subcommand)
{
    if (s_enum.subcommand != subcommand || s_enum.next >= s_enum.count ||
            esp_timer_get_time() > s_enum.deadline_us || s_enum.channel != ctaphid_active_channel() ||
            !enumeration_authorised()) {
        cred_mgmt_clear_state();
        return ERR_NOT_ALLOWED;
    }
    if (!cred_resident_load(s_enum.slots[s_enum.next], &s_rec)) {
        cred_mgmt_clear_state();
        return ERR_OTHER;
    }
    s_enum.next++;
    return CTAP2_OK;
}

static uint8_t parse_descriptor(minicbor_reader_t *r, request_t *req)
{
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        const char *key;
        size_t key_len;

        TRY(minicbor_get_text(r, &key, &key_len));
        if (minicbor_text_equals(key, key_len, "id")) {
            TRY(minicbor_get_bytes(r, &req->cred_id, &req->cred_id_len));
        } else {
            TRY(minicbor_skip(r));
        }
    }
    return req->cred_id ? CTAP2_OK : ERR_MISSING_PARAMETER;
}

static uint8_t parse_params(minicbor_reader_t *r, request_t *req)
{
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        uint64_t key;
        uint8_t status = CTAP2_OK;
        size_t len;

        TRY(minicbor_get_uint(r, &key));
        switch (key) {
        case 1:
            TRY(minicbor_get_bytes(r, &req->rp_id_hash, &len));
            if (len != HASH_LEN) {
                return ERR_INVALID_LENGTH;
            }
            break;
        case 2:
            status = parse_descriptor(r, req);
            break;
        case 3:
            memset(&s_user, 0, sizeof(s_user));
            status = ctap2_parse_user(r, &s_user);
            req->have_user = status == CTAP2_OK;
            break;
        default:
            TRY(minicbor_skip(r));
            break;
        }
        if (status != CTAP2_OK) {
            return status;
        }
    }
    return CTAP2_OK;
}

/* pinUvAuthParam covers the subcommand byte, then subCommandParams if any. */
static uint8_t authenticate(const request_t *req)
{
    uint8_t subcommand = (uint8_t)req->subcommand;

    if (!req->auth) {
        return ERR_PIN_REQUIRED;
    }
    if (!req->have_protocol) {
        return ERR_MISSING_PARAMETER;
    }
    if (!client_pin_protocol_supported(req->protocol)) {
        return ERR_INVALID_PARAMETER;
    }
    if (!client_pin_verify_token(req->protocol, &subcommand, 1, req->params, req->params_len,
                                 req->auth, req->auth_len)) {
        return ERR_PIN_AUTH_INVALID;
    }
    return CTAP2_OK;
}

static uint8_t get_metadata(minicbor_writer_t *w)
{
    size_t count = cred_resident_count();

    if (!client_pin_token_permits(PIN_PERM_CRED_MGMT, NULL, PIN_RP_UNBOUND_ONLY)) {
        return ERR_PIN_AUTH_INVALID;
    }
    minicbor_put_map(w, 2);
    minicbor_put_uint(w, 1); /* existingResidentCredentialsCount */
    minicbor_put_uint(w, count);
    minicbor_put_uint(w, 2); /* maxPossibleRemainingResidentCredentialsCount */
    minicbor_put_uint(w, CRED_MAX_RESIDENT - count);
    return CTAP2_OK;
}

/* Writes the relying party in s_rec. total of 0 omits totalRPs. */
static void put_rp(minicbor_writer_t *w, size_t total)
{
    minicbor_put_map(w, total ? 3 : 2);
    minicbor_put_uint(w, 3); /* rp */
    minicbor_put_map(w, 1);
    minicbor_put_text(w, "id");
    minicbor_put_text(w, s_rec.rp_id);
    minicbor_put_uint(w, 4); /* rpIDHash */
    minicbor_put_bytes(w, s_rec.rp_id_hash, HASH_LEN);
    if (total) {
        minicbor_put_uint(w, 5); /* totalRPs */
        minicbor_put_uint(w, total);
    }
}

static uint8_t rps_begin(minicbor_writer_t *w)
{
    size_t count = 0;

    if (!client_pin_token_permits(PIN_PERM_CRED_MGMT, NULL, PIN_RP_UNBOUND_ONLY)) {
        return ERR_PIN_AUTH_INVALID;
    }
    /* One slot per relying party. */
    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        bool duplicate = false;

        if (!cred_resident_load(slot, &s_rec)) {
            continue;
        }
        for (size_t i = 0; i < count && !duplicate; i++) {
            duplicate = memcmp(s_rp_hashes[i], s_rec.rp_id_hash, HASH_LEN) == 0;
        }
        if (!duplicate) {
            memcpy(s_rp_hashes[count], s_rec.rp_id_hash, HASH_LEN);
            s_enum.slots[count++] = slot;
        }
    }
    if (count == 0 || !cred_resident_load(s_enum.slots[0], &s_rec)) {
        return ERR_NO_CREDENTIALS;
    }
    put_rp(w, count);
    start_enumeration(SUB_RPS_NEXT, count, NULL);
    return CTAP2_OK;
}

/* Writes the credential in s_rec. total of 0 omits totalCredentials. */
static uint8_t put_credential(minicbor_writer_t *w, size_t total)
{
    uint8_t public_key[COSE_PUBLIC_KEY_LEN];
    psa_key_id_t key;
    size_t n;
    bool name = s_rec.user_name[0] != '\0';
    bool display_name = s_rec.user_display_name[0] != '\0';

    if (!cred_open_key(s_rec.cred_id, CRED_ID_LEN, s_rec.rp_id_hash, &key)) {
        return ERR_OTHER;
    }
    psa_status_t exported = psa_export_public_key(key, public_key, sizeof(public_key), &n);
    psa_destroy_key(key);
    if (exported != PSA_SUCCESS || n != sizeof(public_key)) {
        return ERR_OTHER;
    }

    minicbor_put_map(w, total ? 5 : 4);
    minicbor_put_uint(w, 6); /* user */
    minicbor_put_map(w, 1 + (name ? 1 : 0) + (display_name ? 1 : 0));
    minicbor_put_text(w, "id");
    minicbor_put_bytes(w, s_rec.user_id, s_rec.user_id_len);
    if (name) {
        minicbor_put_text(w, "name");
        minicbor_put_text(w, s_rec.user_name);
    }
    if (display_name) {
        minicbor_put_text(w, "displayName");
        minicbor_put_text(w, s_rec.user_display_name);
    }
    minicbor_put_uint(w, 7); /* credentialID */
    minicbor_put_map(w, 2);
    minicbor_put_text(w, "id");
    minicbor_put_bytes(w, s_rec.cred_id, CRED_ID_LEN);
    minicbor_put_text(w, "type");
    minicbor_put_text(w, "public-key");
    minicbor_put_uint(w, 8); /* publicKey */
    ctap2_put_cose_key(w, public_key);
    if (total) {
        minicbor_put_uint(w, 9); /* totalCredentials */
        minicbor_put_uint(w, total);
    }
    minicbor_put_uint(w, 10); /* credProtect */
    minicbor_put_uint(w, s_rec.cred_protect);
    return CTAP2_OK;
}

static uint8_t creds_begin(const request_t *req, minicbor_writer_t *w)
{
    if (!req->rp_id_hash) {
        return ERR_MISSING_PARAMETER;
    }
    if (!client_pin_token_permits(PIN_PERM_CRED_MGMT, req->rp_id_hash, PIN_RP_MATCH)) {
        return ERR_PIN_AUTH_INVALID;
    }
    size_t count = cred_resident_find(req->rp_id_hash, true, s_enum.slots);
    if (count == 0 || !cred_resident_load(s_enum.slots[0], &s_rec)) {
        return ERR_NO_CREDENTIALS;
    }
    uint8_t status = put_credential(w, count);
    if (status == CTAP2_OK) {
        start_enumeration(SUB_CREDS_NEXT, count, req->rp_id_hash);
    }
    return status;
}

static uint8_t find_credential(const request_t *req, int *slot)
{
    if (!req->cred_id) {
        return ERR_MISSING_PARAMETER;
    }
    *slot = req->cred_id_len == CRED_ID_LEN ? cred_resident_slot(req->cred_id, &s_rec) : -1;
    if (*slot < 0) {
        return ERR_NO_CREDENTIALS;
    }
    if (!client_pin_token_permits(PIN_PERM_CRED_MGMT, s_rec.rp_id_hash, PIN_RP_MATCH)) {
        return ERR_PIN_AUTH_INVALID;
    }
    return CTAP2_OK;
}

static uint8_t delete_credential(const request_t *req)
{
    int slot;
    uint8_t status = find_credential(req, &slot);

    if (status != CTAP2_OK) {
        return status;
    }
    return cred_resident_erase((uint8_t)slot) == ESP_OK ? CTAP2_OK : ERR_OTHER;
}

static uint8_t update_user(const request_t *req)
{
    int slot;

    if (!req->have_user) {
        return ERR_MISSING_PARAMETER;
    }
    uint8_t status = find_credential(req, &slot);
    if (status != CTAP2_OK) {
        return status;
    }
    /* Only the names can change: the user ID identifies the account. */
    if (s_user.user_id_len != s_rec.user_id_len ||
            memcmp(s_user.user_id, s_rec.user_id, s_rec.user_id_len) != 0) {
        return ERR_INVALID_PARAMETER;
    }
    memcpy(s_rec.user_name, s_user.user_name, sizeof(s_rec.user_name));
    memcpy(s_rec.user_display_name, s_user.user_display_name, sizeof(s_rec.user_display_name));
    return cred_resident_write((uint8_t)slot, &s_rec) == ESP_OK ? CTAP2_OK : ERR_OTHER;
}

uint8_t cred_mgmt_command(minicbor_reader_t *r, minicbor_writer_t *w)
{
    request_t req = {0};
    uint8_t status;
    size_t n;

    TRY(minicbor_get_map(r, &n));
    for (size_t i = 0; i < n; i++) {
        uint64_t key;

        TRY(minicbor_get_uint(r, &key));
        status = CTAP2_OK;
        switch (key) {
        case 1:
            TRY(minicbor_get_uint(r, &req.subcommand));
            req.have_subcommand = true;
            break;
        case 2:
            req.params = r->p;
            status = parse_params(r, &req);
            req.params_len = (size_t)(r->p - req.params);
            break;
        case 3:
            TRY(minicbor_get_uint(r, &req.protocol));
            req.have_protocol = true;
            break;
        case 4:
            TRY(minicbor_get_bytes(r, &req.auth, &req.auth_len));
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

    /* The GetNext subcommands continue an authenticated enumeration and carry no pinUvAuthParam. */
    if (req.subcommand == SUB_RPS_NEXT || req.subcommand == SUB_CREDS_NEXT) {
        status = next_record((uint8_t)req.subcommand);
        if (status != CTAP2_OK) {
            return status;
        }
        if (req.subcommand == SUB_RPS_NEXT) {
            put_rp(w, 0);
            return CTAP2_OK;
        }
        return put_credential(w, 0);
    }

    cred_mgmt_clear_state();
    if (req.subcommand < SUB_GET_METADATA || req.subcommand > SUB_UPDATE_USER) {
        return ERR_INVALID_SUBCOMMAND;
    }
    if (req.subcommand == SUB_GET_METADATA || req.subcommand == SUB_RPS_BEGIN) {
        /* These take no parameters, so only the subcommand byte is authenticated. */
        req.params = NULL;
        req.params_len = 0;
    } else if (!req.params) {
        return req.auth ? ERR_MISSING_PARAMETER : ERR_PIN_REQUIRED;
    }
    status = authenticate(&req);
    if (status != CTAP2_OK) {
        return status;
    }

    switch (req.subcommand) {
    case SUB_GET_METADATA:
        return get_metadata(w);
    case SUB_RPS_BEGIN:
        status = rps_begin(w);
        break;
    case SUB_CREDS_BEGIN:
        status = creds_begin(&req, w);
        break;
    case SUB_DELETE:
        return delete_credential(&req);
    default:
        return update_user(&req);
    }
    if (status != CTAP2_OK) {
        cred_mgmt_clear_state();
    }
    return status;
}
