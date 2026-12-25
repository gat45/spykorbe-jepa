/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Waveshare ESP32-S3-Touch-AMOLED-1.8: ESP32-S3R8 with 16 MB flash, 368x448
 * AMOLED with touch (SH8601 and FT3168, or CO5300 and CST820 on the V2; the
 * BSP detects which), one ES8311 for speaker and mic, AXP2101 PMU, TCA9554 IO
 * expander. BOOT (GPIO0) talks; PWR (on the PMU) is the power button, which
 * also turns the board back on.
 *
 * Pins are the BSP's (waveshare/esp32_s3_touch_amoled_1_8). The expander's
 * part comes from Waveshare's examples (waveshareteam/ESP32-S3-Touch-AMOLED-1.8,
 * examples/arduino/examples/02_Drawing_board) and xiaozhi-esp32's board
 * (main/boards/waveshare/esp32-s3-touch-amoled-1.8): EXIO0-2 are the panel and
 * touch reset and power lines, pulsed low at start.
 */
#include "bsp/esp-bsp.h"    /* first: the BSP's display.h doesn't include esp_err.h itself */
#include "esp_codec_dev.h"   /* s3_18.py: esp_codec_dev_set_vol_curve */
#if CONFIG_MUSE_MOTION_GESTURES
#include "qmi8658_motion.h"   /* s3_18.py: the 1.8 has the 1.75C's IMU */
static esp_err_t motion_enable(bool enable) { return muse_qmi8658_enable(bsp_i2c_get_handle(), enable); }
#endif
#include "bsp/display.h"
#include "bsp/touch.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "esp_timer.h"   /* s3_18.py 19/12 q */
#include "esp_lv_adapter.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "muse_audio.h"
#include "muse_board.h"
#include "muse_lcd_touch_read.h"
#include "muse_lvgl_hold.h"   /* every pause bounded (muse_lvgl_hold.h) */
#include "muse_lcd_bands.h"
#include "muse_mem.h"
#include "muse_pmu.h"

static const char *TAG = "board";

#define BOOT_GPIO GPIO_NUM_0
#define PMU_KEY_EVERY 2         /* poll the PMU over I2C every 20 ms */
#define DRAW_BUF_LINES 112      /* four bands to the screen (muse_lcd_bands.h) */
#define LCD_CHUNK_BYTES (BSP_LCD_H_RES * 4 * 2)
#define EXIO_RESET (IO_EXPANDER_PIN_NUM_0 | IO_EXPANDER_PIN_NUM_1 | IO_EXPANDER_PIN_NUM_2)

static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_touch_handle_t s_tp;
static muse_gpio_button_t s_boot;

/* The expander's pins are inputs after power-on, which leaves the panel and
 * touch out of reset, but a restart of the ESP32 alone doesn't reset them. */
static esp_err_t reset_panel_and_touch(void)
{
    esp_io_expander_handle_t exio = bsp_io_expander_init();
    ESP_RETURN_ON_FALSE(exio, ESP_FAIL, TAG, "io expander");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_dir(exio, EXIO_RESET, IO_EXPANDER_OUTPUT), TAG, "exio dir");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exio, EXIO_RESET, 0), TAG, "exio low");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exio, EXIO_RESET, 1), TAG, "exio high");
    vTaskDelay(pdMS_TO_TICKS(300));   /* the touch controller answers I2C again */
    return ESP_OK;
}

static esp_err_t init(void)
{
    ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "i2c");
    ESP_RETURN_ON_ERROR(muse_gpio_button_init(&s_boot, BOOT_GPIO), TAG, "boot button");
    ESP_RETURN_ON_ERROR(reset_panel_and_touch(), TAG, "panel reset");
    if (muse_pmu_init(bsp_i2c_get_handle(), true) != ESP_OK) {
        ESP_LOGW(TAG, "no PMU: PWR button and battery unavailable");
        return ESP_OK;
    }
    (void)muse_pmu_poll_key();   /* the press that turned the board on may still be latched */
    return ESP_OK;
}

