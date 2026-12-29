#include "ctaphid.h"

#include <string.h>

#include "esp_log.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define CMD_PING 0x01
#define CMD_INIT 0x06
#define CMD_CBOR 0x10
#define CMD_CANCEL 0x11
#define CMD_KEEPALIVE 0x3B
#define CMD_ERROR 0x3F

#define ERR_INVALID_CMD 0x01
#define ERR_INVALID_LEN 0x03
#define ERR_INVALID_SEQ 0x04
#define ERR_MSG_TIMEOUT 0x05
#define ERR_CHANNEL_BUSY 0x06
#define ERR_INVALID_CHANNEL 0x0B

#define CAP_CBOR 0x04
#define CAP_NMSG 0x08

#define CID_BROADCAST 0xFFFFFFFFu
#define INIT_FLAG 0x80
#define INIT_HEADER 7
#define CONT_HEADER 5
#define INIT_NONCE_LEN 8
#define CONT_TIMEOUT_MS 500
#define RX_QUEUE_DEPTH 32

static const char *TAG = "ctaphid";

static QueueHandle_t s_rx;
static ctaphid_send_fn s_send;
static ctaphid_cbor_fn s_cbor;
static uint8_t *s_msg;
static uint8_t *s_resp;
static uint32_t s_next_cid = 1;
static bool s_cid_wrapped;
static uint32_t s_active_cid;
static bool s_cancelled;
static bool s_aborted;

static uint32_t get_cid(const uint8_t *pkt)
{
    return ((uint32_t)pkt[0] << 24) | ((uint32_t)pkt[1] << 16) |
           ((uint32_t)pkt[2] << 8) | pkt[3];
}

static void put_cid(uint8_t *pkt, uint32_t cid)
{
    pkt[0] = cid >> 24;
    pkt[1] = cid >> 16;
    pkt[2] = cid >> 8;
    pkt[3] = cid;
}

static void send_message(uint32_t cid, uint8_t cmd, const uint8_t *data, size_t len)
{
    uint8_t pkt[CTAPHID_PACKET_SIZE] = {0};
    size_t n = len < CTAPHID_PACKET_SIZE - INIT_HEADER ? len : CTAPHID_PACKET_SIZE - INIT_HEADER;

    put_cid(pkt, cid);
    pkt[4] = cmd | INIT_FLAG;
    pkt[5] = len >> 8;
    pkt[6] = len;
    memcpy(pkt + INIT_HEADER, data, n);
    if (!s_send(pkt)) {
        return;
    }

    size_t off = n;
    for (uint8_t seq = 0; off < len; seq++) {
        n = len - off < CTAPHID_PACKET_SIZE - CONT_HEADER ? len - off : CTAPHID_PACKET_SIZE - CONT_HEADER;
        memset(pkt, 0, sizeof(pkt));
        put_cid(pkt, cid);
        pkt[4] = seq;
        memcpy(pkt + CONT_HEADER, data + off, n);
        if (!s_send(pkt)) {
            return;
        }
        off += n;
    }
}

static void send_error(uint32_t cid, uint8_t code)
{
    send_message(cid, CMD_ERROR, &code, 1);
}

/* Channel ids are handed out in order, so an id was issued if it is below the next one. */
static bool cid_issued(uint32_t cid)
{
    return cid != 0 && cid != CID_BROADCAST && (s_cid_wrapped || cid < s_next_cid);
}

static void handle_init(uint32_t cid, const uint8_t *nonce, size_t len)
{
    if (len != INIT_NONCE_LEN) {
        send_error(cid, ERR_INVALID_LEN);
        return;
    }

    uint32_t new_cid = cid;
    if (cid == CID_BROADCAST) {
        new_cid = s_next_cid++;
        if (s_next_cid == CID_BROADCAST) {
            s_next_cid = 1;
            s_cid_wrapped = true;
        }
    }

    uint8_t resp[17];
    memcpy(resp, nonce, INIT_NONCE_LEN);
    put_cid(resp + 8, new_cid);
    resp[12] = 2; /* CTAPHID protocol version */
    resp[13] = 0; /* device version major */
    resp[14] = 1; /* device version minor */
    resp[15] = 0; /* device version build */
    resp[16] = CAP_NMSG | (s_cbor ? CAP_CBOR : 0);
    send_message(cid, CMD_INIT, resp, sizeof(resp));
}

static void handle_foreign_packet(const uint8_t *pkt)
{
    if (!(pkt[4] & INIT_FLAG)) {
        return;
    }
    uint32_t cid = get_cid(pkt);
    uint8_t cmd = pkt[4] & ~INIT_FLAG;
    size_t len = ((size_t)pkt[5] << 8) | pkt[6];

    if (cmd == CMD_INIT && cid == CID_BROADCAST) {
        handle_init(cid, pkt + INIT_HEADER, len);
    } else if (!cid_issued(cid)) {
        send_error(cid, ERR_INVALID_CHANNEL);
    } else if (cmd != CMD_CANCEL) { /* CANCEL never gets a response */
        send_error(cid, ERR_CHANNEL_BUSY);
    }
}

static void dispatch(uint32_t cid, uint8_t cmd, size_t len)
{
    switch (cmd) {
    case CMD_INIT:
        handle_init(cid, s_msg, len);
        break;
    case CMD_PING:
        send_message(cid, CMD_PING, s_msg, len);
        break;
    case CMD_CBOR:
        if (!s_cbor) {
            send_error(cid, ERR_INVALID_CMD);
        } else if (len == 0) {
            send_error(cid, ERR_INVALID_LEN);
        } else {
            s_cancelled = false;
            s_aborted = false;
            s_active_cid = cid;
            size_t n = s_cbor(s_msg, len, s_resp, CTAPHID_MAX_MESSAGE_SIZE);
            s_active_cid = 0;
            if (n == 0 || n > CTAPHID_MAX_MESSAGE_SIZE) {
                send_error(cid, ERR_INVALID_LEN);
            } else if (!s_aborted) {
                send_message(cid, CMD_CBOR, s_resp, n);
            }
        }
        break;
    case CMD_CANCEL: /* never gets a response */
        break;
    default:
        send_error(cid, ERR_INVALID_CMD);
        break;
    }
}

