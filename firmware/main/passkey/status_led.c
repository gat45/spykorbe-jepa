/* The Waveshare board has no validated RGB LED; show the same state on AMOLED.
 * Use the existing BSP, not new GPIOs, LVGL task, or framebuffer in Muse mode. */
#include "status_led.h"
#include "muse_board.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>
static lv_display_t *display;
static lv_obj_t *title;
static lv_obj_t *detail;

esp_err_t status_led_init(void)
{
    const muse_board_t *b = muse_board_get();
    if (!b || !b->init || !b->display_start || !b->display_lock || !b->display_unlock ||
        b->init() != ESP_OK) return ESP_FAIL;
    lv_indev_t *touch = NULL;
    display = b->display_start(&touch);
    if (!display || !b->display_lock(500)) return ESP_FAIL;
    if (touch) lv_indev_enable(touch, false); /* no accidental touchscreen approval */
    lv_obj_t *root = lv_display_get_screen_active(display);
    lv_obj_clean(root);
    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    lv_obj_set_style_text_color(root, lv_color_white(), 0);
    title = lv_label_create(root);
    lv_obj_set_width(title, b->width-24);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);
    detail = lv_label_create(root);
    lv_obj_set_width(detail, b->width-24);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(title, "SpykOrbe  |  FIDO2");
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    lv_label_set_text(detail, "MODE TEST - aucun compte reel");
#else
    lv_label_set_text(detail, "Cle physique - en attente");
#endif
    lv_refr_now(display);
    b->display_unlock();
    if (b->set_brightness) b->set_brightness(60);
    return ESP_OK;
}
bool passkey_ui_prompt(const char *action, const char *rp, size_t len)
{
    const muse_board_t *b = muse_board_get();
    if (!display || !title || !detail || !action || len > 253 || (len && !rp)) return false;
    /* Display the whole ASCII RP ID; no control characters / bidi / markup. */
    for (size_t i=0;i<len;i++) {
        unsigned char c=(unsigned char)rp[i];
        if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-')) return false;
    }
    if (!b->display_lock(500)) return false;
    char msg[330];
    snprintf(msg,sizeof msg,"%s\n\n%.*s\n\nRelacher puis appuyer sur BOOT\nDeconnecter pour refuser",action,(int)len,rp?rp:"");
    lv_label_set_text(detail,msg);
    lv_refr_now(display);
    b->display_unlock();
    return true;
}
bool passkey_ui_vbus(void)
{
    const muse_board_t *b=muse_board_get();
    muse_power_t p={0};
    return b && b->read_power && b->read_power(&p)==ESP_OK && p.usb;
}
void status_led_set(status_led_state_t state)
{
    if (!display || !detail || state==STATUS_LED_TOUCH) return;
    const muse_board_t *b=muse_board_get();
    if (!b->display_lock(500)) return;
    const char *word=state==STATUS_LED_WORKING?"Confirmation recue":
                    state==STATUS_LED_SUCCESS?"Operation terminee":
                    state==STATUS_LED_DENIED?"Refuse / annule":"En attente";
    lv_label_set_text(detail,word);
    lv_refr_now(display);
    b->display_unlock();
}
