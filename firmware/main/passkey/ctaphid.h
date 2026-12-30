#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define CTAPHID_PACKET_SIZE 64
/* One init packet (57 bytes) plus 128 continuation packets (59 bytes each). */
#define CTAPHID_MAX_MESSAGE_SIZE 7609

#define CTAPHID_STATUS_PROCESSING 1
#define CTAPHID_STATUS_UPNEEDED 2

/* May block until the report is queued. Returns false if it could not be sent. */
typedef bool (*ctaphid_send_fn)(const uint8_t packet[CTAPHID_PACKET_SIZE]);

/* Returns the response length, which must be at least 1. */
typedef size_t (*ctaphid_cbor_fn)(const uint8_t *req, size_t req_len,
                                  uint8_t *resp, size_t resp_cap);

/* Starts the CTAPHID task. cbor may be NULL, in which case CBOR is not advertised. */
esp_err_t ctaphid_start(ctaphid_send_fn send, ctaphid_cbor_fn cbor);

/* Task context only, not an ISR. */
void ctaphid_rx_packet(const uint8_t *packet, size_t len);

/* Call about every 100 ms from the CBOR handler. Returns true once the host has cancelled the request. */
bool ctaphid_keepalive(uint8_t status);

/* Channel whose CBOR request is being handled, or 0 outside the CBOR handler. */
uint32_t ctaphid_active_channel(void);