static void ctaphid_task(void *arg)
{
    uint8_t pkt[CTAPHID_PACKET_SIZE];

    for (;;) {
        xQueueReceive(s_rx, pkt, portMAX_DELAY);
        if (!(pkt[4] & INIT_FLAG)) {
            continue; /* continuation packet with no transaction in progress */
        }

        uint32_t cid = get_cid(pkt);
        uint8_t cmd = pkt[4] & ~INIT_FLAG;
        size_t len = ((size_t)pkt[5] << 8) | pkt[6];

        if (cid == CID_BROADCAST ? cmd != CMD_INIT : !cid_issued(cid)) {
            send_error(cid, ERR_INVALID_CHANNEL);
            continue;
        }
        if (len > CTAPHID_MAX_MESSAGE_SIZE) {
            send_error(cid, ERR_INVALID_LEN);
            continue;
        }

        size_t got = len < CTAPHID_PACKET_SIZE - INIT_HEADER ? len : CTAPHID_PACKET_SIZE - INIT_HEADER;
        memcpy(s_msg, pkt + INIT_HEADER, got);

        bool complete = true;
        uint8_t seq = 0;
        while (got < len) {
            if (xQueueReceive(s_rx, pkt, pdMS_TO_TICKS(CONT_TIMEOUT_MS)) != pdTRUE) {
                send_error(cid, ERR_MSG_TIMEOUT);
                complete = false;
                break;
            }
            if (get_cid(pkt) != cid) {
                handle_foreign_packet(pkt);
                continue;
            }
            if (pkt[4] & INIT_FLAG) {
                uint8_t next_cmd = pkt[4] & ~INIT_FLAG;

                if (next_cmd == CMD_INIT) {
                    /* INIT on the busy channel resynchronises it. */
                    handle_init(cid, pkt + INIT_HEADER, ((size_t)pkt[5] << 8) | pkt[6]);
                } else if (next_cmd != CMD_CANCEL) {
                    /* CANCEL aborts the message too, but never gets a response. */
                    send_error(cid, ERR_INVALID_SEQ);
                }
                complete = false;
                break;
            }
            if (pkt[4] != seq) {
                send_error(cid, ERR_INVALID_SEQ);
                complete = false;
                break;
            }
            size_t n = len - got < CTAPHID_PACKET_SIZE - CONT_HEADER ? len - got : CTAPHID_PACKET_SIZE - CONT_HEADER;
            memcpy(s_msg + got, pkt + CONT_HEADER, n);
            got += n;
            seq++;
        }

        if (complete) {
            dispatch(cid, cmd, len);
        }
    }
}

esp_err_t ctaphid_start(ctaphid_send_fn send, ctaphid_cbor_fn cbor)
{
    if (!send) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_rx || s_msg || s_resp) return ESP_ERR_INVALID_STATE;
    s_msg = heap_caps_calloc(1, CTAPHID_MAX_MESSAGE_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    s_resp = heap_caps_calloc(1, CTAPHID_MAX_MESSAGE_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_msg || !s_resp) goto no_mem;
    s_send = send;
    s_cbor = cbor;
    s_rx = xQueueCreate(RX_QUEUE_DEPTH, CTAPHID_PACKET_SIZE);
    if (!s_rx) goto no_mem;
    if (xTaskCreate(ctaphid_task, "ctaphid", 12288, NULL, 5, NULL) != pdPASS) {
        vQueueDelete(s_rx);
        s_rx = NULL;
        goto no_mem;
    }
    return ESP_OK;
no_mem:
    free(s_msg); free(s_resp);
    s_msg = NULL; s_resp = NULL;
    return ESP_ERR_NO_MEM;
}

void ctaphid_rx_packet(const uint8_t *packet, size_t len)
{
    uint8_t pkt[CTAPHID_PACKET_SIZE] = {0};

    if (!s_rx || len == 0 || len > sizeof(pkt)) {
        return;
    }
    memcpy(pkt, packet, len);
    if (xQueueSend(s_rx, pkt, 0) != pdTRUE) {
        ESP_LOGW(TAG, "rx queue full, dropping packet");
    }
}

bool ctaphid_keepalive(uint8_t status)
{
    uint8_t pkt[CTAPHID_PACKET_SIZE];

    while (xQueueReceive(s_rx, pkt, 0) == pdTRUE) {
        if (get_cid(pkt) != s_active_cid) {
            handle_foreign_packet(pkt);
        } else if (pkt[4] == (CMD_CANCEL | INIT_FLAG)) {
            s_cancelled = true;
        } else if (pkt[4] == (CMD_INIT | INIT_FLAG)) {
            /* The host gave up: abandon the request and resynchronise. */
            s_cancelled = true;
            s_aborted = true;
            handle_init(s_active_cid, pkt + INIT_HEADER, ((size_t)pkt[5] << 8) | pkt[6]);
        } else if (pkt[4] & INIT_FLAG) {
            send_error(s_active_cid, ERR_CHANNEL_BUSY);
        }
    }

    if (!s_cancelled) {
        send_message(s_active_cid, CMD_KEEPALIVE, &status, 1);
    }
    return s_cancelled;
}

uint32_t ctaphid_active_channel(void)
{
    return s_active_cid;
}
