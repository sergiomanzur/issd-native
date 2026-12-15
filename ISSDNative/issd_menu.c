#include "issd_visual.h"
#include "issd_menu.h"
#include "issd_controls.h"
#include "issd_match_menu.h"
#include "issd_match.h"
#include "issd_password_ui.h"
#include "issd_config.h"
#include "issd_save.h"
#include "issd_mod.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "issd_hd.h"
#include "issd_android.h"
#include "issd_touch.h"

extern uint8_t g_ram[0x20000];

static const char *get_mods_dir(void) {
#ifdef ISSD_ANDROID
    return issd_android_mods_dir();
#else
    return "mods";
#endif
}

IssdOverlayMenu g_overlay_menu;

/* 8x8 Basic ASCII font (32-127) bitmap table */
const uint8_t g_issd_font8x8[96][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 32 ' ' */
    {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, /* 33 '!' */
    {0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00}, /* 34 '"' */
    {0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00}, /* 35 '#' */
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, /* 36 '$' */
    {0x00,0x66,0xA6,0xD8,0x1B,0x65,0x66,0x00}, /* 37 '%' */
    {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00}, /* 38 '&' */
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, /* 39 ''' */
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, /* 40 '(' */
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, /* 41 ')' */
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* 42 '*' */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* 43 '+' */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, /* 44 ',' */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* 45 '-' */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* 46 '.' */
    {0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0x00}, /* 47 '/' */
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, /* 48 '0' */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* 49 '1' */
    {0x3C,0x66,0x06,0x0C,0x18,0x30,0x7E,0x00}, /* 50 '2' */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* 51 '3' */
    {0x06,0x0E,0x1E,0x36,0x66,0x7F,0x06,0x00}, /* 52 '4' */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* 53 '5' */
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00}, /* 54 '6' */
    {0x7E,0x66,0x06,0x0C,0x18,0x18,0x18,0x00}, /* 55 '7' */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* 56 '8' */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* 57 '9' */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, /* 58 ':' */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00}, /* 59 ';' */
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}, /* 60 '<' */
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, /* 61 '=' */
    {0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}, /* 62 '>' */
    {0x3C,0x66,0x06,0x0C,0x18,0x00,0x18,0x00}, /* 63 '?' */
    {0x3C,0x66,0x6E,0x6E,0x60,0x62,0x3C,0x00}, /* 64 '@' */
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, /* 65 'A' */
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, /* 66 'B' */
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, /* 67 'C' */
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, /* 68 'D' */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, /* 69 'E' */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, /* 70 'F' */
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3C,0x00}, /* 71 'G' */
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* 72 'H' */
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* 73 'I' */
    {0x1E,0x0C,0x0C,0x0C,0x0C,0x6C,0x38,0x00}, /* 74 'J' */
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, /* 75 'K' */
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, /* 76 'L' */
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}, /* 77 'M' */
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, /* 78 'N' */
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 79 'O' */
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, /* 80 'P' */
    {0x3C,0x66,0x66,0x66,0x6E,0x3C,0x0E,0x00}, /* 81 'Q' */
    {0x7C,0x66,0x66,0x7C,0x78,0x6C,0x66,0x00}, /* 82 'R' */
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, /* 83 'S' */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* 84 'T' */
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 85 'U' */
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, /* 86 'V' */
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* 87 'W' */
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, /* 88 'X' */
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, /* 89 'Y' */
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, /* 90 'Z' */
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, /* 91 '[' */
    {0xC0,0x60,0x30,0x18,0x0C,0x06,0x02,0x00}, /* 92 '\' */
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, /* 93 ']' */
    {0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00}, /* 94 '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00}, /* 95 '_' */
    {0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, /* 96 '`' */
    {0x00,0x00,0x3C,0x06,0x3E,0x66,0x3B,0x00}, /* 97 'a' */
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}, /* 98 'b' */
    {0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00}, /* 99 'c' */
    {0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}, /* 100 'd' */
    {0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}, /* 101 'e' */
    {0x1C,0x30,0x7C,0x30,0x30,0x30,0x30,0x00}, /* 102 'f' */
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x3C}, /* 103 'g' */
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}, /* 104 'h' */
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}, /* 105 'i' */
    {0x0C,0x00,0x1C,0x0C,0x0C,0x0C,0x6C,0x38}, /* 106 'j' */
    {0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}, /* 107 'k' */
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* 108 'l' */
    {0x00,0x00,0x66,0x7F,0x7F,0x6B,0x63,0x00}, /* 109 'm' */
    {0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}, /* 110 'n' */
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, /* 111 'o' */
    {0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}, /* 112 'p' */
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x07}, /* 113 'q' */
    {0x00,0x00,0x5C,0x66,0x60,0x60,0x60,0x00}, /* 114 'r' */
    {0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}, /* 115 's' */
    {0x18,0x18,0x7E,0x18,0x18,0x18,0x0C,0x00}, /* 116 't' */
    {0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}, /* 117 'u' */
    {0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}, /* 118 'v' */
    {0x00,0x00,0x63,0x6B,0x7F,0x3E,0x36,0x00}, /* 119 'w' */
    {0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}, /* 120 'x' */
    {0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x3C}, /* 121 'y' */
    {0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}, /* 122 'z' */
    {0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}, /* 123 '{' */
    {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* 124 '|' */
    {0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}, /* 125 '}' */
    {0x76,0xDC,0x00,0x00,0x00,0x00,0x00,0x00}, /* 126 '~' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}  /* 127 */
};

#define ARRAY_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* List pages are tables of row ids. Layout, navigation, hit testing and
 * drawing all walk the same table, so reordering the menu is an edit to the
 * table and nothing else needs to learn where a row went. Code outside this
 * file asks for a row by id (issd_menu_focus_row) rather than by position.
 *
 * Top level: what a player reaches for during a match, then one entry per
 * settings area. Each area owns its page. */
static const IssdMenuRow k_main_rows[] = {
    ISSD_ROW_RESUME, ISSD_ROW_RESTART_MATCH, ISSD_ROW_BACK_TO_MAIN,
    ISSD_ROW_CONTINUE, ISSD_ROW_SAVE_STATE, ISSD_ROW_LOAD_STATE, ISSD_ROW_VOLUME,
    ISSD_ROW_OPEN_DISPLAY, ISSD_ROW_OPEN_GRAPHICS, ISSD_ROW_OPEN_CONTROLS,
    ISSD_ROW_OPEN_GAMEPLAY, ISSD_ROW_OPEN_MODS, ISSD_ROW_OPEN_PASSWORD,
    ISSD_ROW_OPEN_SYSTEM, ISSD_ROW_QUIT
};
static const IssdMenuRow k_display_rows[] = {
    ISSD_ROW_HEADER_PICTURE, ISSD_ROW_ASPECT, ISSD_ROW_WIDESCREEN,
    ISSD_ROW_FILTER, ISSD_ROW_INTERNAL_RES,
    ISSD_ROW_HEADER_PERFORMANCE, ISSD_ROW_TARGET_FPS, ISSD_ROW_VSYNC,
    ISSD_ROW_SHOW_FPS,
    ISSD_ROW_BACK
};
static const IssdMenuRow k_system_rows[] = {
#ifdef ISSD_ANDROID
    ISSD_ROW_HEADER_FILES, ISSD_ROW_PICK_ROM, ISSD_ROW_PICK_MODS_FOLDER,
#endif
    ISSD_ROW_HEADER_ADVANCED, ISSD_ROW_DEBUG_JPN,
    ISSD_ROW_HEADER_SESSION, ISSD_ROW_SAVE_RESTART,
    ISSD_ROW_BACK
};

static const IssdMenuRow *list_rows(IssdMenuPage page, int *count) {
    switch (page) {
    case ISSD_MENU_PAGE_MAIN:    *count = ARRAY_COUNT(k_main_rows);    return k_main_rows;
    case ISSD_MENU_PAGE_DISPLAY: *count = ARRAY_COUNT(k_display_rows); return k_display_rows;
    case ISSD_MENU_PAGE_SYSTEM:  *count = ARRAY_COUNT(k_system_rows);  return k_system_rows;
    default: *count = 0; return NULL;
    }
}
static bool page_is_list(IssdMenuPage page) {
    int count;
    return list_rows(page, &count) != NULL;
}
/* Pages with long labels get the wide 400-pixel canvas. */
static bool page_is_wide(IssdMenuPage page) {
    return page_is_list(page) || page == ISSD_MENU_PAGE_GRAPHICS ||
           page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW;
}
static bool row_is_header(IssdMenuRow row) {
    return row == ISSD_ROW_HEADER_PICTURE || row == ISSD_ROW_HEADER_PERFORMANCE ||
           row == ISSD_ROW_HEADER_FILES || row == ISSD_ROW_HEADER_ADVANCED ||
           row == ISSD_ROW_HEADER_SESSION;
}
static IssdMenuRow list_row_at(IssdMenuPage page, int index) {
    int count;
    const IssdMenuRow *rows = list_rows(page, &count);
    return rows && index >= 0 && index < count ? rows[index] : ISSD_ROW_NONE;
}
IssdMenuRow issd_menu_current_row(void) {
    return list_row_at(g_overlay_menu.page, g_overlay_menu.current_item);
}
static int s_legacy_confirm_slot = -2;
static bool s_continue_dirty = true, s_continue_available;
static char s_continue_info[128];
static bool s_slot_dirty = true, s_slot_available;
static int s_slot_index = -2;
static char s_slot_info[64];
static void (*s_prepare_save_context)(void);
static void (*s_reset_input)(void);
void issd_menu_set_input_reset_callback(void (*callback)(void)) { s_reset_input = callback; }

void issd_menu_set_save_context_callback(void (*callback)(void)) {
    s_prepare_save_context = callback;
}

void issd_menu_refresh_continue(void) { s_continue_dirty = s_slot_dirty = true; }

static void refresh_slot_info(void) {
    if (!s_slot_dirty && s_slot_index == g_overlay_menu.current_slot) return;
    s_slot_index = g_overlay_menu.current_slot;
    s_slot_available = issd_save_get_info(s_slot_index, s_slot_info, sizeof(s_slot_info));
    s_slot_dirty = false;
}

static void refresh_continue_info(void) {
    if (!s_continue_dirty) return;
    s_continue_available = issd_save_continue_info(s_continue_info, sizeof(s_continue_info));
    s_continue_dirty = false;
}

/* The mod list is one row per pack, roster packs first, then tile packs,
 * then the actions. Everything is addressed by row index so the same
 * navigation code serves both kinds. */
static int mods_roster_count(void) { return issd_mod_get_pack_count(); }
static int mods_tile_count(void)   { return issd_hd_available_count(); }
static int mods_row_count(void) {
    /* two headers, the packs, then Apply and Back */
    return 2 + mods_roster_count() + mods_tile_count() + 2;
}

/* Rows that are only labels: the cursor skips over them. */
static bool mods_row_is_header(int row) {
    return row == 0 || row == 1 + mods_roster_count();
}

static int mods_row_apply(void)  { return mods_row_count() - 2; }
static int mods_row_back(void)   { return mods_row_count() - 1; }

/* Remember the stack in the config. It is what a restart reads, and a
 * restart is the only moment a roster mod can take effect. */
static void mods_store_selection(void) {
    issd_mod_enabled_list(g_issd_config.active_mod_packs,
                          sizeof(g_issd_config.active_mod_packs));
    issd_hd_enabled_list(g_issd_config.hd_texture_packs,
                         sizeof(g_issd_config.hd_texture_packs));
}

static void mods_toggle_row(int row) {
    const int rosters = mods_roster_count();
    if (row >= 1 && row < 1 + rosters) {
        const int i = row - 1;
        issd_mod_set_pack_enabled(i, !issd_mod_is_pack_enabled(i));
    } else {
        const int i = row - (2 + rosters);
        if (i < 0 || i >= mods_tile_count()) return;
        issd_hd_set_enabled(i, !issd_hd_is_enabled(i));
        /* Tiles are only images, so they can be swapped without a restart
         * and the change is visible the moment the menu closes. */
        issd_hd_apply(get_mods_dir());
        issd_mod_result_note_tiles(issd_hd_texture_count());
    }
    mods_store_selection();
}

static void mods_open(void) {
    issd_hd_scan_packs(get_mods_dir());   /* pick up anything dropped in since boot */
    issd_hd_enable_from_list(g_issd_config.hd_texture_packs);
    g_overlay_menu.page = ISSD_MENU_PAGE_MODS;
    g_overlay_menu.current_item = 1;
    g_overlay_menu.scroll = 0;
}

/* What the main menu's Mods row says: enough to know whether anything is
 * on without opening the page. */
static const char *issd_menu_mods_label(void) {
    static char label[40];
    const int rosters = issd_mod_enabled_count();
    const int tiles = issd_hd_enabled_count();
    if (!rosters && !tiles) return "none";
    if (rosters && tiles) snprintf(label, sizeof label, "%d + %d tile", rosters, tiles);
    else if (rosters)     snprintf(label, sizeof label, "%d pack%s", rosters, rosters == 1 ? "" : "s");
    else                  snprintf(label, sizeof label, "%d tile pack%s", tiles, tiles == 1 ? "" : "s");
    return label;
}

static void DrawChar(uint32_t *fb, int fb_w, int fb_h, int x, int y, char c, uint32_t color) {
    if (c < 32 || c > 126) c = ' ';
    const uint8_t *glyph = g_issd_font8x8[c - 32];
    for (int row = 0; row < 8; row++) {
        int py = y + row;
        if (py < 0 || py >= fb_h) continue;
        uint8_t bits = glyph[row];
        for (int col = 0; col < 8; col++) {
            int px = x + col;
            if (px < 0 || px >= fb_w) continue;
            if (bits & (0x80 >> col)) {
                fb[py * fb_w + px] = color;
            }
        }
    }
}

static void DrawString(uint32_t *fb, int fb_w, int fb_h, int x, int y, const char *str, uint32_t color) {
    if (!str) return;
    int cur_x = x;
    while (*str) {
        DrawChar(fb, fb_w, fb_h, cur_x, y, *str, color);
        cur_x += 8;
        str++;
    }
}

static void DrawBox(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t color) {
    for (int py = y; py < y + h; py++) {
        if (py < 0 || py >= fb_h) continue;
        for (int px = x; px < x + w; px++) {
            if (px < 0 || px >= fb_w) continue;
            if (py == y || py == y + h - 1 || px == x || px == x + w - 1) {
                fb[py * fb_w + px] = color;
            }
        }
    }
}

void issd_menu_init(void) {
    memset(&g_overlay_menu, 0, sizeof(g_overlay_menu));
    g_overlay_menu.is_open = false;
    g_overlay_menu.current_item = 0;
    g_overlay_menu.current_slot = 0;
    g_overlay_menu.control_schema = (IssdControlSchema)(g_issd_config.player_profiles[0].schema % 3);
    issd_controls_end_capture();
    g_overlay_menu.status_timer = 0;
    g_overlay_menu.page = ISSD_MENU_PAGE_MAIN;
    g_overlay_menu.scroll = 0;
}

