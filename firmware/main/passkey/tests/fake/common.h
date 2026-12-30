#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_STATE -2
#define ESP_ERR_INVALID_ARG -3
#define ESP_ERR_NO_MEM -4
#define ESP_ERR_INVALID_SIZE -5
#define ESP_ERR_INVALID_CRC -6
#define ESP_ERR_NVS_NOT_FOUND -7
#define CONFIG_MUSE_PASSKEY_DEV_UNSAFE 0
#define CONFIG_MBEDTLS_HARDWARE_AES 1
#define CONFIG_MUSE_PASSKEY_HMAC_BLOCK 0
#define ESP_FLASH_ENC_MODE_RELEASE 2
#define EFUSE_BLK_KEY0 4
#define ESP_EFUSE_KEY_PURPOSE_HMAC_UP 8
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
typedef int nvs_handle_t;
typedef int hmac_key_id_t;
typedef int esp_efuse_block_t;
typedef int psa_key_id_t;
typedef int psa_key_attributes_t;
#define PSA_KEY_ATTRIBUTES_INIT 0
#define PSA_SUCCESS 0
#define PSA_KEY_TYPE_AES 1
#define PSA_KEY_USAGE_ENCRYPT 1
#define PSA_KEY_USAGE_DECRYPT 2
#define PSA_ALG_GCM 1
static inline void psa_set_key_type(int*a,int b){(void)a;(void)b;}
static inline void psa_set_key_bits(int*a,int b){(void)a;(void)b;}
static inline void psa_set_key_usage_flags(int*a,int b){(void)a;(void)b;}
static inline void psa_set_key_algorithm(int*a,int b){(void)a;(void)b;}
static inline void psa_reset_key_attributes(int*a){*a=0;}
static inline int psa_crypto_init(void){return 0;}
bool esp_secure_boot_enabled(void);
bool esp_flash_encryption_enabled(void);
int esp_get_flash_encryption_mode(void);
int esp_efuse_get_key_purpose(int b);
bool esp_efuse_get_key_dis_read(int b);
bool esp_efuse_get_key_dis_write(int b);
int esp_hmac_calculate(int id,const void *msg,size_t n,uint8_t *out);
static inline void *heap_caps_malloc(size_t n,int cap){(void)cap;return malloc(n);}
int psa_import_key(const int*a,const uint8_t*key,size_t n,int *id);
int psa_aead_encrypt(int id,int alg,const uint8_t *nonce,size_t nn,const uint8_t *aad,size_t an,const uint8_t *in,size_t n,uint8_t *out,size_t cap,size_t *written);
int psa_aead_decrypt(int id,int alg,const uint8_t *nonce,size_t nn,const uint8_t *aad,size_t an,const uint8_t *in,size_t n,uint8_t *out,size_t cap,size_t *written);
int nvs_get_blob(int h,const char *key,void *out,size_t *n);
int nvs_set_blob(int h,const char *key,const void *in,size_t n);
