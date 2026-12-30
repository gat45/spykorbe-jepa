#include "cred_store.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "nvs.h"
#include "secure_store.h"
#include "esp_heap_caps.h"
#include <stdlib.h>

#include "crypto_util.h"

#define NVS_NAMESPACE "fido"
#define KEY_MASTER "master"
#define KEY_SIGN_COUNT "sign_count"
#define MASTER_LEN 32
#define LABEL_LEN 3
#define LABEL_KEY "key"
#define LABEL_RESIDENT_TAG "rtg"
#define LABEL_SECRET_UV "hsu"
#define LABEL_SECRET_NO_UV "hsn"
#define CREATE_ATTEMPTS 4
/* Size of a record written before cred_protect was added. */
#define RECORD_V1_LEN offsetof(cred_record_t, cred_protect)

/* Indexed by credProtect level - 1. */
static const char *const s_tag_labels[] = {"tag", "tg2", "tg3"};

/* RAM index of the stored records, so lookups do not read flash. */
typedef struct {
    bool used;
    bool unreadable; /* flash could not be read: occupied, but not usable until it can */
    uint8_t protect;
    uint32_t seq;
    uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN];
    uint8_t cred_id[CRED_ID_LEN];
} index_entry_t;

static nvs_handle_t s_nvs;
static psa_key_id_t s_master;
/* Scratch record for scans. All callers run on the CTAP task. */
static cred_record_t *s_scan_ptr;
#define s_scan (*s_scan_ptr)
static index_entry_t *s_index;

static void index_rebuild(void);
static int index_find(const uint8_t cred_id[CRED_ID_LEN]);

static esp_err_t import_master(const uint8_t master[MASTER_LEN])
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t key;

    psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&attr, MASTER_LEN * 8);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attr, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    if (psa_import_key(&attr, master, MASTER_LEN, &key) != PSA_SUCCESS) {
        return ESP_FAIL;
    }
    if (s_master) {
        psa_destroy_key(s_master);
    }
    s_master = key;
    return ESP_OK;
}

static esp_err_t create_master(void)
{
    uint8_t master[MASTER_LEN];
    esp_err_t err = ESP_FAIL;

    if (crypto_random(master, sizeof(master))) {
        err = passkey_set_blob(s_nvs, KEY_MASTER, master, sizeof(master));
        if (err == ESP_OK) {
            err = nvs_commit(s_nvs);
        }
        if (err == ESP_OK) {
            err = import_master(master);
        }
    }
    crypto_wipe(master, sizeof(master));
    return err;
}

/* HMAC-SHA256(master, label || nonce || rp_id_hash) */
static bool derive(const char *label, const uint8_t *nonce, const uint8_t *rp_id_hash, uint8_t out[32])
{
    uint8_t input[LABEL_LEN + CRED_NONCE_LEN + CRED_RP_ID_HASH_LEN];
    size_t len;

    memcpy(input, label, LABEL_LEN);
    memcpy(input + LABEL_LEN, nonce, CRED_NONCE_LEN);
    memcpy(input + LABEL_LEN + CRED_NONCE_LEN, rp_id_hash, CRED_RP_ID_HASH_LEN);
    return psa_mac_compute(s_master, PSA_ALG_HMAC(PSA_ALG_SHA_256), input, sizeof(input),
                           out, 32, &len) == PSA_SUCCESS && len == 32;
}

static bool import_signing_key(const uint8_t *nonce, const uint8_t *rp_id_hash, psa_key_id_t *key)
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    uint8_t scalar[32];
    bool ok = false;

    if (derive(LABEL_KEY, nonce, rp_id_hash, scalar)) {
        psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
        psa_set_key_bits(&attr, 256);
        psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_HASH);
        psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
        /* Fails for the rare derived value that is not a valid P-256 scalar. */
        ok = psa_import_key(&attr, scalar, sizeof(scalar), key) == PSA_SUCCESS;
    }
    crypto_wipe(scalar, sizeof(scalar));
    return ok;
}