void issd_menu_toggle(void) {
    issd_controls_end_capture();
    if (s_reset_input) s_reset_input();
    g_overlay_menu.is_open = !g_overlay_menu.is_open;
    if (!g_overlay_menu.is_open) {
        /* The top level remembers its row, so reopening lands where the
         * player left off. A cursor position on any other page means
         * nothing there, so start from Resume instead of an arbitrary row. */
        if (g_overlay_menu.page != ISSD_MENU_PAGE_MAIN) {
            g_overlay_menu.page = ISSD_MENU_PAGE_MAIN;
            g_overlay_menu.current_item = g_overlay_menu.scroll = 0;
        }
    }
    if (g_overlay_menu.is_open) {
        issd_menu_refresh_continue();
        issd_touch_set_pad_visible(true);
        printf("[Overlay] Modern Menu opened.\n");
    } else {
        printf("[Overlay] Modern Menu closed.\n");
    }
}

void issd_menu_open(void) {
    issd_controls_end_capture();
    if (s_reset_input) s_reset_input();
    g_overlay_menu.is_open = true;
    issd_menu_refresh_continue();
    issd_touch_set_pad_visible(true);
}

void issd_menu_open_load_state(int slot) {
    issd_menu_open();
    g_overlay_menu.page = ISSD_MENU_PAGE_MAIN;
    issd_menu_focus_row(ISSD_ROW_LOAD_STATE);
    g_overlay_menu.current_slot = slot;
    issd_menu_confirm();
}

static void FillBox(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t color) {
    for (int py = y; py < y + h; py++) {
        if (py < 0 || py >= fb_h) continue;
        for (int px = x; px < x + w; px++) {
            if (px >= 0 && px < fb_w) fb[py * fb_w + px] = color;
        }
    }
}

void issd_menu_offer_continue(void) {
    char info[128];
    if (!issd_save_continue_info(info, sizeof(info))) return;
    issd_menu_open();
    g_overlay_menu.page = ISSD_MENU_PAGE_MAIN;
    issd_menu_focus_row(ISSD_ROW_CONTINUE);
}

void issd_menu_close(void) {
    issd_controls_end_capture();
    if (s_reset_input) s_reset_input();
    g_overlay_menu.is_open = false;
    s_legacy_confirm_slot = -2;
}

bool issd_menu_is_open(void) {
    return g_overlay_menu.is_open;
}

static void password_ui_result(IssdPasswordUiResult result) {
    if (result == ISSD_PASSWORD_UI_BACK) {
        issd_menu_focus_row(ISSD_ROW_OPEN_PASSWORD);
    } else if (result == ISSD_PASSWORD_UI_IMPORTED) {
        issd_menu_notify("Password accepted; restoring campaign", 180);
        issd_menu_close();
    }
}

/* CRT and sharp scaling both use the configured integer intermediate. */
bool issd_menu_internal_res_applies(void) {
    return g_issd_config.scaling_filter == ISSD_FILTER_CRT ||
           g_issd_config.scaling_filter == ISSD_FILTER_SHARP;
}

#define MENU_VISIBLE_ROWS 15
#define GRAPHICS_ROWS 22
static int s_main_visible_rows = MENU_VISIBLE_ROWS, s_graphics_visible_rows = GRAPHICS_ROWS;
static void menu_fit_height(int height) {
    s_main_visible_rows = (height - 44) / 12;
    s_graphics_visible_rows = (height - 44) / 14;
    if (s_main_visible_rows < 1) s_main_visible_rows = 1;
    if (s_main_visible_rows > MENU_VISIBLE_ROWS) s_main_visible_rows = MENU_VISIBLE_ROWS;
    if (s_graphics_visible_rows < 1) s_graphics_visible_rows = 1;
    if (s_graphics_visible_rows > GRAPHICS_ROWS) s_graphics_visible_rows = GRAPHICS_ROWS;
}
static int s_output_width, s_output_height, s_native_width = 256, s_native_height = 224;
static int s_intermediate_width, s_intermediate_height;
void issd_menu_set_intermediate_metrics(int width, int height) {
    s_intermediate_width = width; s_intermediate_height = height;
}
void issd_menu_set_display_metrics(int ow, int oh, int nw, int nh) {
    s_output_width = ow; s_output_height = oh;
    if (nw > 0 && nh > 0) { s_native_width = nw; s_native_height = nh; }
}
static void menu_keep_visible(void) {
    int count, visible;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) {
        count = GRAPHICS_ROWS; visible = s_graphics_visible_rows;
    } else if (list_rows(g_overlay_menu.page, &count)) {
        visible = s_main_visible_rows;
    } else {
        return;
    }
    const int selected = g_overlay_menu.current_item;
    if (g_overlay_menu.scroll > count - visible) g_overlay_menu.scroll = count - visible;
    if (selected < g_overlay_menu.scroll) g_overlay_menu.scroll = selected;
    if (selected >= g_overlay_menu.scroll + visible)
        g_overlay_menu.scroll = selected - visible + 1;
    /* Scrolling up past a section header keeps the header with its first row. */
    if (selected > 0 && row_is_header(list_row_at(g_overlay_menu.page, selected - 1)) &&
        g_overlay_menu.scroll > selected - 1)
        g_overlay_menu.scroll = selected - 1;
    if (g_overlay_menu.scroll < 0) g_overlay_menu.scroll = 0;
}

void issd_menu_focus_row(IssdMenuRow row) {
    static const IssdMenuPage pages[] = {
        ISSD_MENU_PAGE_MAIN, ISSD_MENU_PAGE_DISPLAY, ISSD_MENU_PAGE_SYSTEM
    };
    for (int p = 0; p < ARRAY_COUNT(pages); p++) {
        int count;
        const IssdMenuRow *rows = list_rows(pages[p], &count);
        for (int i = 0; i < count; i++) {
            if (rows[i] != row) continue;
            g_overlay_menu.page = pages[p];
            g_overlay_menu.current_item = i;
            g_overlay_menu.scroll = 0;
            menu_keep_visible();
            return;
        }
    }
}

/* Open a list page on its first selectable row. */
static void list_open(IssdMenuPage page) {
    int count;
    const IssdMenuRow *rows = list_rows(page, &count);
    int first = 0;
    while (rows && first < count - 1 && row_is_header(rows[first])) first++;
    g_overlay_menu.page = page;
    g_overlay_menu.current_item = first;
    g_overlay_menu.scroll = 0;
}
static void graphics_open(void) {
    g_overlay_menu.page = ISSD_MENU_PAGE_GRAPHICS;
    g_overlay_menu.current_item = g_overlay_menu.scroll = 0;
}
static void graphics_adjust(int direction) {
    switch (g_overlay_menu.current_item) {
    case 0:
#ifdef ISSD_ANDROID
        return; /* Android presentation follows the device display. */
#else
        g_issd_config.output_resolution = (g_issd_config.output_resolution + direction + 5) % 5; break;
#endif
    case 1: g_issd_config.aspect_ratio = (IssdAspectRatio)((g_issd_config.aspect_ratio + direction + ISSD_ASPECT_COUNT) % ISSD_ASPECT_COUNT); break;
    case 2: g_issd_config.integer_scaling = !g_issd_config.integer_scaling; break;
    case 3: g_issd_config.scaling_filter = (IssdScalingFilter)((g_issd_config.scaling_filter + direction + 4) % 4); break;
    case 4: if (issd_menu_internal_res_applies()) g_issd_config.internal_res = (IssdInternalResolution)((g_issd_config.internal_res + direction + 6) % 6); break;
    case 5: g_issd_config.overlay_scale = (g_issd_config.overlay_scale + direction + 5) % 5; break;
    case 6: g_issd_config.color_boost = !g_issd_config.color_boost; break;
    case 7: g_issd_config.ball_shadow = !g_issd_config.ball_shadow; break;
    case 8: g_issd_config.player_markers = !g_issd_config.player_markers; break;
    case 9: g_issd_config.player_names = !g_issd_config.player_names; break;
    case 10: g_issd_config.radar_scale = (g_issd_config.radar_scale - 1 + direction + 3) % 3 + 1; break;
    case 11: g_issd_config.hud_scale = (g_issd_config.hud_scale - 1 + direction + 3) % 3 + 1; break;
    case 12: g_issd_config.radar_position = (g_issd_config.radar_position + direction + 5) % 5; break;
    case 13: g_issd_config.radar_opacity = ((g_issd_config.radar_opacity / 25 - 1 + direction + 4) % 4 + 1) * 25; break;
    case 14: {
        int preset = issd_config_visual_preset_id(&g_issd_config);
        if (preset == ISSD_VISUAL_CUSTOM) preset = direction > 0 ? ISSD_VISUAL_ENHANCED : ISSD_VISUAL_ORIGINAL;
        issd_config_visual_preset(&g_issd_config, (preset + direction + 3) % 3); break;
    }
    case 15:
        g_overlay_menu.page = ISSD_MENU_PAGE_GRAPHICS_PREVIEW;
        g_overlay_menu.current_item = g_overlay_menu.scroll = 0;
        return;
    case 16:
        issd_config_visual_preset(&g_issd_config, ISSD_VISUAL_ORIGINAL);
        g_issd_config.output_resolution = 0;
        g_issd_config.internal_res = ISSD_RES_1X;
        g_issd_config.overlay_scale = 0;
        g_issd_config.camera_mode = ISSD_CAMERA_CLASSIC;
        g_issd_config.integer_scaling = g_issd_config.scanlines = false;
        break;
    case 17: g_issd_config.enhanced_running_animation = !g_issd_config.enhanced_running_animation; break;
    case 18: g_issd_config.crt_strength = ((g_issd_config.crt_strength / 25 + direction + 5) % 5) * 25; break;
    case 19: g_issd_config.camera_mode = (IssdCameraMode)((g_issd_config.camera_mode + direction + 3) % 3); break;
    case 20: g_issd_config.widescreen_menus = !g_issd_config.widescreen_menus; break;
    default: issd_menu_cancel(); return;
    }
    issd_config_save(&g_issd_config, NULL);
}

/* Rows visible at once on the mods page; the list scrolls past that. */
#define MODS_VISIBLE_ROWS 16

static void mods_step(int direction) {
    const int rows = mods_row_count();
    int row = g_overlay_menu.current_item;
    /* Headers are labels, not choices, so the cursor passes over them.
     * The loop is bounded by the row count so an all-header list (no packs
     * installed at all) cannot spin. */
    for (int guard = 0; guard < rows; guard++) {
        row = (row + direction + rows) % rows;
        if (!mods_row_is_header(row)) break;
    }
    g_overlay_menu.current_item = row;

    if (row < g_overlay_menu.scroll)
        g_overlay_menu.scroll = row;
    else if (row >= g_overlay_menu.scroll + MODS_VISIBLE_ROWS)
        g_overlay_menu.scroll = row - MODS_VISIBLE_ROWS + 1;
    if (g_overlay_menu.scroll < 0) g_overlay_menu.scroll = 0;
}

static void gameplay_select(void) {
    int row = g_overlay_menu.current_item;
    if (row == 2) { issd_match_menu_open(); return; }
    if (row == 8) {
        issd_menu_focus_row(ISSD_ROW_OPEN_GAMEPLAY);
        return;
    }
    if (row == 0) g_issd_config.gameplay_goalkeeper_ai = !g_issd_config.gameplay_goalkeeper_ai;
    if (row == 1) g_issd_config.gameplay_player_ai = !g_issd_config.gameplay_player_ai;
    if (row == 3) g_issd_config.gameplay_bug_fixes = !g_issd_config.gameplay_bug_fixes;
    if(row==4)g_issd_config.gameplay_short_goal_kicks=!g_issd_config.gameplay_short_goal_kicks;
    if(row==5)g_issd_config.gameplay_final_attack=!g_issd_config.gameplay_final_attack;
    if(row==6){static const int values[]={0,1,2,3,5,7,10,15,20};int i=0;
        while(i<8&&values[i]!=g_issd_config.match_minutes)i++;
        g_issd_config.match_minutes=values[(i+1)%9];}
    if(row==7)g_issd_config.team_strength=!g_issd_config.team_strength;
    if (s_prepare_save_context) s_prepare_save_context();
    issd_menu_refresh_continue();
    issd_config_save(&g_issd_config, NULL);
}

/* Move the cursor on a list page. Section headers are labels, not choices,
 * so the cursor passes over them; the loop is bounded so a list of nothing
 * but headers cannot spin. */
static void list_step(int direction) {
    int count;
    const IssdMenuRow *rows = list_rows(g_overlay_menu.page, &count);
    if (!rows) return;
    int index = g_overlay_menu.current_item;
    for (int guard = 0; guard < count; guard++) {
        index = (index + direction + count) % count;
        if (!row_is_header(rows[index])) break;
    }
    g_overlay_menu.current_item = index;
    menu_keep_visible();
}

