/* Native PS5 title platform glue.
 *
 * The title sandbox mounts the read-only package at /app0 and its persistent
 * writable data at /download0. PacBrew's SDL2 port has a framebuffer video
 * driver and no GPU SDL_Renderer driver: draw through a software renderer on
 * the window surface and publish that surface with SDL_UpdateWindowSurface. */
#ifdef ISSD_PS5

#include "issd_ps5.h"
#include <SDL.h>

const char *issd_ps5_data_dir(void) { return "/download0"; }
const char *issd_ps5_assets_dir(void) { return "/app0/assets"; }
const char *issd_ps5_mods_dir(void) { return "/app0/assets/mods"; }
const char *issd_ps5_rom_path(void) { return "/app0/assets/rom/isss_deluxe.sfc"; }
const char *issd_ps5_home_dir(void) { return "/app0/assets"; }

struct SDL_Window *issd_ps5_create_window(const char *title, int width, int height,
                                          unsigned int flags) {
    SDL_DisplayMode mode;
    int w = 1920, h = 1080;
    if (SDL_GetCurrentDisplayMode(0, &mode) == 0 && mode.w > 0 && mode.h > 0) {
        w = mode.w;
        h = mode.h;
    }
    (void)width;
    (void)height;
    flags &= ~(unsigned int)(SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP |
                              SDL_WINDOW_OPENGL | SDL_WINDOW_VULKAN |
                              SDL_WINDOW_ALLOW_HIGHDPI);
    flags |= SDL_WINDOW_SHOWN;
    return SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                            w, h, flags);
}

struct SDL_Renderer *issd_ps5_create_renderer(struct SDL_Window *window) {
    if (!window) return NULL;
    SDL_Surface *surface = SDL_GetWindowSurface((SDL_Window *)window);
    if (!surface) return NULL;
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(surface);
    if (renderer) SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    return renderer;
}

void issd_ps5_present(struct SDL_Window *window, struct SDL_Renderer *renderer) {
    if (renderer) SDL_RenderPresent((SDL_Renderer *)renderer);
    if (window) SDL_UpdateWindowSurface((SDL_Window *)window);
}

#else

/* Keep ISO C translation units non-empty on other platforms. */
typedef int IssdPs5GlueUnused;

#endif
