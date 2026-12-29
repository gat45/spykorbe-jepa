#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Configures the user presence button. */
esp_err_t ctap2_init(void);

/* Handles one CTAP2 request (command byte, CBOR) and writes the response (status byte, CBOR). Returns its length. */
size_t ctap2_handle(const uint8_t *req, size_t req_len, uint8_t *resp, size_t resp_cap);