bool issd_menu_navigate_up(void) {
    s_legacy_confirm_slot = -2;
    if (!g_overlay_menu.is_open) return false;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW) return true;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) { g_overlay_menu.current_item = (g_overlay_menu.current_item + -1 + GRAPHICS_ROWS) % GRAPHICS_ROWS; menu_keep_visible(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) { issd_match_menu_step(-1); return true; }
    if (issd_controls_active()) { issd_controls_step(-1); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) { issd_password_ui_up(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) {
        g_overlay_menu.current_item = (g_overlay_menu.current_item + 8) % 9; return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) { mods_step(-1); return true; }
    list_step(-1);
    return true;
}

bool issd_menu_navigate_down(void) {
    s_legacy_confirm_slot = -2;
    if (!g_overlay_menu.is_open) return false;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW) return true;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) { g_overlay_menu.current_item = (g_overlay_menu.current_item + 1 + GRAPHICS_ROWS) % GRAPHICS_ROWS; menu_keep_visible(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) { issd_match_menu_step(1); return true; }
    if (issd_controls_active()) { issd_controls_step(1); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) { issd_password_ui_down(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) {
        g_overlay_menu.current_item = (g_overlay_menu.current_item + 1) % 9; return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) { mods_step(1); return true; }
    list_step(1);
    return true;
}

static const int s_fps_presets[] = { 60, 120, 144, 165, 240, 0 };
#define TOTAL_FPS_PRESETS 6

static void fps_preset_step(int direction) {
    int idx = 0;
    for (int i = 0; i < TOTAL_FPS_PRESETS; i++) {
        if (g_issd_config.target_fps == s_fps_presets[i]) { idx = i; break; }
    }
    idx = (idx + direction + TOTAL_FPS_PRESETS) % TOTAL_FPS_PRESETS;
    g_issd_config.target_fps = s_fps_presets[idx];
}

/* The three guest flags the cartridge's own debug/Japanese-build code reads. */
static void debug_flags_apply(bool on) {
    const uint8_t v = on ? 1 : 0;
    g_ram[0x1D854] = v; g_ram[0x1D855] = 0;
    g_ram[0x1D856] = v; g_ram[0x1D857] = 0;
    g_ram[0x1D858] = v; g_ram[0x1D859] = 0;
}

/* Left/right (or a confirm) on a list row: open the area it names, or change
 * the setting it shows. Display settings are written to disk at once, so a
 * crash or a killed Android activity cannot lose a choice that was visibly
 * applied. */
static void list_adjust(int direction) {
    bool save = false;
    switch (issd_menu_current_row()) {
    case ISSD_ROW_OPEN_DISPLAY:  list_open(ISSD_MENU_PAGE_DISPLAY); return;
    case ISSD_ROW_OPEN_GRAPHICS: graphics_open(); return;
    case ISSD_ROW_OPEN_CONTROLS: issd_controls_open(); return;
    case ISSD_ROW_OPEN_GAMEPLAY:
        g_overlay_menu.page = ISSD_MENU_PAGE_GAMEPLAY;
        g_overlay_menu.current_item = 0;
        return;
    case ISSD_ROW_OPEN_MODS:     mods_open(); return;
    case ISSD_ROW_OPEN_SYSTEM:   list_open(ISSD_MENU_PAGE_SYSTEM); return;
    case ISSD_ROW_ASPECT:
        g_issd_config.aspect_ratio = (IssdAspectRatio)((g_issd_config.aspect_ratio + direction + ISSD_ASPECT_COUNT) % ISSD_ASPECT_COUNT);
        save = true;
        break;
    case ISSD_ROW_WIDESCREEN:
        g_issd_config.true_widescreen = !g_issd_config.true_widescreen;
        save = true;
        break;
    case ISSD_ROW_INTERNAL_RES:
        /* Inert unless the filter actually renders into the scaled buffer. */
        if (issd_menu_internal_res_applies())
            g_issd_config.internal_res = (IssdInternalResolution)((g_issd_config.internal_res + direction + 6) % 6);
        save = true;
        break;
    case ISSD_ROW_FILTER:
        g_issd_config.scaling_filter = (IssdScalingFilter)((g_issd_config.scaling_filter + direction + 4) % 4);
        save = true;
        break;
    case ISSD_ROW_TARGET_FPS:
        fps_preset_step(direction);
        save = true;
        break;
    case ISSD_ROW_VSYNC:
        g_issd_config.vsync = !g_issd_config.vsync;
        save = true;
        break;
    case ISSD_ROW_SHOW_FPS:
        g_issd_config.show_fps = !g_issd_config.show_fps;
        issd_fps_reset(); /* a fresh reading, not one from before it was off */
        save = true;
        break;
    case ISSD_ROW_SAVE_STATE:
    case ISSD_ROW_LOAD_STATE:
        g_overlay_menu.current_slot = (g_overlay_menu.current_slot + direction + 8) % 8;
        break;
    case ISSD_ROW_VOLUME: {
        int volume = g_issd_config.master_volume + direction * 10;
        g_issd_config.master_volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
        save = true;
        break;
    }
    case ISSD_ROW_DEBUG_JPN:
        g_issd_config.debug_unhooked_code = !g_issd_config.debug_unhooked_code;
        debug_flags_apply(g_issd_config.debug_unhooked_code);
        break;
    default:
        break;
    }
    if (save) issd_config_save(&g_issd_config, NULL);
}

static bool navigate_horizontal(int direction) {
    s_legacy_confirm_slot = -2;
    if (!g_overlay_menu.is_open) return false;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW) return true;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) { graphics_adjust(direction); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) { issd_match_menu_adjust(direction); return true; }
    if (issd_controls_active()) { issd_controls_adjust(direction); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) {
        if (direction < 0) issd_password_ui_left(); else issd_password_ui_right();
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) { gameplay_select(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) {
        mods_toggle_row(g_overlay_menu.current_item);
        return true;
    }
    list_adjust(direction);
    return true;
}

bool issd_menu_navigate_left(void) { return navigate_horizontal(-1); }
bool issd_menu_navigate_right(void) { return navigate_horizontal(1); }

/* Rows that change how the game is shown or heard, never the game itself.
 * Confirming one needs no save context, so it must not prepare one. */
static bool row_is_presentation(IssdMenuRow row) {
    switch (row) {
    case ISSD_ROW_ASPECT: case ISSD_ROW_WIDESCREEN: case ISSD_ROW_FILTER:
    case ISSD_ROW_INTERNAL_RES: case ISSD_ROW_TARGET_FPS: case ISSD_ROW_VSYNC:
    case ISSD_ROW_SHOW_FPS: case ISSD_ROW_VOLUME: case ISSD_ROW_OPEN_DISPLAY:
    case ISSD_ROW_OPEN_GRAPHICS: case ISSD_ROW_BACK:
        return true;
    default:
        return false;
    }
}

/* Rows whose value steps through a range, where the direction matters. */
static bool row_is_stepper(IssdMenuRow row) {
    return row == ISSD_ROW_VOLUME || row == ISSD_ROW_ASPECT || row == ISSD_ROW_FILTER ||
           row == ISSD_ROW_INTERNAL_RES || row == ISSD_ROW_TARGET_FPS;
}

bool issd_menu_confirm(void) {
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW && g_overlay_menu.is_open) return issd_menu_cancel();
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS && g_overlay_menu.is_open) { graphics_adjust(1); return true; }
    if (s_prepare_save_context && !(page_is_list(g_overlay_menu.page) &&
        row_is_presentation(issd_menu_current_row()))) s_prepare_save_context();
    if (!g_overlay_menu.is_open) return false;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) { issd_match_menu_confirm(); return true; }
    if (issd_controls_active()) { issd_controls_confirm(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) { gameplay_select(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) {
        password_ui_result(issd_password_ui_confirm());
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) {
        const int row = g_overlay_menu.current_item;
        if (row == mods_row_back()) {
            issd_menu_focus_row(ISSD_ROW_OPEN_MODS);
        } else if (row == mods_row_apply()) {
            mods_store_selection();
            issd_config_save(&g_issd_config, NULL);
            issd_restart_application();
        } else {
            mods_toggle_row(row);
        }
        return true;
    }
    switch (issd_menu_current_row()) {
        case ISSD_ROW_RESUME:
            issd_menu_close();
            break;
        case ISSD_ROW_RESTART_MATCH:
            if (issd_match_restart()) {
                issd_menu_notify("Match restarted", 150); issd_menu_close();
            } else issd_menu_notify(issd_match_error(), 240);
            break;
        case ISSD_ROW_BACK_TO_MAIN:
            if (issd_match_back_main()) {
                issd_menu_notify(issd_match_at_main_menu() ? "Returned to main menu" : "Returning to main menu...", issd_match_at_main_menu() ? 150 : 1800); issd_menu_close();
            } else issd_menu_notify(issd_match_error(), 240);
            break;
        case ISSD_ROW_OPEN_PASSWORD:
            issd_password_ui_open();
            g_overlay_menu.page = ISSD_MENU_PAGE_PASSWORD;
            break;
        case ISSD_ROW_OPEN_DISPLAY:
        case ISSD_ROW_OPEN_GRAPHICS:
        case ISSD_ROW_OPEN_CONTROLS:
        case ISSD_ROW_OPEN_GAMEPLAY:
        case ISSD_ROW_OPEN_MODS:
        case ISSD_ROW_OPEN_SYSTEM:
        case ISSD_ROW_ASPECT:
        case ISSD_ROW_WIDESCREEN:
        case ISSD_ROW_FILTER:
        case ISSD_ROW_INTERNAL_RES:
        case ISSD_ROW_TARGET_FPS:
        case ISSD_ROW_VSYNC:
        case ISSD_ROW_SHOW_FPS:
        case ISSD_ROW_VOLUME:
        case ISSD_ROW_DEBUG_JPN:
            list_adjust(1);
            break;
        case ISSD_ROW_SAVE_STATE: {
            if (issd_save_to_slot(g_overlay_menu.current_slot, NULL)) {
                issd_menu_refresh_continue();
                snprintf(g_overlay_menu.status_message, sizeof(g_overlay_menu.status_message),
                         "State Saved: Slot %d", g_overlay_menu.current_slot + 1);
                issd_menu_notify(g_overlay_menu.status_message, 120);
            } else {
                issd_menu_notify(issd_save_error(), 300);
            }
            break;
        }
        case ISSD_ROW_LOAD_STATE: {
            bool allow_legacy = s_legacy_confirm_slot == g_overlay_menu.current_slot;
            if (issd_save_is_legacy(g_overlay_menu.current_slot) && !allow_legacy) {
                s_legacy_confirm_slot = g_overlay_menu.current_slot;
                issd_menu_notify("Legacy save: mods unchecked. Confirm again.", 300);
                break;
            }
            s_legacy_confirm_slot = -2;
            if (issd_load_from_slot_confirmed(g_overlay_menu.current_slot, allow_legacy)) {
                snprintf(g_overlay_menu.status_message, sizeof(g_overlay_menu.status_message),
                         "State Loaded: Slot %d", g_overlay_menu.current_slot + 1);
                issd_menu_notify(g_overlay_menu.status_message, 120);
                issd_menu_close();
            } else {
                snprintf(g_overlay_menu.status_message, sizeof(g_overlay_menu.status_message),
                         "%s", issd_save_error());
                issd_menu_notify(g_overlay_menu.status_message, 300);
            }
            break;
        }
        case ISSD_ROW_CONTINUE: {
            if (issd_save_continue()) {
                const char *message = issd_save_error();
                issd_menu_notify(message[0] ? message : "Campaign continued", 180);
                issd_menu_close();
            } else {
                issd_menu_refresh_continue();
                issd_menu_notify(issd_save_error(), 300);
            }
            break;
        }
        case ISSD_ROW_SAVE_RESTART:
            /* A mod pack is applied to the cartridge image before the
             * engine boots, and rosters are cached as a match loads, so
             * choosing one mid-session changes nothing until the game
             * starts again. This is that restart. */
            issd_config_save(&g_issd_config, NULL);
            issd_restart_application();
            break;
        case ISSD_ROW_QUIT: /* Save & Quit */
            issd_config_save(&g_issd_config, NULL);
            issd_request_quit();
            break;
#ifdef ISSD_ANDROID
        case ISSD_ROW_PICK_ROM:
            issd_android_pick_rom();
            issd_menu_notify("Choose ROM in Android picker", 180);
            break;
        case ISSD_ROW_PICK_MODS_FOLDER:
            issd_android_pick_mods_folder();
            issd_menu_notify("Choose mods folder in Android picker", 180);
            break;
#endif
        case ISSD_ROW_BACK:
            return issd_menu_cancel();
        default:
            break;
    }
    return true;
}

bool issd_menu_cancel(void) {
    if (g_overlay_menu.is_open && g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW) {
        g_overlay_menu.page = ISSD_MENU_PAGE_GRAPHICS;
        g_overlay_menu.current_item = 15; menu_keep_visible(); return true;
    }
    if (g_overlay_menu.is_open && g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) {
        issd_menu_focus_row(ISSD_ROW_OPEN_GRAPHICS); return true;
    }
    if (g_overlay_menu.is_open && g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) { issd_match_menu_cancel(); return true; }
    if (!g_overlay_menu.is_open) return false;
    if (issd_controls_active()) { issd_controls_cancel(); return true; }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) {
        issd_menu_focus_row(ISSD_ROW_OPEN_GAMEPLAY);
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) {
        password_ui_result(issd_password_ui_cancel());
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) {
        issd_menu_focus_row(ISSD_ROW_OPEN_MODS);
        return true;
    }
    /* A list page's Back (or Escape) returns to the row that opened it. */
    if (g_overlay_menu.page == ISSD_MENU_PAGE_DISPLAY) {
        issd_menu_focus_row(ISSD_ROW_OPEN_DISPLAY);
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_SYSTEM) {
        issd_menu_focus_row(ISSD_ROW_OPEN_SYSTEM);
        return true;
    }
    issd_menu_close();
    return true;
}

bool issd_menu_handle_click(int fb_x, int fb_y, int width, int height) {
    if (!g_overlay_menu.is_open) return false;
    if (issd_menu_binding_capture()) return true;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW) return issd_menu_cancel();
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) {
        if (s_prepare_save_context) s_prepare_save_context();
        password_ui_result(issd_password_ui_click(fb_x, fb_y, width, height));
        return true;
    }

    const bool wide = page_is_wide(g_overlay_menu.page);
    int box_w = wide && width >= 400 ? 384 : 240;
    menu_fit_height(height);
    int box_h = height < 224 && wide ? height - 4 : 220;
    int box_x = (width - box_w) / 2;
    int box_y = (height - box_h) / 2;
    if (box_x < 0) box_x = 0;
    if (box_y < 0) box_y = 0;

    /* Tapping outside the menu box closes the menu */
    if (fb_x < box_x || fb_x >= box_x + box_w || fb_y < box_y || fb_y >= box_y + box_h) {
        issd_menu_close();
        return true;
    }

    if (g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) {
        issd_match_menu_click(fb_x, fb_y, box_x, box_y); return true;
    }
    if (issd_controls_active()) {
        int count = g_overlay_menu.page == ISSD_MENU_PAGE_CONTROLS ? 20 : g_overlay_menu.page == ISSD_MENU_PAGE_KEYBOARD ? 16 : 7;
        int row = g_overlay_menu.scroll + (fb_y - box_y - 22) / 12;
        if (fb_y >= box_y + 22 && fb_y < box_y + 178 && row < count) {
            g_overlay_menu.current_item = row;
            if (fb_x < box_x + 30) issd_controls_adjust(-1);
            else issd_controls_confirm();
        } else if (fb_y >= box_y + 190) issd_controls_cancel();
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) {
        for (int row = 0; row < 9; row++) {
            int y = box_y + 28 + row * 16;
            if (fb_y >= y && fb_y < y + 16) {
                g_overlay_menu.current_item = row; gameplay_select(); return true;
            }
        }
        if (fb_y >= box_y + box_h - 22) issd_menu_cancel();
        return true;
    }
    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) {
        int rows = mods_row_count();
        int first = g_overlay_menu.scroll;
        int y = box_y + 16;
        for (int row = first; row < rows && row < first + MODS_VISIBLE_ROWS; row++, y += 11) {
            if (fb_y >= y && fb_y < y + 11) {
                if (mods_row_is_header(row)) return true;
                g_overlay_menu.current_item = row;
                issd_menu_confirm();
                return true;
            }
        }
        if (fb_y >= box_y + box_h - 22) {
            issd_menu_cancel();
            return true;
        }
        return true;
    }

    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) {
        menu_keep_visible();
        int row = g_overlay_menu.scroll + (fb_y - box_y - 18) / 14;
        if (fb_y >= box_y + 18 && row < GRAPHICS_ROWS && fb_y < box_y + 18 + s_graphics_visible_rows*14) { g_overlay_menu.current_item = row; graphics_adjust(fb_x < box_x + 30 ? -1 : 1); }
        else if (fb_y >= box_y + box_h - 22) issd_menu_cancel();
        return true;
    }

    /* A list page (top level, display, system). */
    menu_keep_visible();
    int count;
    const IssdMenuRow *rows = list_rows(g_overlay_menu.page, &count);
    if (!rows) return true;
    int start_y = box_y + 18;
    int row_h = 12;
    for (int i = g_overlay_menu.scroll; i < count && i < g_overlay_menu.scroll + s_main_visible_rows; i++) {
        int item_y = start_y + (i - g_overlay_menu.scroll) * row_h;
        if (fb_y >= item_y && fb_y < item_y + row_h) {
            if (row_is_header(rows[i])) return true;
            g_overlay_menu.current_item = i;
            if (fb_x > box_x + box_w * 3 / 4) {
                issd_menu_navigate_right();
            } else if (fb_x < box_x + box_w / 4 && row_is_stepper(rows[i])) {
                /* Touch and mouse have no arrow keys: the left quarter of a
                 * value row steps it down, so volume can be lowered too. */
                issd_menu_navigate_left();
            } else {
                issd_menu_confirm();
            }
            return true;
        }
    }

    /* Tapping on the bottom status/footer area: back (or close, at the top). */
    if (fb_y >= box_y + box_h - 22) {
        issd_menu_cancel();
        return true;
    }

    return true;
}