static bool tag_matches(const char *label, const uint8_t *cred_id, const uint8_t *rp_id_hash)
{
    uint8_t tag[32];

    return derive(label, cred_id, rp_id_hash, tag) &&
           crypto_equal(tag, cred_id + CRED_NONCE_LEN, CRED_TAG_LEN);
}

static bool valid_protect(uint8_t protect)
{
    return protect >= CRED_PROTECT_UV_OPTIONAL && protect <= CRED_PROTECT_UV_REQUIRED;
}

esp_err_t cred_store_init(void)
{
    uint8_t master[MASTER_LEN];
    size_t len = sizeof(master);
    if (s_index) return ESP_ERR_INVALID_STATE;
    s_index = heap_caps_calloc(CRED_MAX_RESIDENT, sizeof(*s_index), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    s_scan_ptr = heap_caps_calloc(1, sizeof(*s_scan_ptr), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_index || !s_scan_ptr) return ESP_ERR_NO_MEM;

    if (psa_crypto_init() != PSA_SUCCESS) {
        return ESP_FAIL;
    }
    esp_err_t err = nvs_open_from_partition("fido_nvs", passkey_namespace(), NVS_READWRITE, &s_nvs);
    if (err != ESP_OK) {
        return err;
    }

    err = passkey_get_blob(s_nvs, KEY_MASTER, master, &len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = create_master();
    } else if (err == ESP_OK) {
        err = len == sizeof(master) ? import_master(master) : ESP_ERR_INVALID_SIZE;
    }
    crypto_wipe(master, sizeof(master));
    index_rebuild();
    return err;
}

esp_err_t cred_store_reset(void)
{
    esp_err_t err = nvs_erase_all(s_nvs);

    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err == ESP_OK) {
        err = create_master();
    }
    if (err != ESP_OK && s_master) {
        /* Never keep issuing credentials under a master secret that may be gone from flash. */
        psa_destroy_key(s_master);
        s_master = 0;
    }
    index_rebuild();
    return err;
}

esp_err_t cred_create(const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN], bool resident, uint8_t protect,
                      uint8_t cred_id[CRED_ID_LEN], psa_key_id_t *key)
{
    uint8_t tag[32];

    if (!valid_protect(protect)) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *label = resident ? LABEL_RESIDENT_TAG : s_tag_labels[protect - 1];

    for (int i = 0; i < CREATE_ATTEMPTS; i++) {
        if (!crypto_random(cred_id, CRED_NONCE_LEN) || !derive(label, cred_id, rp_id_hash, tag)) {
            return ESP_FAIL;
        }
        memcpy(cred_id + CRED_NONCE_LEN, tag, CRED_TAG_LEN);
        if (import_signing_key(cred_id, rp_id_hash, key)) {
            return ESP_OK;
        }
    }
    return ESP_FAIL;
}

bool cred_lookup(const uint8_t *cred_id, size_t len, const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN],
                 cred_info_t *info)
{
    if (len != CRED_ID_LEN) {
        return false;
    }
    for (uint8_t level = CRED_PROTECT_UV_OPTIONAL; level <= CRED_PROTECT_UV_REQUIRED; level++) {
        if (tag_matches(s_tag_labels[level - 1], cred_id, rp_id_hash)) {
            info->resident = false;
            info->protect = level;
            return true;
        }
    }
    int slot = tag_matches(LABEL_RESIDENT_TAG, cred_id, rp_id_hash) ? index_find(cred_id) : -1;
    if (slot >= 0) {
        info->resident = true;
        info->protect = s_index[slot].protect;
        return true;
    }
    return false;
}

bool cred_open_key(const uint8_t *cred_id, size_t len, const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN],
                   psa_key_id_t *key)
{
    cred_info_t info;

    return cred_lookup(cred_id, len, rp_id_hash, &info) && import_signing_key(cred_id, rp_id_hash, key);
}

bool cred_hmac_secret(const uint8_t cred_id[CRED_ID_LEN], const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN],
                      bool user_verified, uint8_t out[CRED_SECRET_LEN])
{
    return derive(user_verified ? LABEL_SECRET_UV : LABEL_SECRET_NO_UV, cred_id, rp_id_hash, out);
}

