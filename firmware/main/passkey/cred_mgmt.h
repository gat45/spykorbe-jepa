#pragma once

#include <stdint.h>
#include "esp_err.h"

#include "minicbor.h"

/* Handles authenticatorCredentialManagement. Returns a CTAP2 status code. */
uint8_t cred_mgmt_command(minicbor_reader_t *r, minicbor_writer_t *w);

void cred_mgmt_clear_state(void);

esp_err_t cred_mgmt_init(void);
