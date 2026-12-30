#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "psa/crypto.h"

#define CRED_NONCE_LEN 32
#define CRED_TAG_LEN 16
#define CRED_ID_LEN (CRED_NONCE_LEN + CRED_TAG_LEN)
#define CRED_RP_ID_HASH_LEN 32
#define CRED_USER_ID_MAX 64
#define CRED_TEXT_MAX 64
#define CRED_MAX_RESIDENT 16
#define CRED_SECRET_LEN 32

#define CRED_PROTECT_UV_OPTIONAL 1
#define CRED_PROTECT_UV_OPTIONAL_WITH_ID_LIST 2
#define CRED_PROTECT_UV_REQUIRED 3

/*
 * Credential ID = nonce || MAC(nonce, rp). Keys derive from the master secret, so
 * non-resident credentials need no storage. Resident credentials use a different MAC
 * and are valid only while their record is stored.
 */
typedef struct {
    uint32_t seq; /* creation order, assigned by cred_resident_save() */
    uint8_t cred_id[CRED_ID_LEN];
    uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN];
    uint8_t user_id_len;
    uint8_t user_id[CRED_USER_ID_MAX];
    char rp_id[CRED_TEXT_MAX + 1];
    char user_name[CRED_TEXT_MAX + 1];
    char user_display_name[CRED_TEXT_MAX + 1];
    /* Fields below were added later; records stored without them read as the defaults. */
    uint8_t cred_protect;
} cred_record_t;

typedef struct {
    bool resident;
    uint8_t protect;
} cred_info_t;

/* Loads the master secret, creating it on first boot. */
esp_err_t cred_store_init(void);

esp_err_t cred_store_reset(void);

/* A resident credential is not valid until its record is stored. The caller destroys *key. */
esp_err_t cred_create(const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN], bool resident, uint8_t protect,
                      uint8_t cred_id[CRED_ID_LEN], psa_key_id_t *key);

bool cred_lookup(const uint8_t *cred_id, size_t len, const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN],
                 cred_info_t *info);

/* The caller destroys *key. */
bool cred_open_key(const uint8_t *cred_id, size_t len, const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN],
                   psa_key_id_t *key);

/* The credential's hmac-secret value: one for verified users, another for unverified ones. */
bool cred_hmac_secret(const uint8_t cred_id[CRED_ID_LEN], const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN],
                      bool user_verified, uint8_t out[CRED_SECRET_LEN]);

/* Replaces an existing credential for the same relying party and user. ESP_ERR_NO_MEM when full. */
esp_err_t cred_resident_save(cred_record_t *rec);

/* True if cred_resident_save() would find a slot for the record. */
bool cred_resident_has_room(const cred_record_t *rec);

/* Slots for the relying party, newest first. Without user verification, credProtect-restricted ones are left out. */
size_t cred_resident_find(const uint8_t rp_id_hash[CRED_RP_ID_HASH_LEN], bool user_verified,
                          uint8_t slots[CRED_MAX_RESIDENT]);

bool cred_resident_load(uint8_t slot, cred_record_t *rec);

/* Slot of the resident record with the given credential ID, loaded into rec, or -1. */
int cred_resident_slot(const uint8_t cred_id[CRED_ID_LEN], cred_record_t *rec);

esp_err_t cred_resident_write(uint8_t slot, const cred_record_t *rec);

esp_err_t cred_resident_erase(uint8_t slot);

size_t cred_resident_count(void);

esp_err_t cred_next_sign_count(uint32_t *count);