/* The SH8601 and CO5300 need even-aligned update windows. */
volatile uint32_t orb_lv_last_us, orb_lv_count;   /* s3_18.py 20/12 b: read by the Orbe's self-observation */
static volatile uint32_t m_inv_px, m_inv_n, m_inv_big, m_flush_px, m_flush_n, m_refr_n, m_render_n;
static volatile uint64_t m_refr_us, m_render_us;
static int64_t m_refr_t0, m_render_t0, m_log_at;
static void round_area(lv_event_t *e)
{
    lv_area_t *a = lv_event_get_param(e);
    a->x1 &= ~1;
    a->y1 &= ~1;
    a->x2 |= 1;
    a->y2 |= 1;
    uint32_t s = (uint32_t)lv_area_get_size(a);   /* s3_18.py 19/12 q */
    m_inv_px += s; m_inv_n++; if (s > 100000) m_inv_big++;
}
static void meter_ev(lv_event_t *e)   /* s3_18.py 19/12 q: LVGL's refresh, measured */
{
    lv_event_code_t c = lv_event_get_code(e);
    int64_t t = esp_timer_get_time();
    if (c == LV_EVENT_REFR_START) m_refr_t0 = t;
    else if (c == LV_EVENT_RENDER_START) m_render_t0 = t;
    else if (c == LV_EVENT_RENDER_READY) { if (m_render_t0) { m_render_us += t - m_render_t0; m_render_n++; } m_render_t0 = 0; }
    else if (c == LV_EVENT_FLUSH_START) { const lv_area_t *a = lv_event_get_param(e); if (a) { m_flush_px += lv_area_get_size(a); m_flush_n++; } }
    else if (c == LV_EVENT_REFR_READY) {
        if (m_refr_t0) { m_refr_us += t - m_refr_t0; m_refr_n++; orb_lv_last_us = (uint32_t)(t - m_refr_t0); orb_lv_count++; }
        if (!m_log_at) m_log_at = t + 10000000LL;
        if (t >= m_log_at) {
            ESP_LOGI("spykorbe", "lvgl 10s: refr=%u avg=%uus render=%u avg=%uus | invalidated %u areas %u kpx (%u > 100k px) | flushed %u bands %u kpx",
                     (unsigned)m_refr_n, m_refr_n ? (unsigned)(m_refr_us / m_refr_n) : 0, (unsigned)m_render_n,
                     m_render_n ? (unsigned)(m_render_us / m_render_n) : 0, (unsigned)m_inv_n, (unsigned)(m_inv_px / 1000),
                     (unsigned)m_inv_big, (unsigned)m_flush_n, (unsigned)(m_flush_px / 1000));
            m_inv_px = m_inv_n = m_inv_big = m_flush_px = m_flush_n = m_refr_n = m_render_n = 0;
            m_refr_us = m_render_us = 0;
            m_log_at = t + 10000000LL;
        }
    }
}

/*
 * bsp_display_start(), less its draw buffers and esp_lvgl_port: the BSP draws
 * from one 74 KB internal buffer, which Wi-Fi and BLE can't spare. The bands
 * are drawn in PSRAM and go out through two fixed 6 KB internal buffers
 * instead, as on the 1.75C.
 */
#define HEAPDBG(tag) ESP_LOGI("heapdbg", "%s: int=%u dma=%u dmalarge=%u psram=%u", tag, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM))
static lv_display_t *display_start(lv_indev_t **touch)
{
    HEAPDBG("start");
    esp_lv_adapter_config_t adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    adapter_cfg.stack_in_psram = true;   /* doc esp_lvgl_adapter : pile LVGL en PSRAM (~8 Ko DMA rendus) */
    adapter_cfg.task_core_id = MUSE_UI_CORE;
    adapter_cfg.task_priority = MUSE_UI_PRIORITY;
    if (esp_lv_adapter_init(&adapter_cfg) != ESP_OK) {
        return NULL;
    }

    HEAPDBG("adapter_init");
    esp_lcd_panel_handle_t panel;
    const bsp_display_config_t panel_cfg = {
        .max_transfer_sz = LCD_CHUNK_BYTES,
    };
    if (bsp_display_new(&panel_cfg, &panel, &s_io) != ESP_OK) {
        return NULL;
    }
    HEAPDBG("bsp_display_new");
    const esp_lv_adapter_display_config_t disp_cfg = {
        .panel = panel,
        .panel_io = s_io,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = ESP_LV_ADAPTER_ROTATE_0,
            .hor_res = BSP_LCD_H_RES,
            .ver_res = BSP_LCD_V_RES,
        },
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
    };
    lv_display_t *disp = muse_lcd_bands_register(disp_cfg, DRAW_BUF_LINES, LCD_CHUNK_BYTES);
    if (!disp) {
        return NULL;
    }
    HEAPDBG("bands_register");
    lv_display_add_event_cb(disp, round_area, LV_EVENT_INVALIDATE_AREA, NULL);
    lv_display_add_event_cb(disp, meter_ev, LV_EVENT_REFR_START, NULL);   /* s3_18.py 19/12 q */
    lv_display_add_event_cb(disp, meter_ev, LV_EVENT_REFR_READY, NULL);
    lv_display_add_event_cb(disp, meter_ev, LV_EVENT_RENDER_START, NULL);
    lv_display_add_event_cb(disp, meter_ev, LV_EVENT_RENDER_READY, NULL);
    lv_display_add_event_cb(disp, meter_ev, LV_EVENT_FLUSH_START, NULL);

    /* Finds which touch controller is fitted, and sets the panel's column
     * offset to match: the V2's CO5300 starts 16 columns in. */
    if (bsp_touch_new(NULL, &s_tp) != ESP_OK) {
        return NULL;
    }
    HEAPDBG("touch");
    esp_lv_adapter_touch_config_t tp_cfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, s_tp);
    tp_cfg.callbacks.custom_touch_read = muse_lcd_touch_read;   /* a failed read is no lift */
    *touch = esp_lv_adapter_register_touch(&tp_cfg);
    HEAPDBG("touch_reg");
    if (!*touch || esp_lv_adapter_start() != ESP_OK) {
        return NULL;
    }
    HEAPDBG("adapter_start");
    return disp;
}