/* One row per pack, with the stack position shown so the order two packs
 * are applied in - which decides who wins where they overlap - is visible
 * rather than something to be inferred. */
static void issd_menu_render_mods(uint32_t *fb, int width, int height,
                                  int box_x, int box_y, int box_h) {
    DrawString(fb, width, height, box_x + 70, box_y + 4, "MODS", 0xFFFFD700);

    const int rosters = mods_roster_count();
    const int tiles = mods_tile_count();
    const int rows = mods_row_count();
    const int first = g_overlay_menu.scroll;
    int y = box_y + 16;

    for (int row = first; row < rows && row < first + MODS_VISIBLE_ROWS; row++, y += 11) {
        char text[44];
        uint32_t colour = 0xFFE0E0E0;

        if (row == 0) {
            snprintf(text, sizeof text, "-- TEAMS, STATS, FORMATIONS --");
            colour = 0xFF66CCFF;
        } else if (row == 1 + rosters) {
            snprintf(text, sizeof text, "-- HD TILES --");
            colour = 0xFF66CCFF;
        } else if (row == mods_row_apply()) {
            snprintf(text, sizeof text, "SAVE & RESTART (apply)");
            colour = 0xFFFFD700;
        } else if (row == mods_row_back()) {
            snprintf(text, sizeof text, "Back");
        } else if (row < 1 + rosters) {
            const int i = row - 1;
            const IssdModPack *pack = issd_mod_get_pack(i);
            const bool on = issd_mod_is_pack_enabled(i);
            snprintf(text, sizeof text, "[%c] %.30s", on ? 'x' : ' ',
                     pack && pack->name[0] ? pack->name : "(unnamed)");
            if (!on) colour = 0xFF909090;
        } else {
            const int i = row - (2 + rosters);
            const bool on = (i >= 0 && i < tiles) && issd_hd_is_enabled(i);
            snprintf(text, sizeof text, "[%c] %.30s", on ? 'x' : ' ',
                     issd_hd_available_name(i));
            if (!on) colour = 0xFF909090;
        }

        if (row == g_overlay_menu.current_item) {
            colour = 0xFF00FF66;
            DrawChar(fb, width, height, box_x + 4, y, '>', colour);
        }
        DrawString(fb, width, height, box_x + 14, y, text, colour);
    }

    if (!rosters && !tiles)
        DrawString(fb, width, height, box_x + 14, box_y + 30,
                   "Nothing in mods/ yet.", 0xFF909090);

    char headline[32], detail[32];
    issd_mod_result_lines(headline, sizeof headline, detail, sizeof detail);
    const IssdModResult *res = issd_mod_last_result();
    const uint32_t tone = res->errors ? 0xFFFF5555 :
                          res->warnings ? 0xFFFFAA00 : 0xFF88FF88;
    DrawString(fb, width, height, box_x + 8, box_y + box_h - 33, headline, tone);
    DrawString(fb, width, height, box_x + 8, box_y + box_h - 22, detail, 0xFFB0B0B0);
    DrawString(fb, width, height, box_x + 8, box_y + box_h - 11,
               "A/< >:Toggle  ESC:Back", 0xFF888888);
}

static bool s_display_render;
/* An illustrative paused pitch, independent of live RAM or simulation. */
static void render_graphics_preview(uint32_t *fb, int width, int height) {
    static uint32_t sample[320*224];
    const IssdConfig *cfg = &g_issd_config;
    int sw = cfg->true_widescreen && cfg->aspect_ratio >= ISSD_ASPECT_16_9 ? 320 : 256;
    int sh = 224;
    FillBox(sample,sw,sh,0,0,sw,sh,0xFF207438);
    for (int x=0;x<sw;x+=32) FillBox(sample,sw,sh,x,24,16,sh-24,0xFF236F36);
    DrawBox(sample,sw,sh,8,30,sw-16,sh-38,0xFFA8CBA5);
    FillBox(sample,sw,sh,sw/2,30,1,sh-38,0xFFA8CBA5);
    DrawBox(sample,sw,sh,sw/2-24,sh/2-22,48,44,0xFFA8CBA5);
    DrawBox(sample,sw,sh,8,72,38,80,0xFFA8CBA5);
    DrawBox(sample,sw,sh,sw-46,72,38,80,0xFFA8CBA5);
    FillBox(sample,sw,sh,0,0,sw,24,0xFF102820);
    DrawString(sample,sw,sh,8,8,"HOME 1  AWAY 0     45:00",0xFFFFFFFF);
    int px=sw/3, py=92;
    FillBox(sample,sw,sh,px-3,py-12,6,6,0xFFE5B890);
    FillBox(sample,sw,sh,px-5,py-6,10,9,0xFF50A0E8);
    FillBox(sample,sw,sh,px-4,py+3,3,6,0xFF182830);
    FillBox(sample,sw,sh,px+1,py+3,3,6,0xFF182830);
    FillBox(sample,sw,sh,sw*2/3-4,62,8,12,0xFFFFA050);
    int ballx=px+28, bally=py+12;
    if(cfg->ball_shadow) FillBox(sample,sw,sh,ballx-4,bally+9,9,3,0xFF182A20);
    FillBox(sample,sw,sh,ballx-2,bally-2,5,5,0xFFFFFFFF);
    if(cfg->color_boost) issd_visual_boost_frame(sample,(size_t)sw*sh);
    int hs=cfg->hud_scale;
    if (hs<1) hs=1;
    if (hs>3) hs=3;
    if(cfg->player_markers) {
        for(int y=0;y<4*hs;y++) FillBox(sample,sw,sh,px-y/hs*hs,py+12+y,1+2*(y/hs)*hs,1,0xFF60C8FF);
    }
    if(cfg->player_names || cfg->player_markers) {
        const char *name=cfg->player_names ? "PLAYER" : "P1";
        int tx=px-(int)strlen(name)*4*hs, ty=cfg->radar_position>=3 ? 140 : 36;
        for(;*name;name++,tx+=8*hs) for(int y=0;y<8;y++) for(int x=0;x<8;x++)
            if(g_issd_font8x8[(unsigned char)*name-32][y] & (0x80>>x))
                FillBox(sample,sw,sh,tx+x*hs,ty+y*hs,hs,hs,0xFF60C8FF);
    }
    int rs=cfg->radar_scale, rw=56+24*(rs-1), rh=32+16*(rs-1);
    int rx=(sw-rw)/2, ry=sh-rh-8;
    if(cfg->radar_position==1 || cfg->radar_position==3) rx=8;
    if(cfg->radar_position==2 || cfg->radar_position==4) rx=sw-rw-8;
    if(cfg->radar_position>=3) ry=32;
    int opacity=cfg->radar_opacity;
    for(int y=ry;y<ry+rh;y++) for(int x=rx;x<rx+rw;x++) {
        uint32_t old=sample[y*sw+x], color=0xFF000000;
        for(int shift=0;shift<24;shift+=8)
            color|=((((old>>shift)&255)*(100-opacity)+((0xFF163E30u>>shift)&255)*opacity)/100)<<shift;
        sample[y*sw+x]=color;
    }
    DrawBox(sample,sw,sh,rx,ry,rw,rh,0xFFA0C8B0);
    FillBox(sample,sw,sh,rx+rw/2,ry,1,rh,0xFFA0C8B0);
    FillBox(sample,sw,sh,rx+rw/3,ry+rh/2,rs+1,rs+1,0xFF60C8FF);
    FillBox(sample,sw,sh,rx+rw*2/3,ry+rh/3,rs+1,rs+1,0xFFFFA050);
    FillBox(sample,sw,sh,rx+rw/2+4,ry+rh/2+4,rs,rs,0xFFFFFFFF);
    int aw=width-24, ah=height-56;
    DrawString(fb,width,height,12,8,"PREVIEW / SAMPLE",0xFFFFD700);
    if(aw>0 && ah>0) {
        int numerator=4, denominator=3;
        switch(cfg->aspect_ratio) {
        case ISSD_ASPECT_8_7: numerator=8;denominator=7;break;
        case ISSD_ASPECT_16_9: case ISSD_ASPECT_FIT: numerator=16;denominator=9;break;
        case ISSD_ASPECT_16_10: numerator=16;denominator=10;break;
        case ISSD_ASPECT_21_9: numerator=21;denominator=9;break;
        case ISSD_ASPECT_AUTHENTIC: numerator=10;denominator=7;break;
        default: break;
        }
        int dw=aw,dh=dw*denominator/numerator;
        if(dh>ah) {dh=ah;dw=dh*numerator/denominator;}
        int ox=(width-dw)/2,oy=24+(ah-dh)/2;
        static const int minimum[]={1,2,3,4,6,8};
        int prescale=1;
        if(cfg->scaling_filter==ISSD_FILTER_SHARP) {
            prescale=minimum[cfg->internal_res];
            int fit=dw/sw;
            if(dh/sh<fit) fit=dh/sh;
            if(fit>prescale) prescale=fit;
        }
        for(int y=0;y<dh;y++) for(int x=0;x<dw;x++) {
            uint32_t c=sample[(y*sh/dh)*sw+x*sw/dw];
            /* Model the game's filter, while keeping preview chrome crisp. */
            if(cfg->scaling_filter!=ISSD_FILTER_NEAREST) {
                int fx=x*sw*prescale*256/dw, fy=y*sh*prescale*256/dh;
                int x0=(fx/256)/prescale, x1=(fx/256+1)/prescale;
                int y0=(fy/256)/prescale, y1=(fy/256+1)/prescale;
                if(x1>=sw) x1=sw-1;
                if(y1>=sh) y1=sh-1;
                int wx=fx&255,wy=fy&255;
                c=0xFF000000;
                for(int shift=0;shift<24;shift+=8) {
                    unsigned top=((sample[y0*sw+x0]>>shift)&255)*(256-wx)+((sample[y0*sw+x1]>>shift)&255)*wx;
                    unsigned bottom=((sample[y1*sw+x0]>>shift)&255)*(256-wx)+((sample[y1*sw+x1]>>shift)&255)*wx;
                    c|=((top*(256-wy)+bottom*wy)>>16)<<shift;
                }
            }
            if((cfg->scaling_filter==ISSD_FILTER_CRT || cfg->scanlines) && (y&1))
                c=issd_visual_crt_pixel(c,cfg->crt_strength);
            fb[(oy+y)*width+ox+x]=c;
        }
    }
    DrawString(fb,width,height,12,height-22,"ENTER / ESC / TAP: Back",0xFFB0B0B0);
}
static void render_graphics(uint32_t *fb, int width, int height, int bx, int by, int bh) {
#ifndef ISSD_ANDROID
    static const char *output[] = { "AUTO", "1280x720", "1920x1080", "2560x1440", "3840x2160" };
#endif
    static const char *aspect[] = { "4:3 CRT", "8:7 PIXEL", "16:9 WIDE", "16:10 PC", "21:9 ULTRA", "LEGACY INTEGER", "AUTHENTIC 320", "FIT PIXEL PERFECT" };
    static const char *filter[] = { "NEAREST", "LINEAR", "CRT SCANLINES", "SHARP" };
    static const int multiple[] = {1,2,3,4,6,8};
    char rows[GRAPHICS_ROWS][64], scale[16];
    if (g_issd_config.overlay_scale) snprintf(scale, sizeof scale, "%dX", g_issd_config.overlay_scale);
    else snprintf(scale, sizeof scale, "AUTO");
#ifdef ISSD_ANDROID
    snprintf(rows[0], sizeof rows[0], "Output: DEVICE DISPLAY");
#else
    snprintf(rows[0], sizeof rows[0], "Window Output: <%s>", output[g_issd_config.output_resolution]);
#endif
    snprintf(rows[1], sizeof rows[1], "Aspect: <%s>", aspect[g_issd_config.aspect_ratio]);
    snprintf(rows[2], sizeof rows[2], "Integer Scaling: <%s>", g_issd_config.integer_scaling ? "ON" : "OFF");
    snprintf(rows[3], sizeof rows[3], "Game Filter: <%s>", filter[g_issd_config.scaling_filter]);
    int m = multiple[g_issd_config.internal_res];
    if (g_issd_config.scaling_filter == ISSD_FILTER_SHARP)
        snprintf(rows[4], sizeof rows[4], "Sharp Minimum: <%dX %dx%d>", m, s_native_width*m, s_native_height*m);
    else snprintf(rows[4], sizeof rows[4], "Intermediate: <%dX %dx%d>%s", m, s_native_width*m, s_native_height*m, issd_menu_internal_res_applies() ? "" : " (inactive)");
    snprintf(rows[5], sizeof rows[5], "Overlay Text: <%s>", scale);
    snprintf(rows[6], sizeof rows[6], "Color Boost: <%s>", g_issd_config.color_boost ? "ON" : "OFF");
    snprintf(rows[7], sizeof rows[7], "Ball Shadow: <%s>", g_issd_config.ball_shadow ? "ON" : "OFF");
    snprintf(rows[8], sizeof rows[8], "Player Markers: <%s>", g_issd_config.player_markers ? "ON" : "OFF");
    snprintf(rows[9], sizeof rows[9], "Player Names: <%s>", g_issd_config.player_names ? "ON" : "OFF");
    snprintf(rows[10], sizeof rows[10], "Radar: <%dX>", g_issd_config.radar_scale);
    snprintf(rows[11], sizeof rows[11], "HUD Scale: <%dX>", g_issd_config.hud_scale);
    static const char *position[] = {"BOTTOM CENTER", "BOTTOM LEFT", "BOTTOM RIGHT", "TOP LEFT", "TOP RIGHT"};
    static const char *preset[] = {"ORIGINAL", "SHARP", "ENHANCED", "CUSTOM"};
    snprintf(rows[12], sizeof rows[12], "Radar Position: <%s>", position[g_issd_config.radar_position]);
    snprintf(rows[13], sizeof rows[13], "Radar Opacity: <%d%%>", g_issd_config.radar_opacity);
    snprintf(rows[14], sizeof rows[14], "Visual Preset: <%s>", preset[issd_config_visual_preset_id(&g_issd_config)]);
    snprintf(rows[15], sizeof rows[15], "Preview...");
    snprintf(rows[16], sizeof rows[16], "Reset Graphics");
    snprintf(rows[17], sizeof rows[17], "Running Animation: <%s>",
             g_issd_config.enhanced_running_animation ? "ENHANCED" : "ORIGINAL");
    snprintf(rows[18], sizeof rows[18], "CRT Strength: <%d%%>", g_issd_config.crt_strength);
    snprintf(rows[19], sizeof rows[19], "Camera: <%s>", g_issd_config.camera_mode == ISSD_CAMERA_TACTICAL ? "TACTICAL 80%" :
             g_issd_config.camera_mode == ISSD_CAMERA_TACTICAL_WIDE ? "TACTICAL WIDE 67%" : "CLASSIC");
    snprintf(rows[20], sizeof rows[20], "Widescreen Menus: <%s>", g_issd_config.widescreen_menus ? "ON" : "OFF (GAMEPLAY ONLY)");
    snprintf(rows[21], sizeof rows[21], "Back");
    DrawString(fb, width, height, bx + 14, by + 4, "GRAPHICS / READABILITY", 0xFFFFD700);
    menu_keep_visible();
    for (int row = g_overlay_menu.scroll; row < GRAPHICS_ROWS && row < g_overlay_menu.scroll + s_graphics_visible_rows; row++) {
        uint32_t color = row == g_overlay_menu.current_item ? 0xFF00FF66 : 0xFFE0E0E0;
        int y = by + 18 + (row - g_overlay_menu.scroll)*14;
        if (row == g_overlay_menu.current_item) DrawChar(fb,width,height,bx+4,y,'>',color);
        char visible[64]; snprintf(visible, sizeof visible, "%s", rows[row]);
        int chars = ((width >= 400 ? 384 : 240) - 20) / 8;
        if (chars < (int)strlen(visible)) visible[chars] = 0;
        DrawString(fb,width,height,bx+14,y,visible,color);
    }
    char metrics[64];
    snprintf(metrics,sizeof metrics,"Output %dx%d / Game %dx%d",s_output_width,s_output_height,s_native_width,s_native_height);
    DrawString(fb,width,height,bx+8,by+bh-30,g_issd_config.fullscreen ? "Fullscreen uses display resolution" : metrics,0xFFB0B0B0);
    if (issd_menu_internal_res_applies()) {
        int iw = s_intermediate_width > 0 ? s_intermediate_width : s_native_width*m;
        int ih = s_intermediate_height > 0 ? s_intermediate_height : s_native_height*m;
        snprintf(metrics,sizeof metrics,"Actual intermediate: %dx%d",iw,ih);
        DrawString(fb,width,height,bx+8,by+bh-20,metrics,0xFFB0B0B0);
    }
    DrawString(fb,width,height,bx+8,by+bh-10,"< >:Change  ESC:Back",0xFF888888);
}

