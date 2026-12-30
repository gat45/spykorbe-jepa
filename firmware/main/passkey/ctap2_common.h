#pragma once

#include <stdint.h>

#include "minicbor.h"

#include "cred_store.h"

#define CTAP2_OK 0x00
#define ERR_INVALID_COMMAND 0x01
#define ERR_INVALID_PARAMETER 0x02
#define ERR_INVALID_LENGTH 0x03
#define ERR_CBOR_UNEXPECTED_TYPE 0x11
#define ERR_INVALID_CBOR 0x12
#define ERR_MISSING_PARAMETER 0x14
#define ERR_CREDENTIAL_EXCLUDED 0x19
#define ERR_UNSUPPORTED_ALGORITHM 0x26
#define ERR_OPERATION_DENIED 0x27
#define ERR_KEY_STORE_FULL 0x28
#define ERR_UNSUPPORTED_OPTION 0x2B
#define ERR_INVALID_OPTION 0x2C
#define ERR_KEEPALIVE_CANCEL 0x2D
#define ERR_NO_CREDENTIALS 0x2E
#define ERR_USER_ACTION_TIMEOUT 0x2F
#define ERR_NOT_ALLOWED 0x30
#define ERR_PIN_INVALID 0x31
#define ERR_PIN_BLOCKED 0x32
#define ERR_PIN_AUTH_INVALID 0x33
#define ERR_PIN_AUTH_BLOCKED 0x34
#define ERR_PIN_NOT_SET 0x35
#define ERR_PIN_REQUIRED 0x36
#define ERR_PIN_POLICY_VIOLATION 0x37
#define ERR_INVALID_SUBCOMMAND 0x3E
#define ERR_UNAUTHORIZED_PERMISSION 0x40
#define ERR_OTHER 0x7F

#define COSE_ALG_ES256 (-7)
#define COSE_PUBLIC_KEY_LEN 65 /* 0x04, X, Y as exported by PSA */

void ctap2_put_cose_key(minicbor_writer_t *w, const uint8_t public_key[COSE_PUBLIC_KEY_LEN]);

/* Returns a CTAP2 status code. */
uint8_t ctap2_parse_user(minicbor_reader_t *r, cred_record_t *rec);

/* Status for a CBOR getter that failed on the reader's next item. */
static inline uint8_t ctap2_cbor_error(const minicbor_reader_t *r)
{
    return minicbor_peek(r) == MINICBOR_INVALID ? ERR_INVALID_CBOR : ERR_CBOR_UNEXPECTED_TYPE;
}

/* Returns from the enclosing function with the CBOR error status if the getter fails on reader r. */
#define TRY(expr)                         \
    do {                                  \
        if (!(expr)) {                    \
            return ctap2_cbor_error(r);   \
        }                                 \
    } while (0)
