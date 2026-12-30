#pragma once
#include <zlib.h>
#include <stdint.h>
static inline uint32_t esp_rom_crc32_le(uint32_t c,const uint8_t *p,size_t n){return (uint32_t)crc32(c,p,n);}
