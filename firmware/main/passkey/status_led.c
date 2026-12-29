#include "status_led.h"
/* No dedicated, validated RGB LED on this board. Never touch display pins. */
esp_err_t status_led_init(void) { return ESP_OK; }
void status_led_set(status_led_state_t state) { (void)state; }
