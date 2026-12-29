#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Returns zero for meetings that have started. Timestamps are Unix seconds.
uint32_t meeting_minutes(uint32_t now, uint32_t start);

#ifdef __cplusplus
}
#endif
