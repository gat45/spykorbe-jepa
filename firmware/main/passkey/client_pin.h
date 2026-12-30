#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "minicbor.h"

#define PIN_PROTOCOL_1 1
#define PIN_PROTOCOL_2 2

#define PIN_PERM_MAKE_CREDENTIAL 0x01
#define PIN_PERM_GET_ASSERTION 0x02
#define PIN_PERM_CRED_MGMT 0x04

#define PIN_COORD_LEN 32
#define PIN_MIN_CODE_POINTS 4
#define PIN_PLAINTEXT_MAX 64
/* Protocol 2 IV plus the plaintext. */
#define PIN_CIPHERTEXT_MAX (16 + PIN_PLAINTEXT_MAX)

typedef enum {
    PIN_RP_UNBOUND_ONLY, /* the token must not be bound to a relying party */
    PIN_RP_MATCH,        /* the token is unbound or bound to this relying party */
    PIN_RP_BIND,         /* as PIN_RP_MATCH, and an unbound token becomes bound */
} pin_rp_rule_t;

typedef struct {
    uint8_t protocol;
    uint8_t key[64]; /* protocol 1: one 32-byte key; protocol 2: HMAC key then AES key */
} pin_secret_t;

/* Call after cred_store_init(). */
esp_err_t client_pin_init(void);

/* Call after the credential store is reset. */
esp_err_t client_pin_reset(void);

bool client_pin_is_set(void);

bool client_pin_protocol_supported(uint64_t protocol);

/* Handles authenticatorClientPIN. Returns a CTAP2 status code. */
uint8_t client_pin_command(minicbor_reader_t *r, minicbor_writer_t *w);

/* True if sig authenticates a || b under the live PIN token issued for protocol. b may be NULL when b_len is 0. */
bool client_pin_verify_token(uint64_t protocol, const uint8_t *a, size_t a_len,
                             const uint8_t *b, size_t b_len, const uint8_t *sig, size_t sig_len);

/* True if the token carries the permission and its relying party binding satisfies the rule. */
bool client_pin_token_permits(uint8_t permission, const uint8_t rp_id_hash[32], pin_rp_rule_t rule);

/* Changes whenever the token is replaced or expires. */
uint32_t client_pin_token_generation(void);

/* Spends the token's user verification and permissions. */
void client_pin_token_consume(void);

/* Reads a platform key agreement key (COSE_Key, P-256). Returns a CTAP2 status code. */
uint8_t client_pin_parse_key_agreement(minicbor_reader_t *r, uint8_t x[PIN_COORD_LEN],
                                       uint8_t y[PIN_COORD_LEN]);

bool client_pin_decapsulate(uint64_t protocol, const uint8_t x[PIN_COORD_LEN],
                            const uint8_t y[PIN_COORD_LEN], pin_secret_t *secret);

bool client_pin_check_auth(const pin_secret_t *secret, const uint8_t *a, size_t a_len,
                           const uint8_t *b, size_t b_len, const uint8_t *sig, size_t sig_len);

/* out must hold PIN_CIPHERTEXT_MAX bytes; len must be a multiple of 16, at most PIN_PLAINTEXT_MAX. */
bool client_pin_encrypt(const pin_secret_t *secret, const uint8_t *in, size_t len,
                        uint8_t *out, size_t *out_len);

/* out must hold PIN_PLAINTEXT_MAX bytes. Fails on malformed or oversized input. */
bool client_pin_decrypt(const pin_secret_t *secret, const uint8_t *in, size_t len,
                        uint8_t *out, size_t *out_len);
