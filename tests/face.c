// Check the documented API against the compiler's declarations as well.
#include "face.h"
#include "face-generated.h"
#include <stdio.h>
#include <string.h>

enum { ROW = 480, BYTES = ROW * 240, GUARD = 32 };
static uint8_t guarded[BYTES + 2 * GUARD], reference[BYTES];
static uint8_t *const frame = guarded + GUARD;

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL at line %d: %s (Blood trap %d)\n", __LINE__, #condition, blood_last_trap_code()); \
    return 1; \
} } while (0)

static int render(const char *title, uint32_t time, uint32_t date, uint32_t delta,
                  uint32_t status, uint32_t ms) {
    const uint32_t now = 1800000000;
    memset(guarded, 0xc3, sizeof guarded);
    if (bloodtime_render(frame, BYTES, (const uint8_t *)title, strlen(title),
                         time, date, now, delta ? now + delta : 0, status, ms, -150) != 1) return 0;
    for (size_t i = 0; i < GUARD; ++i) {
        if (guarded[i] != 0xc3 || guarded[GUARD + BYTES + i] != 0xc3) return 0;
    }
    return 1;
}

static int changed(int first, int end) {
    return memcmp(reference + ROW * first, frame + ROW * first, ROW * (end - first)) != 0;
}

int main(void) {
    const uint32_t date = 20261229, time = 13 * 3600 + 5 * 60;
    CHECK(render("Design", time, date, 61, 65, 100));
    memcpy(reference, frame, BYTES);
    CHECK(render("Design", time, date, 61, 65, 100));
    CHECK(!changed(0, 240));
    CHECK(render("Design", time, date, 61, 65, 1300));
    CHECK(changed(80, 150) && !changed(150, 240));
    CHECK(render("Design", time + 60, date, 61, 65, 100));
    CHECK(changed(18, 70) && !changed(150, 240));
    CHECK(render("Design", time, date, 61, 65 | 0x1000, 100));
    CHECK(changed(18, 70));
    CHECK(render("Design", time, date, 61, 82 | 0xf00, 100));
    CHECK(changed(0, 4) && changed(5, 17) && changed(160, 175));
    CHECK(render("Design", time, 20270101, 61, 65, 100));
    CHECK(changed(160, 175) && !changed(0, 150));
    CHECK(render("Lunch", time, date, 61, 65, 100));
    CHECK(changed(197, 211));
    CHECK(render("Design", time, date, 60, 65, 100));
    CHECK(changed(197, 211) && !changed(0, 197));
    CHECK(render("Design", time, date, 61, 65 | 0x8000, 100));
    CHECK(!changed(0, 240)); // Meeting takes priority over weather.
    CHECK(render("", time, date, 0, 65, 100));
    memcpy(reference, frame, BYTES);
    CHECK(render("", time, date, 0, 65 | 0x8000, 100));
    CHECK(changed(197, 211));
    CHECK(render("a long title exceeding the available width", 86399, 20261231,
                 12000, 100, UINT32_MAX));
    // Exercise every digit and both midnight and noon, including detached drops.
    for (unsigned hour = 0; hour < 24; ++hour)
        for (unsigned minute = 0; minute < 60; minute += 7)
            CHECK(render("Standup", hour * 3600 + minute * 60, date, 1, 65, hour * 311 + minute * 87));

    memset(guarded, 0xa7, sizeof guarded);
    CHECK(!bloodtime_render(frame, BYTES - 1, NULL, 0, time, date, 0, 0, 0, 0, 0));
    CHECK(!bloodtime_render(frame, BYTES, NULL, 0, 86400, date, 0, 0, 0, 0, 0));
    for (size_t i = 0; i < sizeof guarded; ++i) CHECK(guarded[i] == 0xa7);
    puts("PASS: native Blood watch face, animation and buffer boundaries");
    return 0;
}
