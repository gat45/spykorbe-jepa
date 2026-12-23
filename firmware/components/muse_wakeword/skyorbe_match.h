#ifndef SKYORBE_MATCH_H
#define SKYORBE_MATCH_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define SKY_BANDS 20
#define SKY_STEPS 24
#define SKY_TEMPLATES 3
#define SKY_FRAMES_MAX 240
#define SKY_FRAMES_MIN 35
typedef struct {int8_t f[SKY_STEPS][SKY_BANDS];uint16_t length;} sky_template_t;
typedef struct {sky_template_t sample[SKY_TEMPLATES];unsigned count;} sky_bank_t;
bool sky_make(sky_template_t *out,const int8_t (*frames)[SKY_BANDS],size_t n);
void sky_features(int8_t dst[SKY_BANDS],const int8_t src[40]);
unsigned sky_distance(const sky_template_t *a,const sky_template_t *b);
bool sky_add(sky_bank_t *b,const sky_template_t *t);
bool sky_match(const sky_bank_t *b,const sky_template_t *t,unsigned threshold);
#endif