static bool display_lock(int timeout_ms)
{
    return esp_lv_adapter_lock(timeout_ms) == ESP_OK;
}

static void send_brightness(void *level)
{
    /* "Write display brightness" (0x51), as the BSP sends it. */
    esp_lcd_panel_io_tx_param(s_io, (0x02 << 24) | (0x51 << 8), level, 1);
}

static void set_brightness(int pct)
{
    uint8_t level = (uint8_t)(pct * 255 / 100);
    muse_lcd_bands_run(send_brightness, &level);
}

static void send_sleep(void *sleep)
{
    esp_lcd_panel_io_tx_param(s_io, (0x02 << 24) | ((*(bool *)sleep ? 0x10 : 0x11) << 8), NULL, 0);
}

/* Plain SLPIN/SLPOUT over the QSPI command path. */
static void panel_sleep(bool sleep)
{
    muse_lcd_bands_run(send_sleep, &sleep);
    vTaskDelay(pdMS_TO_TICKS(120));   /* settle before the next command */
}

/* Screen off: LVGL stops. The touch controller is left as it is: its reset
 * line is on the expander with the panel's. */
static void display_pause(bool pause)
{
    if (pause) {
        muse_lvgl_hold(MUSE_LVGL_HOLD_SCREEN, true);
    } else {
        muse_lvgl_hold(MUSE_LVGL_HOLD_SCREEN, false);
    }
}

static esp_err_t audio_init(esp_codec_dev_handle_t *spk, esp_codec_dev_handle_t *mic)
{
    /* Set up I2S the way muse_audio opens it, instead of the BSP's mono 22 kHz default. */
    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MUSE_AUDIO_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = BSP_I2S_MCLK,
            .bclk = BSP_I2S_SCLK,
            .ws = BSP_I2S_LCLK,
            .dout = BSP_I2S_DOUT,
            .din = BSP_I2S_DSIN,
        },
    };
    ESP_RETURN_ON_ERROR(bsp_audio_init(&std_cfg), TAG, "i2s");
    *spk = bsp_audio_codec_speaker_init();
    if (*spk) {   /* s3_18.py: volume 100 = DAC 0 dB (the BSP's 5 V amp compensation took 3.6 dB) */
        esp_codec_dev_vol_map_t map[2] = { { .vol = 0, .db_value = -46.4f }, { .vol = 100, .db_value = 3.6f } };
        esp_codec_dev_vol_curve_t curve = { .vol_map = map, .count = 2 };
        esp_codec_dev_set_vol_curve(*spk, &curve);   /* copied by the driver */
    }
    *mic = bsp_audio_codec_microphone_init();
    return *spk && *mic ? ESP_OK : ESP_FAIL;
}

/* PWR reaches only the PMU, so it's polled over I2C and there's no
 * wait_buttons: the input task polls every 50 ms while the display is paused. */
static unsigned poll_buttons(void)
{
    static unsigned tick;
    unsigned ev = muse_input_press_seen_for(muse_gpio_button_poll(&s_boot));   /* each key's press its own */
    if (muse_pmu_key_due(&tick, PMU_KEY_EVERY)) {
        unsigned key = muse_pmu_poll_key();
        ev |= muse_input_press_seen_for((key & MUSE_PMU_KEY_PRESS ? MUSE_BTN_AUX_PRESS : 0) |
                                        (key & MUSE_PMU_KEY_RELEASE ? MUSE_BTN_AUX_RELEASE : 0));
    }
    return ev;
}

static const muse_board_t s_board = {
    .name = "Waveshare ESP32-S3-Touch-AMOLED-1.8",
    .oled = true,   /* self-lit panel: Appearance defaults to Dark */
    .width = BSP_LCD_H_RES,
    .height = BSP_LCD_V_RES,
    .round = false,
    .touch = true,
    .diagonal_in = 1.8f,
    .talk_button = "boot",
    .aux_button = "pwr",
    /* Both buttons are on the right edge, placed as on the C6 board. */
    .talk_hint = { LV_ALIGN_RIGHT_MID, -10, -124 },
    .aux_hint = { LV_ALIGN_RIGHT_MID, -10, 126 },
    .frame_ms = 40,
    .init = init,
    .display_start = display_start,
    .display_lock = display_lock,
    .display_unlock = esp_lv_adapter_unlock,
    .set_brightness = set_brightness,
    .panel_sleep = panel_sleep,
    .display_pause = display_pause,
    .audio_init = audio_init,
    .speaker_speech_chain = true,   /* s3_18.py: speech compressor + limiter (>spk.dsp to tune) */
    .mic_slot = 0,              /* one mic, on the left slot */
    .poll_buttons = poll_buttons,
    .read_power = muse_pmu_read_power,
#if CONFIG_MUSE_MOTION_GESTURES
    .motion_enable = motion_enable,
    .motion_read = muse_qmi8658_read,
#endif
    .power_off = muse_pmu_power_off,
};

/* Home Link's app_main starts Muse with this board (main/main.c). */
const muse_board_t *muse_board_get(void)
{
    return &s_board;
}
