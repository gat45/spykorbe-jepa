#pragma once
#include "cortex.h"
#include <stddef.h>

#if ORB_RLS38
#define ORB_KEY "brain38"
#define ORB_SCHEMA 0x4f524202u
#define ORB_W_LIMIT 16.f
#else
#define ORB_KEY "brain1"
#define ORB_SCHEMA 0x4f524201u
#define ORB_W_LIMIT 1000.f
#endif
// Bump schema when features or the trained model change. No poses or credentials.
typedef struct {
    uint32_t schema, large;
    float w[4][ORB_D];
    uint32_t checksum;
} OrbMemory;

static inline uint32_t orb_checksum(const OrbMemory *m) {
    const unsigned char *p=(const unsigned char *)m;
    uint32_t h=2166136261u;
    for(size_t i=0;i<offsetof(OrbMemory,checksum);i++) h=(h^p[i])*16777619u;
    return h;
}
#ifdef CONFIG_MUSE_BOARD_WAVESHARE_S3_18
static const OrbNet *orb_net_for_save(const Orb *o);
#else
static inline const OrbNet *orb_net_for_save(const Orb *o) { return &o->net[o->large]; }
#endif
static inline int orb_pack(OrbMemory *m,const Orb *o) {
    if(o->large>1) return 0;
    const OrbNet *net=orb_net_for_save(o);
    for(unsigned j=0;j<4;j++) for(unsigned k=0;k<ORB_D;k++) {
        float w=net->w[j][k];
        if(!isfinite(w) || fabsf(w)>ORB_W_LIMIT) return 0;
    }
    m->schema=ORB_SCHEMA;
    m->large=o->large;
    memcpy(m->w,net->w,sizeof(m->w));
    m->checksum=orb_checksum(m);
    return 1;
}
static inline int orb_restore(Orb *o,const OrbMemory *m) {
    if(m->schema!=ORB_SCHEMA || m->large>1 || m->checksum!=orb_checksum(m)) return 0;
    for(unsigned j=0;j<4;j++) for(unsigned k=0;k<ORB_D;k++)
        if(!isfinite(m->w[j][k]) || fabsf(m->w[j][k])>ORB_W_LIMIT) return 0;
    memset(o,0,sizeof(*o));
    o->large=m->large;
    memcpy(o->net[o->large].w,m->w,sizeof(m->w));
    return 1;
}

#if ORB_DEVICE_EXTRAS
#include "nvs.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
static uint32_t orb_saved;
static bool orb_readonly;
static void orb_load(Orb *o) {
    nvs_handle_t h;
    OrbMemory m;
    size_t n=sizeof(m);
    esp_err_t e=nvs_open("spykorbe",NVS_READONLY,&h);
    if(e==ESP_OK) {
        e=nvs_get_blob(h,ORB_KEY,&m,&n);
        nvs_close(h);
    }
    if(e==ESP_ERR_NVS_NOT_FOUND) return;
    if(e==ESP_OK && n==sizeof(m) && orb_restore(o,&m)) {
        orb_saved=m.checksum;
        ESP_LOGI("spykorbe","memory restored n=%u",100+100*o->large);
    } else {
        orb_readonly=true;
        ESP_LOGW("spykorbe","memory unreadable, writes disabled");
    }
}
static void orb_save(const Orb *o) {
    OrbMemory m;
    if(!orb_pack(&m,o)) return;
    if(orb_readonly || m.checksum==orb_saved) return;
    nvs_stats_t stats;
    if(nvs_get_stats(NULL,&stats)!=ESP_OK || stats.free_entries<128) {
        ESP_LOGW("spykorbe","memory skipped, reserve for Muse");
        return;
    }
    nvs_handle_t h;
    esp_err_t e=nvs_open("spykorbe",NVS_READWRITE,&h);
    if(e==ESP_OK) {
        e=nvs_set_blob(h,ORB_KEY,&m,sizeof(m));
        if(e==ESP_OK) e=nvs_commit(h);
        nvs_close(h);
    }
    if(e==ESP_OK) orb_saved=m.checksum;
    ESP_LOGI("spykorbe","memory commit=%s",esp_err_to_name(e));
}
static void orb_stats(void) {
    const unsigned ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    ESP_LOGI("spykorbe","ram=%u min=%u block=%u psram=%u stack=%u",
        (unsigned)heap_caps_get_free_size(ram),(unsigned)heap_caps_get_minimum_free_size(ram),
        (unsigned)heap_caps_get_largest_free_block(ram),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
#endif
