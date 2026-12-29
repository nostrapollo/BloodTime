// Generate the flash-resident atlas from the native Blood face.
#include "face-generated.h"
#include <stdio.h>
int main(void) {
    static uint8_t atlas[36500];
    if (bloodtime_atlas(atlas, sizeof atlas) != 1) return 1;
    return fwrite(atlas, 1, sizeof atlas, stdout) != sizeof atlas;
}
