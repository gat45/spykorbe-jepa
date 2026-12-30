#include "secure_store.h"
#include "crypto_util.h"
#include <assert.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>
static uint8_t k[32], record[4096];static size_t used;static bool protected=true,rd=true;
bool esp_secure_boot_enabled(void){return protected;}
bool esp_flash_encryption_enabled(void){return protected;}
int esp_get_flash_encryption_mode(void){return protected?2:0;}
int esp_efuse_get_key_purpose(int b){(void)b;return 8;}
bool esp_efuse_get_key_dis_read(int b){(void)b;return rd;}
bool esp_efuse_get_key_dis_write(int b){(void)b;return true;}
int esp_hmac_calculate(int id,const void *msg,size_t n,uint8_t *out){(void)id;(void)msg;(void)n;memset(out,0xa5,32);return 0;}
int psa_import_key(const int*a,const uint8_t*key,size_t n,int *id){(void)a;assert(n==32);memcpy(k,key,n);*id=1;return 0;}
bool crypto_random(uint8_t *b,size_t n){return RAND_bytes(b,(int)n)==1;}
void crypto_wipe(void *p,size_t n){memset(p,0,n);}
int psa_aead_encrypt(int id,int alg,const uint8_t *nonce,size_t nn,const uint8_t *aad,size_t an,const uint8_t *in,size_t n,uint8_t *out,size_t cap,size_t *written){
    assert(id==1&&alg==1&&nn==12&&cap>=n+16);int l=0,m=0;
    EVP_CIPHER_CTX*c=EVP_CIPHER_CTX_new();
    bool ok=EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),NULL,k,nonce)==1&&EVP_EncryptUpdate(c,NULL,&l,aad,(int)an)==1&&EVP_EncryptUpdate(c,out,&l,in,(int)n)==1&&EVP_EncryptFinal_ex(c,out+l,&m)==1&&EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,out+n)==1;
    EVP_CIPHER_CTX_free(c);*written=n+16;return ok?0:-1;
}
int psa_aead_decrypt(int id,int alg,const uint8_t *nonce,size_t nn,const uint8_t *aad,size_t an,const uint8_t *in,size_t n,uint8_t *out,size_t cap,size_t *written){
    assert(id==1&&alg==1&&nn==12&&n>=16&&cap>=n-16);int l=0,m=0;
    EVP_CIPHER_CTX*c=EVP_CIPHER_CTX_new();
    bool ok=EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),NULL,k,nonce)==1&&EVP_DecryptUpdate(c,NULL,&l,aad,(int)an)==1&&EVP_DecryptUpdate(c,out,&l,in,(int)n-16)==1&&EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,(void*)(in+n-16))==1&&EVP_DecryptFinal_ex(c,out+l,&m)==1;
    EVP_CIPHER_CTX_free(c);*written=n-16;return ok?0:-1;
}
int nvs_set_blob(int h,const char *key,const void *in,size_t n){(void)h;(void)key;assert(n<=sizeof record);memcpy(record,in,n);used=n;return 0;}
int nvs_get_blob(int h,const char *key,void *out,size_t *n){(void)h;(void)key;if(!used)return ESP_ERR_NVS_NOT_FOUND;if(out){assert(*n>=used);memcpy(out,record,used);}*n=used;return 0;}
int main(void){
    protected=false;assert(!passkey_security_ready());protected=true;rd=false;assert(!passkey_security_ready());rd=true;assert(passkey_storage_init()==0);
    uint8_t in[32],out[32],old[64];memset(in,0x33,sizeof in);size_t n=sizeof out;
    assert(passkey_set_blob(1,"master",in,sizeof in)==0&&used==64);memcpy(old,record,used);
    assert(memcmp(record+16,in,32));assert(passkey_get_blob(1,"master",out,&n)==0&&n==32&&!memcmp(in,out,32));
    assert(passkey_set_blob(1,"master",in,sizeof in)==0&&memcmp(old,record,64));
    n=sizeof out;assert(passkey_get_blob(1,"pin_hash",out,&n)==ESP_ERR_INVALID_CRC);
    record[used-1]^=1;n=sizeof out;assert(passkey_get_blob(1,"master",out,&n)==ESP_ERR_INVALID_CRC);
    for(unsigned i=0;i<32;i++)assert(out[i]==0);
    assert(passkey_set_u32(1,"counter",0x01234567)==0);uint32_t v=0;assert(passkey_get_u32(1,"counter",&v)==0&&v==0x01234567);
    assert(passkey_set_u8(1,"retries",7)==0);uint8_t r=0;assert(passkey_get_u8(1,"retries",&r)==0&&r==7);
    used=32;n=32;assert(passkey_get_blob(1,"master",out,&n)!=0); /* no plaintext fallback */
    puts("AES-GCM host backend: round trip, AAD, altered tag, nonce, counters, gates");
}
