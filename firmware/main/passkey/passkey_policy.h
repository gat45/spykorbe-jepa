#pragma once
#include <stdbool.h>
#include <stdint.h>
#define MUSE_FIDO_MARK UINT32_C(0x46534433)
static inline bool muse_fido_marker_valid(uint32_t a, uint32_t b, bool software_reset)
{
    return software_reset && a == MUSE_FIDO_MARK && b == ~MUSE_FIDO_MARK;
}
