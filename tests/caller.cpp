#include "watch.h"

// Keep the call boundary in the linked test, even with size optimization.
extern "C" uint32_t from_cpp(uint32_t now, uint32_t start) {
    return meeting_minutes(now, start);
}
