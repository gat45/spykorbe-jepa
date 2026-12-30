#include "secure_store.h"
#include "sdkconfig.h"
#include "crypto_util.h"
#include "esp_hmac.h"
#include "esp_efuse.h"
#include "esp_secure_boot.h"
#include "esp_flash_encrypt.h"
#include "esp_heap_caps.h"
#include "psa/crypto.h"
#include <stdlib.h>
#include <string.h>

#define NONCE_BYTES 12u
#define TAG_BYTES 16u
#define FORMAT_BYTES 4u
#define OVERHEAD (NONCE_BYTES + TAG_BYTES + FORMAT_BYTES)
#define MAX_VALUE 2048u
#if !CONFIG_MUSE_PASSKEY_DEV_UNSAFE
static const uint8_t format[FORMAT_BYTES] = {'F','G','0','1'};
static const char label[] = "SpykOrbe/FIDO2/NVS/AES256GCM/v1";
static psa_key_id_t key_id;
#endif

bool passkey_security_ready(void)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    /* Never allow a development image to enrol on a secured device. */
    return !esp_secure_boot_enabled() && !esp_flash_encryption_enabled();
#else
#if CONFIG_MBEDTLS_HARDWARE_AES
    esp_efuse_block_t block=(esp_efuse_block_t)(EFUSE_BLK_KEY0+CONFIG_MUSE_PASSKEY_HMAC_BLOCK);
    return esp_secure_boot_enabled() &&
           esp_get_flash_encryption_mode() == ESP_FLASH_ENC_MODE_RELEASE &&
           esp_efuse_get_key_purpose(block) == ESP_EFUSE_KEY_PURPOSE_HMAC_UP &&
           esp_efuse_get_key_dis_read(block) && esp_efuse_get_key_dis_write(block);
#else
    return false;
#endif
#endif
}
const char *passkey_namespace(void)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return "fido";
#else
    return "fido_sec";
#endif
}
esp_err_t passkey_storage_init(void)
{
    if (!passkey_security_ready()) return ESP_ERR_INVALID_STATE;
    if (psa_crypto_init() != PSA_SUCCESS) return ESP_FAIL;
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return ESP_OK;
#else
    /* Pre-provisioned HMAC_UP block only. Never burn eFuses from firmware. */
    uint8_t key[32] = {0};
    esp_err_t err = esp_hmac_calculate((hmac_key_id_t)CONFIG_MUSE_PASSKEY_HMAC_BLOCK,
                                     label, sizeof(label)-1, key);
    if (err == ESP_OK) {
        psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&a, PSA_KEY_TYPE_AES);
        psa_set_key_bits(&a, 256);
        psa_set_key_usage_flags(&a, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
        psa_set_key_algorithm(&a, PSA_ALG_GCM);
        if (psa_import_key(&a, key, sizeof(key), &key_id) != PSA_SUCCESS) err = ESP_FAIL;
        psa_reset_key_attributes(&a);
    }
    crypto_wipe(key, sizeof(key));
    return err;
#endif
}

esp_err_t passkey_set_blob(nvs_handle_t h, const char *key, const void *in, size_t len)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return nvs_set_blob(h, key, in, len);
#else
    if (!key_id || !key || !in || !len || len > MAX_VALUE || strlen(key) > 15) return ESP_ERR_INVALID_ARG;
    uint8_t *buf = heap_caps_malloc(len+OVERHEAD, MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    if (!buf) return ESP_ERR_NO_MEM;
    esp_err_t err = ESP_FAIL;
    size_t written = 0;
    memcpy(buf, format, FORMAT_BYTES);
    if (crypto_random(buf+FORMAT_BYTES, NONCE_BYTES) &&
        psa_aead_encrypt(key_id, PSA_ALG_GCM, buf+FORMAT_BYTES, NONCE_BYTES,
                         (const uint8_t *)key, strlen(key), in, len,
                         buf+FORMAT_BYTES+NONCE_BYTES, len+TAG_BYTES, &written) == PSA_SUCCESS &&
        written == len+TAG_BYTES)
        err = nvs_set_blob(h, key, buf, len+OVERHEAD);
    crypto_wipe(buf, len+OVERHEAD);
    free(buf);
    return err;
#endif
}
esp_err_t passkey_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return nvs_get_blob(h, key, out, len);
#else
    if (!key_id || !key || !out || !len || !*len || *len > MAX_VALUE || strlen(key)>15) return ESP_ERR_INVALID_ARG;
    size_t cap=*len, count=0;
    esp_err_t err = nvs_get_blob(h, key, NULL, &count);
    if (err != ESP_OK) return err;
    if (count <= OVERHEAD || count > cap+OVERHEAD) return ESP_ERR_INVALID_SIZE;
    uint8_t *buf=heap_caps_malloc(count,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    if (!buf) return ESP_ERR_NO_MEM;
    size_t got=count, plain=0;
    err=nvs_get_blob(h,key,buf,&got);
    if (err == ESP_OK) {
        if (got != count || memcmp(buf,format,FORMAT_BYTES) ||
            psa_aead_decrypt(key_id,PSA_ALG_GCM,buf+FORMAT_BYTES,NONCE_BYTES,
                             (const uint8_t *)key,strlen(key),buf+FORMAT_BYTES+NONCE_BYTES,
                             count-FORMAT_BYTES-NONCE_BYTES,out,cap,&plain) != PSA_SUCCESS ||
            plain != count-OVERHEAD) err=ESP_ERR_INVALID_CRC;
        else *len=plain;
    }
    if (err != ESP_OK) crypto_wipe(out,cap);
    crypto_wipe(buf,count);
    free(buf);
    return err;
#endif
}
esp_err_t passkey_get_u8(nvs_handle_t h,const char *key,uint8_t *out)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return nvs_get_u8(h,key,out);
#else
    size_t n=1;
    esp_err_t err=passkey_get_blob(h,key,out,&n);
    return err==ESP_OK && n!=1 ? ESP_ERR_INVALID_SIZE : err;
#endif
}
esp_err_t passkey_set_u8(nvs_handle_t h,const char *key,uint8_t val)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return nvs_set_u8(h,key,val);
#else
    return passkey_set_blob(h,key,&val,1);
#endif
}
esp_err_t passkey_get_u32(nvs_handle_t h,const char *key,uint32_t *out)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return nvs_get_u32(h,key,out);
#else
    uint8_t b[4]; size_t n=4;
    esp_err_t err=passkey_get_blob(h,key,b,&n);
    if (err!=ESP_OK) return err;
    if (n!=4) return ESP_ERR_INVALID_SIZE;
    *out=(uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
    return ESP_OK;
#endif
}
esp_err_t passkey_set_u32(nvs_handle_t h,const char *key,uint32_t val)
{
#if CONFIG_MUSE_PASSKEY_DEV_UNSAFE
    return nvs_set_u32(h,key,val);
#else
    uint8_t b[4]={(uint8_t)val,(uint8_t)(val>>8),(uint8_t)(val>>16),(uint8_t)(val>>24)};
    return passkey_set_blob(h,key,b,sizeof b);
#endif
}
