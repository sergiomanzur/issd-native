#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Native PS5 (ShadowMountPlus title) platform glue. Kept out of the desktop
 * and Android paths; every declaration is only used from #ifdef ISSD_PS5
 * blocks, so the other targets do not depend on SDL types here. */

#ifdef ISSD_PS5

#ifdef __cplusplus
extern "C" {
#endif

struct SDL_Window;
struct SDL_Renderer;

const char *issd_ps5_data_dir(void);
const char *issd_ps5_assets_dir(void);
const char *issd_ps5_mods_dir(void);
const char *issd_ps5_rom_path(void);
const char *issd_ps5_home_dir(void);

/* The PS5 SDL video driver exposes a framebuffer window surface and a
 * software renderer, not SDL_Renderer drivers. Describing these operations
 * here keeps the desktop and PS5 hosts using the same draw calls. */
struct SDL_Window *issd_ps5_create_window(const char *title, int width, int height,
                                          unsigned int flags);
struct SDL_Renderer *issd_ps5_create_renderer(struct SDL_Window *window);
void issd_ps5_present(struct SDL_Window *window, struct SDL_Renderer *renderer);

#ifdef __cplusplus
}
#endif

#endif
