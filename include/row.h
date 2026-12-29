#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// The four slices must be disjoint. The atlas lives in flash. Provide 19
// writable scratch bytes and at most 240 pixels, aligned for 16-bit stores.
// Position is y*256 + x. Other inputs follow face.h. A rejected span returns
// zero and the caller must discard its contents. Output uses panel byte order.
uint32_t bloodtime_row(uint16_t *out, size_t pixels,
                       const uint8_t *atlas, size_t atlas_bytes,
                       const uint8_t *title, size_t title_bytes,
                       uint8_t *scratch, size_t scratch_bytes,
                       uint32_t position, uint32_t local_seconds, uint32_t yyyymmdd,
                       uint32_t now, uint32_t start, uint32_t status,
                       uint32_t millis, int32_t celsius_x100);
#ifdef __cplusplus
}
#endif
