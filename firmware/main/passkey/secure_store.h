#pragma once
#include "esp_err.h"
#include "nvs.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

bool passkey_security_ready(void);
esp_err_t passkey_storage_init(void);
const char *passkey_namespace(void);
esp_err_t passkey_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len);
esp_err_t passkey_set_blob(nvs_handle_t h, const char *key, const void *in, size_t len);
esp_err_t passkey_get_u8(nvs_handle_t h, const char *key, uint8_t *out);
esp_err_t passkey_set_u8(nvs_handle_t h, const char *key, uint8_t val);
esp_err_t passkey_get_u32(nvs_handle_t h, const char *key, uint32_t *out);
esp_err_t passkey_set_u32(nvs_handle_t h, const char *key, uint32_t val);
