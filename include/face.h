#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A complete 240 x 240 RGB565 frame, most significant byte first.
// Input and output must not overlap. Returns 1 on success, 0 on invalid input.
// local_seconds is wall-clock time since midnight. now and start are Unix
// seconds. A zero start means no upcoming event. Title bytes are printable ASCII.
// Status bits 0..7 encode battery percent. Bits 8..12 are charging, connected,
// alarm enabled, unread notification and 12-hour clock, respectively.
// Bits 13..15 select Fahrenheit, night and weather available. Bits 16..23
// contain the weather icon ID (0..8, 255 unknown). Temperature is in 0.01 C.
uint32_t bloodtime_render(uint8_t *pixels, size_t pixel_bytes,
                          const uint8_t *title, size_t title_bytes,
                          uint32_t local_seconds, uint32_t yyyymmdd,
                          uint32_t now, uint32_t start,
                          uint32_t status, uint32_t millis, int32_t celsius_x100);
#ifdef __cplusplus
}
#endif