/* ------------------------------------------------------- list-page text */

static const char *aspect_label(void) {
    switch (g_issd_config.aspect_ratio) {
    case ISSD_ASPECT_4_3:       return "4:3 CRT";
    case ISSD_ASPECT_8_7:       return "8:7 PIXEL";
    case ISSD_ASPECT_16_9:      return "16:9 WIDE";
    case ISSD_ASPECT_16_10:     return "16:10 PC";
    case ISSD_ASPECT_21_9:      return "21:9 ULTRA";
    case ISSD_ASPECT_AUTHENTIC: return "AUTHENTIC 320";
    case ISSD_ASPECT_FIT:       return "FIT PIXEL PERFECT";
    default:                    return "INTEGER";
    }
}

static const char *filter_label(void) {
    switch (g_issd_config.scaling_filter) {
    case ISSD_FILTER_NEAREST: return "NEAREST (SHARP)";
    case ISSD_FILTER_LINEAR:  return "LINEAR (SMOOTH)";
    case ISSD_FILTER_SHARP:   return "SHARP (INTEGER+LINEAR)";
    default:                  return "CRT SCANLINES";
    }
}

/* "Label:      <value>": values line up in one column down a page. */
static void setting_text(char *out, size_t size, const char *label, const char *value) {
    snprintf(out, size, "%-13s<%s>", label, value);
}

static void row_label(IssdMenuRow row, char *out, size_t size) {
    char value[48];
    out[0] = 0;
    switch (row) {
    case ISSD_ROW_RESUME:
        snprintf(out, size, "Resume Match");
        break;
    case ISSD_ROW_RESTART_MATCH:
        snprintf(out, size, "Restart Match%s", issd_match_can_restart() ? "" : " (unavailable)");
        break;
    case ISSD_ROW_BACK_TO_MAIN:
        snprintf(out, size, "Back to Main Menu%s", issd_match_can_back_main() ? "" : " (unavailable)");
        break;
    case ISSD_ROW_CONTINUE:
        refresh_continue_info();
        snprintf(out, size, "%s", s_continue_available ? "Continue Campaign" : "Continue: unavailable");
        break;
    case ISSD_ROW_SAVE_STATE:
        snprintf(value, sizeof value, "Slot %d", g_overlay_menu.current_slot + 1);
        setting_text(out, size, "Save State:", value);
        break;
    case ISSD_ROW_LOAD_STATE:
        refresh_slot_info();
        snprintf(value, sizeof value, "Slot %d%s", g_overlay_menu.current_slot + 1,
                 s_slot_available ? "" : " (---)");
        setting_text(out, size, "Load State:", value);
        break;
    case ISSD_ROW_VOLUME:
        snprintf(value, sizeof value, "%d%%", g_issd_config.master_volume);
        setting_text(out, size, "Volume:", value);
        break;
    case ISSD_ROW_OPEN_DISPLAY:  snprintf(out, size, "Display & Performance..."); break;
    case ISSD_ROW_OPEN_GRAPHICS: snprintf(out, size, "Graphics / Readability..."); break;
    case ISSD_ROW_OPEN_CONTROLS: snprintf(out, size, "Controls / Profiles..."); break;
    case ISSD_ROW_OPEN_GAMEPLAY: snprintf(out, size, "Gameplay Tweaks..."); break;
    case ISSD_ROW_OPEN_MODS:
        setting_text(out, size, "Mods...", issd_menu_mods_label());
        break;
    case ISSD_ROW_OPEN_PASSWORD: snprintf(out, size, "Cartridge Passwords..."); break;
    case ISSD_ROW_OPEN_SYSTEM:   snprintf(out, size, "System..."); break;
    case ISSD_ROW_QUIT:          snprintf(out, size, "Quit (checkpoint kept)"); break;

    case ISSD_ROW_HEADER_PICTURE:     snprintf(out, size, "-- PICTURE --"); break;
    case ISSD_ROW_HEADER_PERFORMANCE: snprintf(out, size, "-- PERFORMANCE --"); break;
    case ISSD_ROW_HEADER_FILES:       snprintf(out, size, "-- FILES --"); break;
    case ISSD_ROW_HEADER_ADVANCED:    snprintf(out, size, "-- ADVANCED --"); break;
    case ISSD_ROW_HEADER_SESSION:     snprintf(out, size, "-- SESSION --"); break;

    case ISSD_ROW_ASPECT:
        setting_text(out, size, "Aspect:", aspect_label());
        break;
    case ISSD_ROW_WIDESCREEN:
        setting_text(out, size, "Widescreen:",
                     g_issd_config.true_widescreen ? "ON (TRUE FOV)" : "OFF (4:3 NATIVE)");
        break;
    case ISSD_ROW_FILTER:
        setting_text(out, size, "Filter:", filter_label());
        break;
    case ISSD_ROW_INTERNAL_RES: {
        static const int multiple[] = {1, 2, 3, 4, 6, 8};
        const int m = multiple[g_issd_config.internal_res];
        if (issd_menu_internal_res_applies())
            snprintf(value, sizeof value, "%dX (%dx%d)", m, s_native_width * m, s_native_height * m);
        else
            snprintf(value, sizeof value, "CRT/SHARP ONLY");
        setting_text(out, size,
                     g_issd_config.scaling_filter == ISSD_FILTER_SHARP ? "Sharp Min:" : "Internal:",
                     value);
        break;
    }
    case ISSD_ROW_TARGET_FPS:
        if (g_issd_config.target_fps > 0) snprintf(value, sizeof value, "%d Hz", g_issd_config.target_fps);
        else snprintf(value, sizeof value, "UNCAPPED");
        setting_text(out, size, "Target FPS:", value);
        break;
    case ISSD_ROW_VSYNC:
        setting_text(out, size, "VSync:", g_issd_config.vsync ? "ON" : "OFF");
        break;
    case ISSD_ROW_SHOW_FPS:
        setting_text(out, size, "FPS Counter:", g_issd_config.show_fps ? "ON" : "OFF");
        break;

    case ISSD_ROW_PICK_ROM:          snprintf(out, size, "Choose ROM File..."); break;
    case ISSD_ROW_PICK_MODS_FOLDER:  snprintf(out, size, "Choose Mods Folder..."); break;
    case ISSD_ROW_DEBUG_JPN:
        setting_text(out, size, "Debug/JPN:", g_issd_config.debug_unhooked_code ? "ENABLED" : "DISABLED");
        break;
    case ISSD_ROW_SAVE_RESTART:      snprintf(out, size, "Save & Restart (applies mods)"); break;
    case ISSD_ROW_BACK:              snprintf(out, size, "Back"); break;
    default: break;
    }
}

/* One line under the list for the highlighted row. */
static const char *row_hint(IssdMenuRow row) {
    switch (row) {
    case ISSD_ROW_VOLUME:        return "Master volume, saved at once";
    case ISSD_ROW_OPEN_DISPLAY:  return "Aspect, widescreen, FPS, VSync, counter";
    case ISSD_ROW_OPEN_GRAPHICS: return "Output size, HUD, radar, camera, preview";
    case ISSD_ROW_OPEN_CONTROLS: return "Pads, keyboard and touch layouts";
    case ISSD_ROW_OPEN_GAMEPLAY: return "AI, bug fixes, match rules and time";
    case ISSD_ROW_OPEN_MODS:
        /* Replacements are drawn into the enlarged frame, so at 1x there is
         * nothing to put them in; say so rather than appear to do nothing. */
        return issd_hd_active() && g_issd_config.internal_res == ISSD_RES_1X
                   ? "HD tiles need Internal 2X or more" : "Team, stat and HD tile packs";
    case ISSD_ROW_OPEN_PASSWORD: return "Restore a campaign from a password";
    case ISSD_ROW_OPEN_SYSTEM:   return "Restart, debug and file options";
    case ISSD_ROW_QUIT:          return "Saves settings and exits the game";
    case ISSD_ROW_ASPECT:        return "Screen shape; 4:3 is the original";
    case ISSD_ROW_WIDESCREEN:    return "More pitch on 16:9 and wider screens";
    case ISSD_ROW_FILTER:        return "How the picture is scaled to the window";
    case ISSD_ROW_INTERNAL_RES:
        return issd_menu_internal_res_applies() ? "Render size before scaling"
                                                : "Only used by the CRT and SHARP filters";
    case ISSD_ROW_TARGET_FPS:    return "Display rate; the game itself runs at 60";
    case ISSD_ROW_VSYNC:         return "Wait for the monitor to refresh";
    case ISSD_ROW_SHOW_FPS:      return "Corner readout (also F9): FPS, game rate";
    case ISSD_ROW_DEBUG_JPN:     return "Enables the cartridge's unhooked debug code";
    case ISSD_ROW_SAVE_RESTART:  return "Saves settings and starts the game again";
    case ISSD_ROW_PICK_ROM:      return "Pick the cartridge image to play";
    case ISSD_ROW_PICK_MODS_FOLDER: return "Pick the folder holding mod packs";
    default:                     return "";
    }
}

/* Rows that exist but cannot do anything right now are drawn dim. */
static bool row_is_dim(IssdMenuRow row) {
    switch (row) {
    case ISSD_ROW_RESTART_MATCH:  return !issd_match_can_restart();
    case ISSD_ROW_BACK_TO_MAIN:   return !issd_match_can_back_main();
    case ISSD_ROW_CONTINUE:       return !s_continue_available;
    case ISSD_ROW_INTERNAL_RES:   return !issd_menu_internal_res_applies();
    default:                      return false;
    }
}

static void draw_footer(uint32_t *fb, int width, int height, int box_x, int box_y, int box_h,
                        int chars, const char *upper, uint32_t upper_colour,
                        const char *lower, uint32_t lower_colour) {
    char line[64];
    if (chars > (int)sizeof line - 1) chars = (int)sizeof line - 1;
    snprintf(line, sizeof line, "%.*s", chars, upper);
    DrawString(fb, width, height, box_x + 8, box_y + box_h - 22, line, upper_colour);
    snprintf(line, sizeof line, "%.*s", chars, lower);
    DrawString(fb, width, height, box_x + 8, box_y + box_h - 11, line, lower_colour);
}

