// Render a frame through the native build of exactly the same row function.
#include "row.h"
#include "row-generated.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
    static uint8_t atlas[36500], scratch[19];
    static uint16_t row[240];
    if (argc != 9 || fread(atlas, 1, sizeof atlas, stdin) != sizeof atlas) return 1;
    const uint8_t *title = (const uint8_t *)argv[1];
    uint32_t args[6];
    for (unsigned i = 0; i < 6; ++i) args[i] = strtoul(argv[2+i], NULL, 10);
    for (unsigned y = 0; y < 240; ++y) {
        if (!bloodtime_row(row, 240, atlas, sizeof atlas, title, strlen(argv[1]), scratch,
                           sizeof scratch, y * 256, args[0], args[1], args[2], args[3],
                           args[4], args[5], atoi(argv[8]))) return 2;
        if (fwrite(row, sizeof row, 1, stdout) != 1) return 3;
    }
}
