#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#include "ctaphid.h"

esp_err_t usb_fido_start(void);

/* Returns false if the host is gone or stops reading. */
bool usb_fido_send(const uint8_t packet[CTAPHID_PACKET_SIZE]);

bool usb_fido_mounted(void);