static void render_list_page(uint32_t *fb, int width, int height,
                             int box_x, int box_y, int box_w, int box_h) {
    int count;
    const IssdMenuRow *rows = list_rows(g_overlay_menu.page, &count);
    if (!rows) return;
    menu_keep_visible();
    const int first = g_overlay_menu.scroll;
    const int visible = s_main_visible_rows;
    const IssdMenuRow current = issd_menu_current_row();

    const char *name = g_overlay_menu.page == ISSD_MENU_PAGE_DISPLAY ? "DISPLAY & PERFORMANCE" :
                       g_overlay_menu.page == ISSD_MENU_PAGE_SYSTEM  ? "SYSTEM" : "ISSD MENU";
    char title[48];
    if (count > visible) {
        int last = first + visible;
        if (last > count) last = count;
        snprintf(title, sizeof title, "%s [%d-%d/%d]", name, first + 1, last, count);
    } else {
        snprintf(title, sizeof title, "%s", name);
    }
    DrawString(fb, width, height, box_x + 14, box_y + 4, title, 0xFFFFD700);

    const int chars = (box_w - 20) / 8;
    for (int i = first; i < count && i < first + visible; i++) {
        const int y = box_y + 18 + (i - first) * 12;
        char text[64];
        row_label(rows[i], text, sizeof text);
        if (chars < (int)strlen(text)) text[chars] = 0;
        if (row_is_header(rows[i])) {
            DrawString(fb, width, height, box_x + 14, y, text, 0xFF66CCFF);
            continue;
        }
        const bool selected = i == g_overlay_menu.current_item;
        const uint32_t colour = selected ? 0xFF00FF66 : row_is_dim(rows[i]) ? 0xFF808080 : 0xFFE0E0E0;
        if (selected) DrawChar(fb, width, height, box_x + 4, y, '>', colour);
        DrawString(fb, width, height, box_x + 14, y, text, colour);
    }

    /* Footer: a status message wins, then what the highlighted row holds. */
    const int fc = (box_w - 16) / 8;
    if (g_overlay_menu.status_timer > 0) {
        g_overlay_menu.status_timer--;
        const char *message = g_overlay_menu.status_message;
        const int len = (int)strlen(message);
        draw_footer(fb, width, height, box_x, box_y, box_h, fc, message, 0xFFFFAA00,
                    len > fc ? message + fc : "", 0xFFFFAA00);
    } else if (current == ISSD_ROW_CONTINUE && s_continue_available) {
        char label[64];
        const char *when = strrchr(s_continue_info, '(');
        size_t label_len = when ? (size_t)(when - s_continue_info) : strlen(s_continue_info);
        if (label_len > sizeof label - 1) label_len = sizeof label - 1;
        memcpy(label, s_continue_info, label_len);
        label[label_len] = 0;
        draw_footer(fb, width, height, box_x, box_y, box_h, fc, label, 0xFFB0B0B0,
                    when ? when : "A: Continue campaign", 0xFF888888);
    } else if (current == ISSD_ROW_CONTINUE || current == ISSD_ROW_SAVE_STATE ||
               current == ISSD_ROW_LOAD_STATE) {
        if (current != ISSD_ROW_CONTINUE) refresh_slot_info();
        const char *info = current == ISSD_ROW_CONTINUE ? s_continue_info : s_slot_info;
        draw_footer(fb, width, height, box_x, box_y, box_h, fc, info, 0xFFB0B0B0,
                    (int)strlen(info) > fc ? info + fc : "", 0xFF888888);
    } else {
        const bool top = g_overlay_menu.page == ISSD_MENU_PAGE_MAIN;
        const char *keys = box_w >= 384
            ? (top ? "UP/DN:Move  A:Select  <>:Change  ESC:Close" : "UP/DN:Move  A/<>:Change  ESC:Back")
            : "UP/DN:Move A:Select ESC:Back";
        draw_footer(fb, width, height, box_x, box_y, box_h, fc, row_hint(current), 0xFFB0B0B0,
                    keys, 0xFF888888);
    }
}
void issd_menu_render(uint32_t *fb, int width, int height) {
    if (!g_overlay_menu.is_open || !fb) return;
    if (g_overlay_menu.page == ISSD_MENU_PAGE_PASSWORD) {
        issd_password_ui_render(fb, width, height, g_issd_font8x8);
        return;
    }

    /* 1. Darken background (translucent alpha blend) */
    for (int i = 0; i < width * height; i++) {
        uint32_t p = fb[i];
        uint32_t r = ((p >> 16) & 0xFF) / 3;
        uint32_t g = ((p >> 8) & 0xFF) / 3;
        uint32_t b = (p & 0xFF) / 3;
        fb[i] = s_display_render ? 0 : 0xFF000000 | (r << 16) | (g << 8) | b;
    }

    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS_PREVIEW) {
        render_graphics_preview(fb,width,height); return;
    }

    /* 2. Menu Window Box (center) */
    const bool wide = page_is_wide(g_overlay_menu.page);
    int box_w = wide && width >= 400 ? 384 : 240;
    menu_fit_height(height);
    int box_h = height < 224 && wide ? height - 4 : 220;
    int box_x = (width - box_w) / 2;
    int box_y = (height - box_h) / 2;
    if (box_x < 0) box_x = 0;
    if (box_y < 0) box_y = 0;

    DrawBox(fb, width, height, box_x, box_y, box_w, box_h, 0xFF00E5FF);
    /* Paused frames reuse the framebuffer. Clear the whole panel so changing
     * pages or ON/OFF labels cannot leave text from previous renders behind. */
    FillBox(fb, width, height, box_x + 1, box_y + 1, box_w - 2, box_h - 2, 0xFF002244);

    if (g_overlay_menu.page == ISSD_MENU_PAGE_MATCH) {
        issd_match_menu_render(fb, width, height, box_x, box_y, DrawString); return;
    }
    if (issd_controls_active()) {
        issd_controls_render(fb, width, height, box_x, box_y, DrawString);
        return;
    }

    if (g_overlay_menu.page == ISSD_MENU_PAGE_GAMEPLAY) {
        DrawString(fb, width, height, box_x + 48, box_y + 4, "GAMEPLAY TWEAKS", 0xFFFFD700);
        char rows[9][29];
        snprintf(rows[0], sizeof rows[0], "Goalkeeper AI: <%s>", g_issd_config.gameplay_goalkeeper_ai ? "ON" : "OFF");
        snprintf(rows[1], sizeof rows[1], "Player AI:     <%s>", g_issd_config.gameplay_player_ai ? "ON" : "OFF");
        snprintf(rows[2], sizeof rows[2], "Match Shortcuts / Presets...");
        snprintf(rows[3], sizeof rows[3], "Original Bug Fixes: <%s>", g_issd_config.gameplay_bug_fixes ? "ON" : "OFF");
        snprintf(rows[4],sizeof rows[4],"Short goal kicks: <%s>",g_issd_config.gameplay_short_goal_kicks?"ON":"OFF");
        snprintf(rows[5],sizeof rows[5],"Final attack: <%s>",g_issd_config.gameplay_final_attack?"ON":"OFF");
        if(g_issd_config.match_minutes)snprintf(rows[6],sizeof rows[6],"Match time: <%d min>",g_issd_config.match_minutes);
        else snprintf(rows[6],sizeof rows[6],"Match time: <ORIGINAL>");
        snprintf(rows[7],sizeof rows[7],"Team strength: <%s>",g_issd_config.team_strength?"ON":"OFF");
        snprintf(rows[8],sizeof rows[8],"Back");
        for (int row = 0; row < 9; row++) {
            int y = box_y + 28 + row * 16;
            uint32_t color = row == g_overlay_menu.current_item ? 0xFF00FF66 : 0xFFE0E0E0;
            if (row == g_overlay_menu.current_item) DrawChar(fb, width, height, box_x + 4, y, '>', color);
            DrawString(fb, width, height, box_x + 14, y, rows[row], color);
        }
        DrawString(fb, width, height, box_x + 8, box_y + box_h - 11, "A/< >:Toggle  ESC:Back", 0xFF888888);
        return;
    }

    if (g_overlay_menu.page == ISSD_MENU_PAGE_MODS) {
        issd_menu_render_mods(fb, width, height, box_x, box_y, box_h);
        return;
    }

    if (g_overlay_menu.page == ISSD_MENU_PAGE_GRAPHICS) { render_graphics(fb, width, height, box_x, box_y, box_h); return; }

    render_list_page(fb, width, height, box_x, box_y, box_w, box_h);
}

/* Canvas and transform shared by rendering and hit testing. Legacy submenus
 * retain their 256x224 geometry, while long main/settings labels have room. */
static int s_safe_left, s_safe_top, s_safe_right, s_safe_bottom;
void issd_menu_set_safe_insets(int left, int top, int right, int bottom) {
    s_safe_left = left > 0 ? left : 0;
    s_safe_top = top > 0 ? top : 0;
    s_safe_right = right > 0 ? right : 0;
    s_safe_bottom = bottom > 0 ? bottom : 0;
}
static void display_safe_rectangle(int width, int height, int *x, int *y, int *w, int *h) {
    /* Clamp by subtraction rather than summing potentially huge insets. */
    *x = s_safe_left < width ? s_safe_left : width - 1;
    *y = s_safe_top < height ? s_safe_top : height - 1;
    int right = s_safe_right < width - *x ? s_safe_right : width - *x - 1;
    int bottom = s_safe_bottom < height - *y ? s_safe_bottom : height - *y - 1;
    *w = width - *x - right;
    *h = height - *y - bottom;
}
static void display_geometry(int width, int height, int *cw, int *ch, int *scale, int *ox, int *oy) {
    int sx,sy,sw,sh;
    display_safe_rectangle(width,height,&sx,&sy,&sw,&sh);
    *cw = page_is_wide(g_overlay_menu.page) ? 400 : 256;
    *ch = 224;
    if (sw < *cw) *cw = sw;
    if (sh < *ch) *ch = sh;
    int fit = sw / *cw;
    if (sh / *ch < fit) fit = sh / *ch;
    *scale = g_issd_config.overlay_scale ? g_issd_config.overlay_scale : sh / 300;
    if (*scale < 1) *scale = 1;
    if (*scale > fit) *scale = fit;
    *ox = sx + (sw - *cw * *scale) / 2;
    *oy = sy + (sh - *ch * *scale) / 2;
}
void issd_menu_render_display(uint32_t *argb, int width, int height) {
    if (!argb || width <= 0 || height <= 0) return;
    memset(argb, 0, (size_t)width*height*sizeof *argb);
    if (!g_overlay_menu.is_open) return;
    int cw,ch,scale,ox,oy;
    display_geometry(width,height,&cw,&ch,&scale,&ox,&oy);
    static uint32_t canvas[400*224];
    memset(canvas,0,sizeof canvas);
    s_display_render = true;
    int status_timer = g_overlay_menu.status_timer;
    issd_menu_render(canvas,cw,ch);
    g_overlay_menu.status_timer = status_timer;
    s_display_render = false;
    for (int y=0; y<height; y++) for(int x=0;x<width;x++) argb[y*width+x] = 0xAA000000;
    for (int y=0;y<ch;y++) for(int x=0;x<cw;x++) {
        uint32_t p = canvas[y*cw+x];
        if (!(p >> 24)) continue;
        for (int dy=0;dy<scale;dy++) for (int dx=0;dx<scale;dx++)
            argb[(oy+y*scale+dy)*width+ox+x*scale+dx] = p;
    }
}
bool issd_menu_handle_display_click(int x, int y, int width, int height) {
    if (!g_overlay_menu.is_open || width <= 0 || height <= 0) return false;
    int cw,ch,scale,ox,oy;
    display_geometry(width,height,&cw,&ch,&scale,&ox,&oy);
    if (x < ox || y < oy || x >= ox+cw*scale || y >= oy+ch*scale) { issd_menu_close(); return true; }
    return issd_menu_handle_click((x-ox)/scale,(y-oy)/scale,cw,ch);
}

/* A line over the game itself, for things the player must see even with
 * the menu closed - above all whether the mods they just restarted for
 * actually applied. */
static char s_notice[96];
static int  s_notice_frames;

bool issd_menu_has_notification(void) { return s_notice_frames > 0; }

void issd_menu_tick_notification(void) {
    if (s_notice_frames > 0) s_notice_frames--;
    if (g_overlay_menu.status_timer > 0) g_overlay_menu.status_timer--;
}

void issd_menu_notify(const char *message, int frames) {
    if (!message) return;
    snprintf(s_notice, sizeof s_notice, "%s", message);
    if (g_overlay_menu.is_open) {
        snprintf(g_overlay_menu.status_message, sizeof(g_overlay_menu.status_message), "%s", s_notice);
        g_overlay_menu.status_timer = frames;
    }
    s_notice_frames = frames;
}

void issd_menu_render_notification(uint32_t *fb, int width, int height) {
    if (!fb || s_notice_frames <= 0 || !s_notice[0]) return;
    s_notice_frames--;

    /* The message is as long as it needs to be to say what happened, and
     * the screen is 256 pixels wide in 4:3 - so it wraps rather than
     * running off the edge, which would cut off exactly the part that says
     * something went wrong. */
    const int glyph = 8;
    int fit = (width - 16) / glyph;
    if (fit < 8) fit = 8;

    char line[2][96];
    int lines = 1;
    const int len = (int)strlen(s_notice);
    if (len <= fit) {
        snprintf(line[0], sizeof line[0], "%s", s_notice);
    } else {
        int split = fit;
        while (split > 0 && s_notice[split] != ' ') split--;
        if (split == 0) split = fit;          /* one long word: hard break */
        snprintf(line[0], sizeof line[0], "%.*s", split, s_notice);
        const char *rest = s_notice + split;
        while (*rest == ' ') rest++;
        snprintf(line[1], sizeof line[1], "%.*s", fit, rest);
        lines = 2;
    }

    int text_w = 0;
    for (int i = 0; i < lines; i++) {
        const int w = (int)strlen(line[i]) * glyph;
        if (w > text_w) text_w = w;
    }
    const int w = text_w + 12;
    const int h = 6 + lines * 9;
    int x = (width - w) / 2;
    const int y = height - h - 6;
    if (x < 2) x = 2;

    /* Darken behind the text rather than filling it: the message sits over
     * whatever is on screen at boot, which is rarely a flat colour. */
    for (int py = y < 0 ? 0 : y; py < y + h && py < height; py++)
        for (int px = x; px < x + w && px < width; px++) {
            const uint32_t p = fb[py * width + px];
            fb[py * width + px] = 0xFF000000 |
                ((((p >> 16) & 0xFF) / 4) << 16) |
                ((((p >> 8) & 0xFF) / 4) << 8) |
                (((p & 0xFF) / 4));
        }

    const IssdModResult *r = issd_mod_last_result();
    const uint32_t colour = r->errors ? 0xFFFF5555 :
                            r->warnings ? 0xFFFFAA00 : 0xFF88FF88;
    for (int i = 0; i < lines; i++)
        DrawString(fb, width, height, x + 6, y + 3 + i * 9, line[i], colour);
}

void issd_menu_render_notification_display(uint32_t *argb, int width, int height) {
    if (!argb || width <= 0 || height <= 0 || s_notice_frames <= 0) return;
    int cw,ch,scale,ox,oy;
    display_geometry(width,height,&cw,&ch,&scale,&ox,&oy);
    static uint32_t canvas[400*224];
    memset(canvas,0,sizeof canvas);
    int remaining = s_notice_frames;
    issd_menu_render_notification(canvas,cw,ch);
    s_notice_frames = remaining;
    /* Anchor to the bottom edge, keeping the same sharp text scale as menus. */
    int sx,sy,sw,sh;
    display_safe_rectangle(width,height,&sx,&sy,&sw,&sh);
    oy = sy + sh - ch*scale;
    for(int y=0;y<ch;y++) for(int x=0;x<cw;x++) {
        uint32_t p = canvas[y*cw+x];
        if (!(p >> 24)) continue;
        for(int dy=0;dy<scale;dy++) for(int dx=0;dx<scale;dx++)
            argb[(oy+y*scale+dy)*width+ox+x*scale+dx] = p;
    }
}

/* ------------------------------------------------------- FPS counter ----
 *
 * Counts what the player sees (frames handed to the display), what the game
 * is doing (emulated frames) and how even the delivery is. Readings are
 * published twice a second: often enough to follow a change, slow enough to
 * read. Times arrive as SDL_GetPerformanceCounter() values from the host, so
 * nothing here is platform specific. */
#define FPS_WINDOW_SECONDS 0.5
#define FPS_COLUMNS 20

static struct {
    uint64_t last_present;
    unsigned intervals, sims;
    double sum_seconds, max_seconds;      /* the window being collected */
    double fps, sim_fps, avg_ms, max_ms;  /* the last published window */
    bool have_sample;
} s_fps;
static unsigned s_fps_revision;

bool issd_fps_overlay_visible(void) { return g_issd_config.show_fps; }

void issd_fps_reset(void) {
    memset(&s_fps, 0, sizeof s_fps);
    s_fps_revision++;
}

void issd_fps_sim(void) { s_fps.sims++; }

void issd_fps_present(uint64_t now, uint64_t ticks_per_second) {
    if (!ticks_per_second) return;
    if (s_fps.last_present && now >= s_fps.last_present) {
        const double dt = (double)(now - s_fps.last_present) / (double)ticks_per_second;
        s_fps.sum_seconds += dt;
        if (dt > s_fps.max_seconds) s_fps.max_seconds = dt;
        s_fps.intervals++;
    }
    s_fps.last_present = now;
    if (s_fps.sum_seconds < FPS_WINDOW_SECONDS || !s_fps.intervals) return;

    s_fps.fps = s_fps.intervals / s_fps.sum_seconds;
    s_fps.sim_fps = s_fps.sims / s_fps.sum_seconds;
    s_fps.avg_ms = s_fps.sum_seconds / s_fps.intervals * 1000.0;
    s_fps.max_ms = s_fps.max_seconds * 1000.0;
    s_fps.have_sample = true;
    s_fps_revision++;
    /* The next window starts here; last_present carries over so the
     * interval that spans the boundary is not lost. */
    s_fps.intervals = s_fps.sims = 0;
    s_fps.sum_seconds = s_fps.max_seconds = 0.0;
}