static void slot_key(char key[8], unsigned slot)
{
    snprintf(key, 8, "cred%02u", slot);
}

typedef enum {
    SLOT_EMPTY, /* nothing stored, or nothing usable */
    SLOT_VALID,
    SLOT_UNREADABLE,
} slot_state_t;

static bool record_valid(const cred_record_t *rec)
{
    return rec->user_id_len > 0 && rec->user_id_len <= CRED_USER_ID_MAX && valid_protect(rec->cred_protect);
}

static slot_state_t read_slot(uint8_t slot, cred_record_t *rec)
{
    char key[8];
    size_t len = sizeof(*rec);

    slot_key(key, slot);
    memset(rec, 0, sizeof(*rec));
    esp_err_t err = passkey_get_blob(s_nvs, key, rec, &len);
    if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) {
        return SLOT_EMPTY;
    }
    if (err != ESP_OK) {
        return SLOT_UNREADABLE;
    }
    if (len != sizeof(*rec) && len != RECORD_V1_LEN) {
        return SLOT_EMPTY;
    }
    if (len == RECORD_V1_LEN) {
        rec->cred_protect = CRED_PROTECT_UV_OPTIONAL;
    }
    rec->rp_id[CRED_TEXT_MAX] = '\0';
    rec->user_name[CRED_TEXT_MAX] = '\0';
    rec->user_display_name[CRED_TEXT_MAX] = '\0';
    return record_valid(rec) ? SLOT_VALID : SLOT_EMPTY;
}

static void index_set(uint8_t slot, const cred_record_t *rec)
{
    index_entry_t *entry = &s_index[slot];

    entry->used = true;
    entry->unreadable = false;
    entry->protect = rec->cred_protect;
    entry->seq = rec->seq;
    memcpy(entry->rp_id_hash, rec->rp_id_hash, CRED_RP_ID_HASH_LEN);
    memcpy(entry->cred_id, rec->cred_id, CRED_ID_LEN);
}

static void index_refresh(uint8_t slot)
{
    slot_state_t state = read_slot(slot, &s_scan);

    if (state == SLOT_VALID) {
        index_set(slot, &s_scan);
    } else {
        memset(&s_index[slot], 0, sizeof(s_index[slot]));
        s_index[slot].unreadable = state == SLOT_UNREADABLE;
    }
}

static void index_rebuild(void)
{
    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        index_refresh((uint8_t)slot);
    }
}

/* Gives slots that could not be read another chance. Returns how many are still unreadable. */
static size_t index_retry_unreadable(void)
{
    size_t left = 0;

    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        if (s_index[slot].unreadable) {
            index_refresh((uint8_t)slot);
            left += s_index[slot].unreadable ? 1 : 0;
        }
    }
    return left;
}

static int index_find(const uint8_t cred_id[CRED_ID_LEN])
{
    index_retry_unreadable();
    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        if (s_index[slot].used && memcmp(s_index[slot].cred_id, cred_id, CRED_ID_LEN) == 0) {
            return slot;
        }
    }
    return -1;
}

bool cred_resident_load(uint8_t slot, cred_record_t *rec)
{
    if (slot >= CRED_MAX_RESIDENT || !s_index[slot].used) {
        return false;
    }
    if (read_slot(slot, rec) == SLOT_VALID && memcmp(rec->cred_id, s_index[slot].cred_id, CRED_ID_LEN) == 0) {
        return true;
    }
    /* Flash disagrees with the index: flash wins. */
    index_refresh(slot);
    return false;
}

esp_err_t cred_resident_write(uint8_t slot, const cred_record_t *rec)
{
    char key[8];

    if (slot >= CRED_MAX_RESIDENT || !record_valid(rec)) {
        return ESP_ERR_INVALID_ARG;
    }
    slot_key(key, slot);
    esp_err_t err = passkey_set_blob(s_nvs, key, rec, sizeof(*rec));
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err == ESP_OK) {
        index_set(slot, rec);
    } else {
        /* The slot may hold the old record, the new one or nothing. */
        index_refresh(slot);
    }
    return err;
}

