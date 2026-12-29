// Standalone desktop host. Blood owns every pixel of the 240x240 image.
#include "face.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int present(SDL_Renderer *renderer, SDL_Texture *texture, time_t meeting) {
    static uint16_t pixels[240 * 240];
    static const uint8_t title[] = "Standup";
    time_t now = time(NULL);
    const struct tm *t = localtime(&now);
    if (!t) return 1;
    uint32_t day = (1900 + t->tm_year) * 10000 + (t->tm_mon + 1) * 100 + t->tm_mday;
    uint32_t seconds = t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
    if (!bloodtime_render((uint8_t *)pixels, sizeof pixels, title, sizeof title - 1,
                          seconds, day, now, meeting, 76, SDL_GetTicks(), 0)) {
        SDL_SetError("Blood rejected frame");
        return 1;
    }
    // SDL textures are native-endian. The watch takes the high byte first.
    for (size_t i = 0; i < 240 * 240; ++i) pixels[i] = SDL_SwapBE16(pixels[i]);
    if (SDL_UpdateTexture(texture, NULL, pixels, 240 * 2) ||
        SDL_RenderCopy(renderer, texture, NULL, NULL)) return 1;
    SDL_RenderPresent(renderer);
    return 0;
}

int main(int argc, char **argv) {
    int once = argc == 2 && !strcmp(argv[1], "--once");
    int failed = 1;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *window = SDL_CreateWindow("BloodTime", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, 480, 480, once ? SDL_WINDOW_HIDDEN : 0);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, -1, 0) : NULL;
    SDL_Texture *texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
        SDL_TEXTUREACCESS_STREAMING, 240, 240) : NULL;
    if (texture) {
        time_t meeting = time(NULL) + 905;
        do {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT ||
                    (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
                    failed = 0;
                    goto done;
                }
            }
            failed = present(renderer, texture, meeting);
            if (once || failed) break;
            SDL_Delay(33);
        } while (1);
    }
done:
    if (failed) fprintf(stderr, "%s\n", SDL_GetError());
    if (texture) SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return failed;
}
