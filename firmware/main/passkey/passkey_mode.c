#include "passkey_mode.h"
#include "passkey_policy.h"
#include "sdkconfig.h"
#include "esp_attr.h"
#include "esp_system.h"
#include "esp_partition.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "muse_restart.h"
#include "ctaphid.h"
#include "ctap2.h"
#include "cred_store.h"
#include "client_pin.h"
#include "usb_fido.h"

static RTC_NOINIT_ATTR uint32_t s_marker[2];
static const char *TAG = "passkey";

static bool profile_ready(void)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_NVS, "fido_nvs");
    return p && p->address == 0x822000 && p->size == 0xD000;
#else
    /* Fail closed until protected provisioning and USB conformance are validated.
       Do not enable global NVS encryption or change any eFuse from this feature. */
    return false;
#endif
}

bool muse_passkey_request(void)
{
    if (!profile_ready()) {
        ESP_LOGW(TAG, "passkey refused: TEST profile or dedicated partition missing");
        return false;
    }
    s_marker[0] = MUSE_FIDO_MARK;
    s_marker[1] = ~MUSE_FIDO_MARK;
    if (!muse_restart_later(MUSE_RESTART_CONSOLE, -1, 200)) {
        s_marker[0] = 0;
        s_marker[1] = 0;
        return false;
    }
    return true;
}

bool muse_passkey_consume(void)
{
    bool valid = muse_fido_marker_valid(s_marker[0], s_marker[1], esp_reset_reason() == ESP_RST_SW);
    s_marker[0] = 0;
    s_marker[1] = 0;
    return valid && profile_ready();
}

void muse_passkey_run(void)
{
    ESP_LOGW(TAG, "LAB ONLY: do not enrol real accounts");
    esp_err_t err = nvs_flash_init_partition("fido_nvs");
    if (err == ESP_OK) err = cred_store_init();
    if (err == ESP_OK) err = client_pin_init();
    if (err == ESP_OK) err = ctap2_init();
    if (err == ESP_OK) err = ctaphid_start(usb_fido_send, ctap2_handle);
    if (err == ESP_OK) err = usb_fido_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init failed: %s; returning to Muse without erasing NVS", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
    }
    ESP_LOGI(TAG, "free internal heap=%u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    int64_t last_mounted = esp_timer_get_time();
    const int64_t started = last_mounted;
    bool ever_mounted = false;
    for (;;) {
        int64_t now = esp_timer_get_time();
        /* Hard session bound, even if a battery-powered device misses detach. */
        if (now - started > INT64_C(600000000)) break;
        if (usb_fido_mounted()) { ever_mounted = true; last_mounted = now; }
        else if (now - last_mounted > (ever_mounted ? INT64_C(5000000) : INT64_C(30000000))) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    esp_restart();
}