esp_err_t cred_resident_erase(uint8_t slot)
{
    char key[8];

    if (slot >= CRED_MAX_RESIDENT) {
        return ESP_ERR_INVALID_ARG;
    }
    slot_key(key, slot);
    esp_err_t err = nvs_erase_key(s_nvs, key);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    index_refresh(slot);
    return err;
}

/* The slot already holding this relying party and user, else a free one, else -1. */
static int choose_slot(const cred_record_t *rec, uint32_t *max_seq_out)
{
    int target = -1;
    int free_slot = -1;
    uint32_t max_seq = 0;

    *max_seq_out = 0;
    /* An unreadable slot may hold this very user's credential or the newest one: store nothing. */
    if (index_retry_unreadable() > 0) {
        return -1;
    }
    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        const index_entry_t *entry = &s_index[slot];

        if (!entry->used) {
            if (free_slot < 0) {
                free_slot = slot;
            }
            continue;
        }
        if (entry->seq > max_seq) {
            max_seq = entry->seq;
        }
        /* The user ID is not indexed, so records of the same relying party are read. */
        if (memcmp(entry->rp_id_hash, rec->rp_id_hash, CRED_RP_ID_HASH_LEN) == 0 &&
                read_slot((uint8_t)slot, &s_scan) == SLOT_VALID &&
                s_scan.user_id_len == rec->user_id_len &&
                memcmp(s_scan.user_id, rec->user_id, rec->user_id_len) == 0) {
            target = slot;
        }
    }
    *max_seq_out = max_seq;
    return target >= 0 ? target : free_slot;
}

bool cred_resident_has_room(const cred_record_t *rec)
{
    uint32_t max_seq;

    return choose_slot(rec, &max_seq) >= 0;
}

esp_err_t cred_resident_save(cred_record_t *rec)
{
    uint32_t max_seq;
    int target = choose_slot(rec, &max_seq);

    if (target < 0) {
        return ESP_ERR_NO_MEM;
    }
    rec->seq = max_seq + 1;
    return cred_resident_write(target, rec);
}

size_t cred_resident_find(const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN], bool user_verified,
                          uint8_t slots[CRED_MAX_RESIDENT])
{
    uint32_t seqs[CRED_MAX_RESIDENT];
    size_t count = 0;

    index_retry_unreadable();

    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        const index_entry_t *entry = &s_index[slot];

        if (!entry->used ||
                memcmp(entry->rp_id_hash, rp_id_hash, CRED_RP_ID_HASH_LEN) != 0 ||
                (!user_verified && entry->protect != CRED_PROTECT_UV_OPTIONAL)) {
            continue;
        }
        size_t pos = count;
        while (pos > 0 && seqs[pos - 1] < entry->seq) {
            seqs[pos] = seqs[pos - 1];
            slots[pos] = slots[pos - 1];
            pos--;
        }
        seqs[pos] = entry->seq;
        slots[pos] = slot;
        count++;
    }
    return count;
}

int cred_resident_slot(const uint8_t cred_id[CRED_ID_LEN], cred_record_t *rec)
{
    int slot = index_find(cred_id);

    return slot >= 0 && cred_resident_load((uint8_t)slot, rec) ? slot : -1;
}

size_t cred_resident_count(void)
{
    size_t count = 0;

    for (int slot = 0; slot < CRED_MAX_RESIDENT; slot++) {
        count += s_index[slot].used || s_index[slot].unreadable ? 1 : 0;
    }
    return count;
}

esp_err_t cred_next_sign_count(uint32_t *count)
{
    uint32_t value = 0;
    esp_err_t err = passkey_get_u32(s_nvs, KEY_SIGN_COUNT, &value);

    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        return err;
    }
    if (value == UINT32_MAX) return ESP_ERR_INVALID_STATE;
    value++;
    err = passkey_set_u32(s_nvs, KEY_SIGN_COUNT, value);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    *count = value;
    return err;
}
