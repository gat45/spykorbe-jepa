// Hardware probe for the JEPA and the governor: one sample per Orbe step (~10 Hz),
//   hwj: t_ms int blk min dma psram wifi rssi mode rx tx lat us batt_mv chg temp_c mot
// int/blk/min/dma/psram in KB (internal free, largest internal block, minimum ever, DMA, PSRAM),
// wifi 0/1, rssi in dBm (0 without a link), mode = Muse mode index, rx/tx = IP packets since
// the last sample (CONFIG_LWIP_STATS), lat = ms between Muse's pose and the Orbe step (scheduling
// pressure: replaces the idle-hook CPU load, meaningless with tickless idle), us = the step's cost,
// batt_mv = battery voltage (0 = none or unknown), chg = 1 USB + 2 charging, temp_c = chip die temperature,
// mot = accelerometer change since the last sample in mg (-1 while Muse's motion is off).
// Every sample goes to the SD card; the console gets one line in 10. No addresses, names or ids.
// jepa.py reads these lines; column 'ws' carries rssi, 'ble' the mode, 'busy' lat on this board.
#pragma once
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/stats.h"
#include "sd_store.h"
#include "freertos/idf_additions.h"
#include "driver/temperature_sensor.h"
#include "muse_state.h"
#if CONFIG_MUSE_MOTION_GESTURES
bool muse_motion_accel(int out[3]);
#endif

typedef struct {
    uint32_t rx, tx;
    int rssi, wifi, started;
    unsigned n;
    int64_t last_link_us;
    unsigned blk_kb, int_kb, drx, dtx, min_kb, psram_kb;   /* last sample, for the governor and agent */
    int mode, batt_mv, chg, temp_c, motion, motion_on, acc[3];
    int temp_ok, batt_ok, rssi_ok;             /* 1 = last read succeeded (not a sensor value) */
    int64_t temp_us, batt_us, rssi_us;        /* time of the last successful read */
    temperature_sensor_handle_t tsens;
} HwProbe;
static HwProbe hwj;

static inline void hwj_sample(int mode, unsigned lat_ms, unsigned us) {
    if (!hwj.started) {
        hwj.started = 1;
        /* No flash access in the SD task: its stack can live in PSRAM (-6 KB internal). */
        if (xTaskCreateWithCaps(sd_task, "orbsd", 6144, NULL, 2, NULL, MALLOC_CAP_SPIRAM) != pdPASS)
            ESP_LOGW("orbsd", "no PSRAM task: SD log off");
        temperature_sensor_config_t tc = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
        if (temperature_sensor_install(&tc, &hwj.tsens) != ESP_OK) {
            hwj.tsens = NULL;   /* someone else owns it: temperature stays invalid */
            hwj.temp_ok = 0;
            ESP_LOGW("hwj", "no temperature sensor");
        } else if (temperature_sensor_enable(hwj.tsens) != ESP_OK) {
            temperature_sensor_uninstall(hwj.tsens);   /* release the handle we installed */
            hwj.tsens = NULL;
            hwj.temp_ok = 0;
            ESP_LOGW("hwj", "temperature sensor enable failed: uninstalled");
        }
    }
    int64_t now = esp_timer_get_time();
    if (now - hwj.last_link_us > 1000000) {   /* RSSI once a second is plenty */
        wifi_ap_record_t ap;
        hwj.wifi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
        hwj.rssi_ok = hwj.wifi;
        hwj.rssi = hwj.wifi ? ap.rssi : 0;
        if (hwj.wifi) hwj.rssi_us = now;
        hwj.last_link_us = now;
    }
    uint32_t rx = 0, tx = 0;
#if LWIP_STATS && IP_STATS   /* link stats stay 0 on the Wi-Fi netif (measured 18/12) */
    rx = lwip_stats.ip.recv - hwj.rx; hwj.rx = lwip_stats.ip.recv;
    tx = lwip_stats.ip.xmit - hwj.tx; hwj.tx = lwip_stats.ip.xmit;
    hwj.drx = rx; hwj.dtx = tx;
#endif
    const uint32_t IN = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    hwj.int_kb = heap_caps_get_free_size(IN) >> 10;
    hwj.blk_kb = heap_caps_get_largest_free_block(IN) >> 10;
    hwj.min_kb = heap_caps_get_minimum_free_size(IN) >> 10;
    hwj.psram_kb = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10;
    hwj.mode = mode;
    if (hwj.n % 10 == 0) {   /* once a second: battery from Muse's cache (no I2C here), die temperature */
        muse_power_t pw = muse_state_power();
        hwj.batt_ok = pw.battery_mv > 0;
        hwj.batt_mv = hwj.batt_ok ? pw.battery_mv : 0;
        if (hwj.batt_ok) hwj.batt_us = now;
        hwj.chg = (pw.usb ? 1 : 0) | (pw.charging ? 2 : 0);
        float c;
        if (hwj.tsens && temperature_sensor_get_celsius(hwj.tsens, &c) == ESP_OK && isfinite(c)) {
            hwj.temp_c = (int)lroundf(c);
            hwj.temp_ok = 1;
            hwj.temp_us = now;
        } else {
            hwj.temp_ok = 0;   /* keep last temperature only as history; age marks it stale */
        }
    }
#if CONFIG_MUSE_MOTION_GESTURES
    {   /* how much the board moved since the last sample: |delta a| in mg */
        int a[3] = {0, 0, 0};
        int on = muse_motion_accel(a);
        if (on) {
            hwj.motion = hwj.motion_on ? abs(a[0] - hwj.acc[0]) + abs(a[1] - hwj.acc[1]) + abs(a[2] - hwj.acc[2]) : 0;
            memcpy(hwj.acc, a, sizeof a);
        } else {
            hwj.motion = 0;   /* invalid sample: do not overwrite the last valid acceleration */
        }
        hwj.motion_on = on;
    }
#endif
    char line[128];
    int n = snprintf(line, sizeof(line), "%u %u %u %u %u %u %d %d %d %u %u %u %u %d %d %d %d",
             (unsigned)(now / 1000), hwj.int_kb, hwj.blk_kb,
             hwj.min_kb,
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_DMA) >> 10),
             hwj.psram_kb,
             hwj.wifi, hwj.rssi, mode, (unsigned)rx, (unsigned)tx, lat_ms, us, hwj.batt_mv, hwj.chg, hwj.temp_c, hwj.motion_on ? hwj.motion : -1);
    if (hwj.n++ % 10 == 0) ESP_LOGI("hwj", "%s", line);
    if (n > 0 && n < (int)sizeof(line) - 1) { line[n] = '\n'; sd_append(line, n + 1); }
}