unsigned issd_fps_revision(void) { return s_fps_revision; }

int issd_fps_text(char lines[2][40]) {
    lines[0][0] = lines[1][0] = 0;
    if (!s_fps.have_sample) {
        snprintf(lines[0], 40, "FPS --");
        return 2;
    }
    if (s_fps.sim_fps < 0.5) snprintf(lines[0], 40, "%.0f FPS  GAME PAUSED", s_fps.fps);
    else snprintf(lines[0], 40, "%.0f FPS  GAME %.0f", s_fps.fps, s_fps.sim_fps);
    snprintf(lines[1], 40, "%.1f ms  MAX %.1f", s_fps.avg_ms, s_fps.max_ms);
    return 2;
}

/* Text size follows the menu's rule (automatic, or the chosen overlay text
 * scale) but starts a step smaller: this is a gauge, not something to read
 * at length. */
static int fps_scale(int output_h) {
    int scale = g_issd_config.overlay_scale ? g_issd_config.overlay_scale : output_h / 400;
    return scale < 1 ? 1 : scale;
}

bool issd_fps_overlay_layout(int output_w, int output_h, int *x, int *y, int *w, int *h, int *scale_out) {
    if (!g_issd_config.show_fps || output_w <= 0 || output_h <= 0) return false;
    int sx, sy, sw, sh;
    display_safe_rectangle(output_w, output_h, &sx, &sy, &sw, &sh);
    int scale = fps_scale(output_h);
    /* Fixed size, so the panel does not jitter as digits change. */
    while (scale > 1 && ((FPS_COLUMNS * 8 + 8) * scale > sw || (2 * 9 + 6) * scale > sh)) scale--;
    int bw = (FPS_COLUMNS * 8 + 8) * scale;
    int bh = (2 * 9 + 6) * scale;
    if (bw > sw) bw = sw;
    if (bh > sh) bh = sh;
    int margin = 3 * scale;
    if (margin > sw - bw) margin = sw - bw;
    if (margin > sh - bh) margin = sh - bh;
    if (margin < 0) margin = 0;
    *x = sx + margin; *y = sy + margin; *w = bw; *h = bh; *scale_out = scale;
    return true;
}

static void fps_draw_char(uint32_t *buf, int w, int h, int x, int y, int scale, char c, uint32_t colour) {
    if (c < 32 || c > 126) c = ' ';
    const uint8_t *glyph = g_issd_font8x8[c - 32];
    for (int row = 0; row < 8; row++)
        for (int col = 0; col < 8; col++) {
            if (!(glyph[row] & (0x80 >> col))) continue;
            for (int dy = 0; dy < scale; dy++) {
                const int py = y + row * scale + dy;
                if (py < 0 || py >= h) continue;
                for (int dx = 0; dx < scale; dx++) {
                    const int px = x + col * scale + dx;
                    if (px >= 0 && px < w) buf[py * w + px] = colour;
                }
            }
        }
}

void issd_fps_overlay_render(uint32_t *argb, int w, int h, int scale) {
    if (!argb || w <= 0 || h <= 0 || scale < 1) return;
    /* Translucent backing keeps the digits legible over any scene. */
    for (int i = 0; i < w * h; i++) argb[i] = 0xB0000000;
    char lines[2][40];
    issd_fps_text(lines);
    /* Green while the game keeps its 60, amber when it slips, red when it
     * stumbles; a worst frame past two ticks turns the second line amber. */
    uint32_t first = 0xFF66FF99, second = 0xFFE0E0E0;
    if (s_fps.have_sample) {
        if (s_fps.sim_fps >= 0.5 && s_fps.sim_fps < 40.0) first = 0xFFFF5555;
        else if (s_fps.sim_fps >= 0.5 && s_fps.sim_fps < 55.0) first = 0xFFFFAA00;
        if (s_fps.max_ms >= 34.0) second = 0xFFFFAA00;
    }
    for (int line = 0; line < 2; line++) {
        const uint32_t colour = line == 0 ? first : second;
        for (int i = 0; i < FPS_COLUMNS && lines[line][i]; i++)
            fps_draw_char(argb, w, h, (4 + i * 8) * scale, (3 + line * 9) * scale, scale,
                          lines[line][i], colour);
    }
}


/* ------------------------------------------- stadium name plate ------ */

/* The cartridge draws a stadium's name on the select screen from a list of
 * pre-rendered plate graphics, chosen by slot number. There are more of
 * them than there are stadiums - the ninth reads ALL STAR - but only so
 * many, and none of them says what a mod pack called its stadium. That is
 * the one thing that capped how many stadiums were worth adding.
 *
 * So the host repaints the plate. The rectangle, the grey gradient down it
 * and the blue of its lettering were all measured off the real screen.
 * Everything else about the screen is left exactly as the game drew it.
 */
#define PLATE_X0      56
#define PLATE_X1     127
#define PLATE_Y0      48
#define PLATE_Y1      63
#define PLATE_INK   0xFF1039B5u

/* Row shades sampled from a letter-free column of the real plate. */
static const uint8_t kPlateRow[PLATE_Y1 - PLATE_Y0 + 1] = {
    255, 231, 231, 214, 214, 214, 231, 231,
    198, 198, 198, 173, 173, 173, 198,  99
};

/* Identifying the screen took two attempts. $7E0076 looked like a screen
 * id across one pair of captures and turned out to be a frame counter.
 * The four background scroll positions are the real signature: 52, 44, 48
 * and 40 on this screen, at every frame and for every stadium, and
 * different on team select - which shares the same game mode - as well as
 * on the pre-match screen and in play. */
#define STADIUM_SELECTOR 0x154Cu

static bool on_stadium_select(void) {
    static const uint8_t kScroll[4] = { 52, 44, 48, 40 };
    if (g_ram[0x32] != 0x06 || g_ram[0x70] != 0x0C) return false;
    for (int i = 0; i < 4; i++)
        if (g_ram[0x18 + i * 2] != kScroll[i]) return false;
    return true;
}

void issd_menu_render_stadium_plate(uint32_t *fb, int width, int height,
                                    int margin) {
    if (!fb) return;
    if (!on_stadium_select()) return;

    const int slot = g_ram[STADIUM_SELECTOR];
    const char *name = issd_mod_stadium_plate_name(slot);
    if (!name || !name[0]) return;        /* the cartridge's own plate stands */

    /* Condense before truncating: the plate is nine characters wide at the
     * normal pitch and twelve at the tighter one, which is enough for the
     * kind of name a ground actually has. */
    int len = (int)strlen(name);
    const int room = PLATE_X1 - PLATE_X0 + 1;
    int advance = 8;
    if (len * advance > room) advance = 6;
    if (len * advance > room) len = room / advance;

    for (int y = PLATE_Y0; y <= PLATE_Y1; y++) {
        if (y < 0 || y >= height) continue;
        const uint8_t v = kPlateRow[y - PLATE_Y0];
        const uint32_t shade = 0xFF000000u | ((uint32_t)v << 16) |
                               ((uint32_t)v << 8) | v;
        for (int x = PLATE_X0; x <= PLATE_X1; x++) {
            const int px = margin + x;
            if (px < 0 || px >= width) continue;
            fb[(size_t)y * width + px] = shade;
        }
    }

    int x = margin + PLATE_X0 + (room - len * advance) / 2;
    const int y = PLATE_Y0 + 4;
    for (int i = 0; i < len; i++, x += advance)
        DrawChar(fb, width, height, x, y, name[i], PLATE_INK);
}

/* ---------------------------------------------- team name plate ------ */

/* The team select screen names the highlighted team on a blue plate beside
 * its flag, and like the stadium plate that name is a pre-rendered graphic:
 * there is one per team and no way to add a word the cartridge does not
 * already draw. A pack that turns Uruguay into Chivas gets everything else -
 * the squad, the shape, the strip - and a plate still reading URUGUAY.
 *
 * So the host repaints it. Measured off the real screen: the plate is x
 * 160-231, y 32-46, its blue runs as a gradient down the rows, and the
 * lettering is yellow with a magenta outline. The flag to its left is left
 * alone - it is the team's own and a club has no flag anyway.
 *
 * $7E1526 holds the highlighted team doubled, which is how the screen
 * indexes its tables; found by capturing the six cells of one group and
 * looking for the byte that counted 60, 62, 64, 66, 68, 70. */
#define TEAM_PLATE_X0   160
#define TEAM_PLATE_X1   231
#define TEAM_PLATE_Y0    32
#define TEAM_PLATE_Y1    46
#define TEAM_PLATE_INK    0xFFFFFF00u   /* yellow */
#define TEAM_PLATE_EDGE   0xFFEF0063u   /* magenta outline */
#define TEAM_SELECTOR   0x1526u

/* The plate's blue, row by row, sampled from a letter-free column. */
static const uint32_t kTeamPlateRow[TEAM_PLATE_Y1 - TEAM_PLATE_Y0 + 1] = {
    0xFF9CEFFFu, 0xFF31BDFFu, 0xFF31BDFFu, 0xFF4ACEFFu, 0xFF4ACEFFu,
    0xFF4ACEFFu, 0xFF31BDFFu, 0xFF31BDFFu, 0xFF31A5FFu, 0xFF31A5FFu,
    0xFF31A5FFu, 0xFF2184FFu, 0xFF2184FFu, 0xFF2184FFu, 0xFF31A5FFu
};

/* The two select screens share a game mode, so the scroll positions are what
 * tells them apart: 20, 36, 16, 32 here against the stadium screen's 52, 44,
 * 48, 40. */
static bool on_team_select(void) {
    static const uint8_t kScroll[4] = { 20, 36, 16, 32 };
    if (g_ram[0x32] != 0x06 || g_ram[0x70] != 0x0C) return false;
    for (int i = 0; i < 4; i++)
        if (g_ram[0x18 + i * 2] != kScroll[i]) return false;
    return true;
}

void issd_menu_render_team_plate(uint32_t *fb, int width, int height,
                                 int margin) {
    if (!fb) return;
    if (!on_team_select()) return;

    const int team = g_ram[TEAM_SELECTOR] / 2;
    const char *name = issd_mod_team_plate_name(team);
    if (!name || !name[0]) return;      /* the cartridge's own plate stands */

    int len = (int)strlen(name);
    const int room = TEAM_PLATE_X1 - TEAM_PLATE_X0 + 1;
    int advance = 8;
    if (len * advance > room) advance = 6;
    if (len * advance > room) len = room / advance;

    for (int y = TEAM_PLATE_Y0; y <= TEAM_PLATE_Y1; y++) {
        if (y < 0 || y >= height) continue;
        const uint32_t shade = kTeamPlateRow[y - TEAM_PLATE_Y0];
        for (int x = TEAM_PLATE_X0; x <= TEAM_PLATE_X1; x++) {
            const int px = margin + x;
            if (px < 0 || px >= width) continue;
            fb[(size_t)y * width + px] = shade;
        }
    }

    /* Outline first, then the letter on top: that is what the cartridge's
     * own plates look like, and it keeps yellow legible on pale blue. */
    const int x0 = margin + TEAM_PLATE_X0 + (room - len * advance) / 2;
    const int y = TEAM_PLATE_Y0 + 4;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            int x = x0 + dx;
            for (int i = 0; i < len; i++, x += advance)
                DrawChar(fb, width, height, x, y + dy, name[i], TEAM_PLATE_EDGE);
        }
    }
    int x = x0;
    for (int i = 0; i < len; i++, x += advance)
        DrawChar(fb, width, height, x, y, name[i], TEAM_PLATE_INK);
}

/* --------------------------------------------- team photograph ------- */

/* Beside the plate the select screen shows the squad lined up for a
 * photograph. Those are per-team graphics in the cartridge, compressed, and
 * there is no spare one to point a new club at - so the host draws over the
 * frame instead, from a BMP the pack ships.
 *
 * The frame's inside was measured off the screen: x 24-119, y 40-111,
 * ninety-six by seventy-two, with the cartridge's own grey mount left
 * showing around it. Any size of BMP is accepted and sampled to fit, which
 * keeps the authoring end forgiving.
 */
#define PHOTO_X0   24
#define PHOTO_Y0   40
#define PHOTO_W    96
#define PHOTO_H    72

#pragma pack(push, 1)
typedef struct {
    uint16_t type; uint32_t size; uint16_t r1, r2; uint32_t offset;
} PhotoFileHeader;
typedef struct {
    uint32_t size; int32_t w, h; uint16_t planes, bits;
    uint32_t compression, image_bytes;
    int32_t  xppm, yppm; uint32_t used, important;
} PhotoInfoHeader;
#pragma pack(pop)

/* One photograph is cached at a time: the screen shows one at a time, and
 * re-reading the file every frame while a player scrolls the grid would be
 * a silly amount of disk work. */
static uint32_t s_photo[PHOTO_W * PHOTO_H];
static int      s_photo_team = -1;
static bool     s_photo_ok;

static bool photo_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    PhotoFileHeader fh;
    PhotoInfoHeader ih;
    if (fread(&fh, sizeof fh, 1, f) != 1 || fread(&ih, sizeof ih, 1, f) != 1 ||
        fh.type != 0x4D42 || ih.bits != 32 || ih.compression > 3) {
        fclose(f);
        return false;
    }
    const int w = ih.w;
    const int h = ih.h < 0 ? -ih.h : ih.h;
    if (w <= 0 || h <= 0 || (long)w * h > 4L * 1024 * 1024) { fclose(f); return false; }

    uint32_t *src = (uint32_t *)malloc((size_t)w * h * sizeof(uint32_t));
    if (!src) { fclose(f); return false; }
    if (fseek(f, (long)fh.offset, SEEK_SET) != 0 ||
        fread(src, sizeof(uint32_t), (size_t)w * h, f) != (size_t)w * h) {
        free(src); fclose(f); return false;
    }
    fclose(f);

    for (int y = 0; y < PHOTO_H; y++) {
        int sy = y * h / PHOTO_H;
        if (ih.h > 0) sy = h - 1 - sy;          /* bottom-up, as most save */
        for (int x = 0; x < PHOTO_W; x++) {
            const int sx = x * w / PHOTO_W;
            s_photo[y * PHOTO_W + x] = 0xFF000000u | src[sy * w + sx];
        }
    }
    free(src);
    return true;
}

void issd_menu_render_team_photo(uint32_t *fb, int width, int height,
                                 int margin) {
    if (!fb) return;
    if (!on_team_select()) return;

    const int team = g_ram[TEAM_SELECTOR] / 2;
    if (team != s_photo_team) {
        char path[512];
        s_photo_team = team;
        s_photo_ok = issd_mod_team_photo_path(team, path, sizeof path) &&
                     photo_load(path);
        if (!s_photo_ok && path[0] && issd_mod_team_photo_path(team, path, sizeof path))
            fprintf(stderr, "[Mods] cannot read the squad photograph '%s'.\n", path);
    }
    if (!s_photo_ok) return;                 /* the cartridge's own stands */

    for (int y = 0; y < PHOTO_H; y++) {
        const int py = PHOTO_Y0 + y;
        if (py < 0 || py >= height) continue;
        for (int x = 0; x < PHOTO_W; x++) {
            const int px = margin + PHOTO_X0 + x;
            if (px < 0 || px >= width) continue;
            fb[(size_t)py * width + px] = s_photo[y * PHOTO_W + x];
        }
    }
}

