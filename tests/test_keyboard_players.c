/* Two players on one keyboard, from the overlay menu: the Keyboard page edits
 * whichever player is selected, the count can be switched, a key one player
 * uses is refused to the other, and Reset restores only the player shown. */
#include "issd_menu.h"
#include "issd_controls.h"
#include "issd_config.h"
#include "issd_mod.h"
#include "issd_save.h"
#include "issd_match.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

uint8_t g_ram[0x20000];
static void reset_input(void) { }
bool issd_save_to_slot(int s, const char *l) { (void)s; (void)l; return true; }
bool issd_load_from_slot(int s) { (void)s; return true; }
bool issd_save_get_info(int s, char *o, size_t n) { (void)s; snprintf(o, n, "Empty Slot"); return false; }
bool issd_save_continue_info(char *o, size_t n) { snprintf(o, n, "Cup checkpoint"); return false; }
bool issd_save_continue(void) { return false; }
const char *issd_save_error(void) { return "Invalid autosave"; }
bool issd_save_is_legacy(int s) { (void)s; return false; }
bool issd_load_from_slot_confirmed(int s, bool allow) { (void)s; (void)allow; return true; }
void issd_touch_set_pad_visible(bool visible) { (void)visible; }
void issd_touch_set_layout(const int *x, const int *y, const int *s) { (void)x; (void)y; (void)s; }
int issd_touch_rects(const void **out) { (void)out; return 0; }
bool issd_touch_center(int c, int *x, int *y) { (void)c; (void)x; (void)y; return false; }
void issd_request_quit(void) { }
void issd_restart_application(void) { }
bool issd_save_match_favorite(const void *p, size_t n, const char *l) { (void)p; (void)n; (void)l; return false; }
bool issd_save_read_match_favorite(void **p, size_t *n) { *p = NULL; *n = 0; return false; }
bool issd_save_match_favorite_info(char *o, size_t n) { snprintf(o, n, "No favorite"); return false; }

static uint32_t g_fb[256 * 224];

static void capture(int row, int scancode) {
    g_overlay_menu.current_item = row;
    issd_menu_confirm();
    assert(issd_menu_binding_capture());
    assert(issd_menu_capture_key(scancode));
    assert(!issd_menu_binding_capture());
}

int main(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_match_init(g_ram, &g_issd_config, NULL, NULL);
    issd_menu_init();
    issd_menu_set_input_reset_callback(reset_input);
    issd_menu_open();
    issd_controls_open();
    g_overlay_menu.current_item = 16;
    issd_menu_confirm();
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_KEYBOARD);

    /* Out of the box: one keyboard player, P2's keys already chosen. */
    assert(g_issd_config.keyboard_players == 1);
    assert(g_issd_config.key_p2_b == 55 && g_issd_config.key_p2_up == 82);

    /* P1's page behaves as it always did. */
    capture(0, 5);
    assert(g_issd_config.key_p1_b == 5);

    /* Switch on the second player and move the page to P2's keys. */
    g_overlay_menu.current_item = 13;
    issd_menu_navigate_right();
    assert(g_issd_config.keyboard_players == 2);
    g_overlay_menu.current_item = 12;
    issd_menu_navigate_right();

    capture(1, 5);                                   /* P1's key: refused */
    assert(g_issd_config.key_p2_y == 54);
    capture(1, 9);
    assert(g_issd_config.key_p2_y == 9 && g_issd_config.key_p1_y != 9);
    assert(g_issd_config.key_p1_b == 5);

    /* Reset restores P2's keys only. */
    g_overlay_menu.current_item = 14;
    issd_menu_confirm();
    assert(g_issd_config.key_p2_y == 54 && g_issd_config.key_p2_up == 82);
    assert(g_issd_config.key_p1_b == 5);

    /* Back to P1: its reset restores P1's own defaults. */
    g_overlay_menu.current_item = 12;
    issd_menu_navigate_right();
    g_overlay_menu.current_item = 14;
    issd_menu_confirm();
    assert(g_issd_config.key_p1_b == 29 && g_issd_config.key_p2_y == 54);

    /* With one player again, P1 may take a key P2 holds. */
    g_overlay_menu.current_item = 13;
    issd_menu_navigate_right();
    assert(g_issd_config.keyboard_players == 1);
    capture(1, 54);
    assert(g_issd_config.key_p1_y == 54);

    /* Switching back to 2 when keys overlap notifies the player. */
    g_overlay_menu.current_item = 13;
    issd_menu_navigate_right();
    assert(g_issd_config.keyboard_players == 2);
    assert(issd_menu_has_notification());

    /* Re-opening controls resets keyboard player selection to P1. */
    issd_controls_open();
    g_overlay_menu.current_item = 16;
    issd_menu_confirm();
    g_overlay_menu.current_item = 14;
    issd_menu_confirm();
    assert(g_issd_config.key_p1_y == 6);

    issd_menu_render(g_fb, 256, 224);
    return 0;
}
