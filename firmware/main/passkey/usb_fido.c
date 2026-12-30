#include "usb_fido.h"
#include "sdkconfig.h"

#include "class/hid/hid_device.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"

#define EP_OUT 0x01
#define EP_IN 0x81
#define POLL_INTERVAL_MS 5
#define SEND_TIMEOUT_MS 500

static const uint8_t s_report_descriptor[] = {
    TUD_HID_REPORT_DESC_FIDO_U2F(CTAPHID_PACKET_SIZE),
};

static const char *s_string_descriptor[] = {
    (char[]){0x09, 0x04}, /* 0: language, English (0x0409) */
    "Bit & Pin",          /* 1: manufacturer */
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    "SpykOrbe DEV Passkey",
#else
    "SpykOrbe Passkey",
#endif
    "0",                  /* 3: serial, deliberately not unique */
    "FIDO",               /* 4: HID interface */
};

static const uint8_t s_configuration_descriptor[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN, 0, 100),
    TUD_HID_INOUT_DESCRIPTOR(0, 4, HID_ITF_PROTOCOL_NONE, sizeof(s_report_descriptor),
                             EP_OUT, EP_IN, CTAPHID_PACKET_SIZE, POLL_INTERVAL_MS),
};

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
    (void)instance;
    return s_report_descriptor;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)reqlen;
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize)
{
    (void)instance;
    (void)report_id;
    /* OUT endpoint data arrives as OUTPUT, or as INVALID on older TinyUSB. */
    if (report_type == HID_REPORT_TYPE_OUTPUT || report_type == HID_REPORT_TYPE_INVALID) {
        ctaphid_rx_packet(buffer, bufsize);
    }
}

esp_err_t usb_fido_start(void)
{
    tinyusb_config_t cfg = TINYUSB_DEFAULT_CONFIG();

    cfg.descriptor.device = NULL;
    cfg.descriptor.full_speed_config = s_configuration_descriptor;
    cfg.descriptor.string = s_string_descriptor;
    cfg.descriptor.string_count = sizeof(s_string_descriptor) / sizeof(s_string_descriptor[0]);
#if (TUD_OPT_HIGH_SPEED)
    cfg.descriptor.high_speed_config = s_configuration_descriptor;
#endif

    return tinyusb_driver_install(&cfg);
}

bool usb_fido_send(const uint8_t packet[CTAPHID_PACKET_SIZE])
{
    TickType_t start = xTaskGetTickCount();

    while (tud_mounted() && (TickType_t)(xTaskGetTickCount() - start) < pdMS_TO_TICKS(SEND_TIMEOUT_MS)) {
        if (tud_hid_ready()) {
            return tud_hid_report(0, packet, CTAPHID_PACKET_SIZE);
        }
        vTaskDelay(1);
    }
    return false;
}

bool usb_fido_mounted(void) { return tud_mounted(); }