/* ------------------------------------------- team grid names --------- */

/* The plate beside the flag is not the only place a team is named: the
 * grid underneath labels all six cells of the group, and those are
 * graphics too. Renaming only the plate leaves a pack looking half
 * applied - the plate says CHIVAS and the cell below still says ALL STAR.
 *
 * The cell rectangles were measured off the screen: three columns centred
 * on x 71, 127 and 183, two rows of text at y 168 and 200, white on the
 * panel's dark blue. Which team is in which cell comes from the
 * cartridge's own table rather than from anything assumed here. */
static const int kGridColumn[3] = { 71, 127, 183 };
static const int kGridRow[2]    = { 168, 200 };
#define GRID_CELL_W      54
#define GRID_TEXT_H       8
#define GRID_PANEL   0xFF00108Cu
#define GRID_INK     0xFFEFFFFFu

void issd_menu_render_team_grid(uint32_t *fb, int width, int height,
                                int margin) {
    if (!fb) return;
    if (!on_team_select()) return;

    /* Which page is showing: find the highlighted team's cell and round
     * down to its group of six. */
    const int here = issd_mod_team_cell(g_ram[TEAM_SELECTOR] / 2);
    if (here < 0) return;
    const int first = (here / 6) * 6;

    for (int slot = 0; slot < 6; slot++) {
        const int team = issd_mod_cell_team(first + slot);
        if (team < 0) continue;
        const char *name = issd_mod_team_plate_name(team);
        if (!name || !name[0]) continue;   /* the cartridge's own stands */

        const int cx = kGridColumn[slot % 3];
        const int ty = kGridRow[slot / 3];

        for (int y = ty; y < ty + GRID_TEXT_H; y++) {
            if (y < 0 || y >= height) continue;
            for (int x = cx - GRID_CELL_W / 2; x <= cx + GRID_CELL_W / 2; x++) {
                const int px = margin + x;
                if (px < 0 || px >= width) continue;
                fb[(size_t)y * width + px] = GRID_PANEL;
            }
        }

        /* The cartridge's own labels are a condensed font this one has no
         * match for, so the name is squeezed and then cut. */
        int len = (int)strlen(name);
        int advance = 6;
        if (len * advance > GRID_CELL_W) advance = 5;
        if (len * advance > GRID_CELL_W) len = GRID_CELL_W / advance;
        int x = margin + cx - (len * advance) / 2;
        for (int i = 0; i < len; i++, x += advance)
            DrawChar(fb, width, height, x, ty, name[i], GRID_INK);
    }
}

/* ------------------------------------------- team flags --------------- */

#define FLAG_W 24
#define FLAG_H 16

static uint32_t s_flags[42][FLAG_W * FLAG_H];
static bool     s_flag_loaded[42];
static bool     s_flag_ok[42];
static char     s_flag_paths[42][512];

static bool flag_load(int team_id, const char *path) {
    if (team_id < 0 || team_id >= 42 || !path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    PhotoFileHeader fh;
    PhotoInfoHeader ih;
    if (fread(&fh, sizeof fh, 1, f) != 1 || fread(&ih, sizeof ih, 1, f) != 1 ||
        fh.type != 0x4D42 || ih.bits != 32 || ih.compression > 3) {
        fclose(f);
        return false;
    }
    const int w = ih.w;
    const int h = ih.h < 0 ? -ih.h : ih.h;
    if (w <= 0 || h <= 0 || (long)w * h > 4L * 1024 * 1024) { fclose(f); return false; }

    uint32_t *src = (uint32_t *)malloc((size_t)w * h * sizeof(uint32_t));
    if (!src) { fclose(f); return false; }
    if (fseek(f, (long)fh.offset, SEEK_SET) != 0 ||
        fread(src, sizeof(uint32_t), (size_t)w * h, f) != (size_t)w * h) {
        free(src); fclose(f); return false;
    }
    fclose(f);

    for (int y = 0; y < FLAG_H; y++) {
        int sy = y * h / FLAG_H;
        if (ih.h > 0) sy = h - 1 - sy;
        for (int x = 0; x < FLAG_W; x++) {
            const int sx = x * w / FLAG_W;
            s_flags[team_id][y * FLAG_W + x] = 0xFF000000u | src[sy * w + sx];
        }
    }
    free(src);
    return true;
}

static void ensure_flag_loaded(int team_id) {
    if (team_id < 0 || team_id >= 42) return;
    char path[512]={0};
    bool found=issd_mod_team_flag_path(team_id,path,sizeof path);
    if (s_flag_loaded[team_id] && !strcmp(path,s_flag_paths[team_id])) return;
    s_flag_loaded[team_id]=true;
    snprintf(s_flag_paths[team_id],sizeof s_flag_paths[team_id],"%s",path);
    s_flag_ok[team_id]=found && flag_load(team_id,path);
}

bool issd_menu_team_flag_available(int team_id) {
    if(team_id<0 || team_id>=42) return false;
    ensure_flag_loaded(team_id);
    return s_flag_ok[team_id];
}

/* Native identities move with the cartridge's own sprite objects. Clip to
 * the logical guest viewport, including partially entering/leaving panels. */
void issd_menu_draw_team_identity(uint32_t *fb,int width,int height,int margin,
                                  int team,int x,int y,int room,int tall,bool flag) {
    if(!fb || width<=0 || height<=0 || room<=0 || tall<=0 ||
       team<0 || team>=42 || margin<0 || room>256 || tall>64) return;
    const char *name=issd_mod_team_plate_name(team);
    if(flag) { if(!issd_menu_team_flag_available(team)) return; }
    else if(!name || !name[0]) return;
    int len=name ? (int)strlen(name) : 0;
    int dw=flag ? room : (len*8<room ? len*8 : room);
    int dh=flag ? tall : (tall<8 ? tall : 8);
    int top=y+(flag ? 0 : (tall-dh)/2);
    for(int py=0;py<dh;py++) for(int px=0;px<dw;px++) {
        int gx=x+px,gy=top+py,fx=margin+gx;
        if(gx<0 || gx>=256 || fx<0 || fx>=width || gy<0 || gy>=height) continue;
        uint32_t color;
        if(flag) color=s_flags[team][(py*FLAG_H/dh)*FLAG_W+px*FLAG_W/dw];
        else {
            int source=px*len*8/dw;
            unsigned ch=(unsigned char)name[source/8];
            if(ch<32 || ch>126 || !(g_issd_font8x8[ch-32][py*8/dh] & (0x80>>(source%8)))) continue;
            color=TEAM_PLATE_INK;
        }
        fb[(size_t)gy*width+fx]=color;
    }
}

static void draw_flag(uint32_t *fb, int width, int height, int dst_x, int dst_y, int team_id) {
    if (team_id < 0 || team_id >= 42) return;
    ensure_flag_loaded(team_id);
    if (!s_flag_ok[team_id]) return;
    for (int y = 0; y < FLAG_H; y++) {
        const int py = dst_y + y;
        if (py < 0 || py >= height) continue;
        for (int x = 0; x < FLAG_W; x++) {
            const int px = dst_x + x;
            if (px < 0 || px >= width) continue;
            uint32_t color = s_flags[team_id][y * FLAG_W + x];
            if ((color >> 24) != 0) {
                fb[(size_t)py * width + px] = color;
            }
        }
    }
}

static void draw_outlined_text(uint32_t *fb, int width, int height,
                               int x0, int y0, const char *text, int advance,
                               uint32_t text_color, uint32_t edge_color) {
    if (!text || !text[0]) return;
    int len = (int)strlen(text);
    if (edge_color != 0) {
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy) continue;
                int x = x0 + dx;
                for (int i = 0; i < len; i++, x += advance)
                    DrawChar(fb, width, height, x, y0 + dy, text[i], edge_color);
            }
        }
    }
    int x = x0;
    for (int i = 0; i < len; i++, x += advance)
        DrawChar(fb, width, height, x, y0, text[i], text_color);
}

static void draw_gradient_plate(uint32_t *fb, int width, int height, int margin,
                                int x0, int x1, int y0, const char *name) {
    if (!name || !name[0]) return;
    int len = (int)strlen(name);
    const int room = x1 - x0 + 1;
    int advance = 8;
    if (len * advance > room) advance = 6;
    if (len * advance > room) len = room / advance;

    for (int y = y0; y <= y0 + (TEAM_PLATE_Y1 - TEAM_PLATE_Y0); y++) {
        if (y < 0 || y >= height) continue;
        const uint32_t shade = kTeamPlateRow[y - y0];
        for (int x = x0; x <= x1; x++) {
            const int px = margin + x;
            if (px < 0 || px >= width) continue;
            fb[(size_t)y * width + px] = shade;
        }
    }

    const int tx = margin + x0 + (room - len * advance) / 2;
    const int ty = y0 + 4;
    draw_outlined_text(fb, width, height, tx, ty, name, advance,
                       TEAM_PLATE_INK, TEAM_PLATE_EDGE);
}

static bool on_handicap_screen(void) {
    return (g_ram[0x32] == 0x06 && g_ram[0x70] == 0x0C &&
            g_ram[0x18] == 116 && g_ram[0x1A] == 28);
}

static bool on_tonights_game_screen(void) {
    return (g_ram[0x32] == 0x06 && g_ram[0x70] == 0x0C &&
            g_ram[0x18] == 116 && g_ram[0x1A] == 52);
}


void issd_menu_render_team_flags(uint32_t *fb, int width, int height, int margin) {
    if (!fb) return;

    /* 1. Team Selection Screen */
    if (on_team_select()) {
        const int sel_team = g_ram[TEAM_SELECTOR] / 2;
        if (sel_team >= 0 && sel_team < 42) {
            draw_flag(fb, width, height, margin + 135, 32, sel_team);
        }

        const int here = issd_mod_team_cell(sel_team);
        if (here >= 0) {
            const int first = (here / 6) * 6;
            static const int kFlagCol[3] = { 60, 116, 172 };
            for (int slot = 0; slot < 6; slot++) {
                const int team = issd_mod_cell_team(first + slot);
                if (team < 0 || team >= 42) continue;
                const int fx = margin + kFlagCol[slot % 3];
                const int fy = (slot < 3) ? 151 : 183;
                draw_flag(fb, width, height, fx, fy, team);
            }
        }
        return;
    }

    /* 2. Handicap Screen */
    if (on_handicap_screen()) {
        const int p1_team = g_ram[0x0DA0] / 2;
        const int p2_team = g_ram[0x0EA0] / 2;

        if (p1_team >= 0 && p1_team < 42) {
            draw_flag(fb, width, height, margin + 92, 31, p1_team);
            const char *p1_name = issd_mod_team_plate_name(p1_team);
            if (p1_name && p1_name[0]) {
                for (int y = 47; y <= 55; y++) {
                    for (int x = 76; x <= 124; x++) {
                        fb[(size_t)y * width + (margin + x)] = 0xFF2152BDu;
                    }
                }
                int len = (int)strlen(p1_name);
                int advance = 6;
                if (len * advance > 48) advance = 5;
                if (len * advance > 48) len = 48 / advance;
                int sx = margin + 104 - (len * advance) / 2;
                draw_outlined_text(fb, width, height, sx, 48, p1_name, advance,
                                   0xFFFFFFFFu, 0xFF000000u);
            }
        }

        if (p2_team >= 0 && p2_team < 42) {
            draw_flag(fb, width, height, margin + 140, 31, p2_team);
            const char *p2_name = issd_mod_team_plate_name(p2_team);
            if (p2_name && p2_name[0]) {
                for (int y = 47; y <= 55; y++) {
                    for (int x = 136; x <= 184; x++) {
                        fb[(size_t)y * width + (margin + x)] = 0xFF2152BDu;
                    }
                }
                int len = (int)strlen(p2_name);
                int advance = 6;
                if (len * advance > 48) advance = 5;
                if (len * advance > 48) len = 48 / advance;
                int sx = margin + 152 - (len * advance) / 2;
                draw_outlined_text(fb, width, height, sx, 48, p2_name, advance,
                                   0xFFFFFFFFu, 0xFF000000u);
            }
        }
        return;
    }

    /* 3. Tonight's Game Screen */
    if (on_tonights_game_screen()) {
        const int p1_team = g_ram[0x0DA0] / 2;
        const int p2_team = g_ram[0x0EA0] / 2;

        if (p1_team >= 0 && p1_team < 42) {
            draw_flag(fb, width, height, margin + 88, 55, p1_team);
            const char *p1_name = issd_mod_team_plate_name(p1_team);
            if (p1_name && p1_name[0]) {
                draw_gradient_plate(fb, width, height, margin, 17, 86, 56, p1_name);
            }
        }

        if (p2_team >= 0 && p2_team < 42) {
            draw_flag(fb, width, height, margin + 144, 55, p2_team);
            const char *p2_name = issd_mod_team_plate_name(p2_team);
            if (p2_name && p2_name[0]) {
                draw_gradient_plate(fb, width, height, margin, 169, 238, 56, p2_name);
            }
        }
        return;
    }

    /* Animated presentation identities use exact native sprite matching in
     * issd_team_visual; stationary repainting would leave stock names behind. */

    /* 5. In-Match HUD Scoreboard: Live play (Mode 0x08) */
    if (g_ram[0x70] == 0x08) {
        const int p1_team = g_ram[0x0DA0] / 2;
        const int p2_team = g_ram[0x0EA0] / 2;

        if (p1_team >= 0 && p1_team < 42) {
            draw_flag(fb, width, height, margin + 12, 8, p1_team);
            const char *p1_name = issd_mod_team_plate_name(p1_team);
            if (p1_name && p1_name[0]) {
                for (int y = 24; y < 32; y++) {
                    for (int x = 8; x < 44; x++) {
                        fb[(size_t)y * width + (margin + x)] = 0xFF00108Cu;
                    }
                }
                int len = (int)strlen(p1_name);
                int advance = 5;
                if (len * advance > 36) len = 36 / advance;
                int sx = margin + 26 - (len * advance) / 2;
                draw_outlined_text(fb, width, height, sx, 24, p1_name, advance,
                                   0xFFFFFFFFu, 0xFF000000u);
            }
        }

        if (p2_team >= 0 && p2_team < 42) {
            draw_flag(fb, width, height, margin + 84, 8, p2_team);
            const char *p2_name = issd_mod_team_plate_name(p2_team);
            if (p2_name && p2_name[0]) {
                for (int y = 24; y < 32; y++) {
                    for (int x = 80; x < 116; x++) {
                        fb[(size_t)y * width + (margin + x)] = 0xFF00108Cu;
                    }
                }
                int len = (int)strlen(p2_name);
                int advance = 5;
                if (len * advance > 36) len = 36 / advance;
                int sx = margin + 98 - (len * advance) / 2;
                draw_outlined_text(fb, width, height, sx, 24, p2_name, advance,
                                   0xFFFFFFFFu, 0xFF000000u);
            }
        }
    }
}
