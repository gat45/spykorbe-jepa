#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    STATUS_LED_IDLE,    /* off */
    STATUS_LED_BOOT,    /* short white flash at start-up */
    STATUS_LED_TOUCH,   /* blinking blue: waiting for the button */
    STATUS_LED_WORKING, /* amber: button accepted, finishing the operation */
    STATUS_LED_SUCCESS, /* green flash: operation approved and done */
    STATUS_LED_DENIED,  /* red flash: timed out, cancelled, refused or wrong PIN */
} status_led_state_t;

/* Does nothing if no LED GPIO is configured. */
esp_err_t status_led_init(void);

void status_led_set(status_led_state_t state);

bool passkey_ui_prompt(const char *action, const char *rp, size_t len);
bool passkey_ui_vbus(void);
