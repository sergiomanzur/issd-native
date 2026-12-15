/* The F1 menu is a tree of list pages (top level, Display & Performance,
 * System) driven by row tables, plus the FPS counter overlay. These tests pin
 * the behaviour a player relies on: where Back returns to, that headers are
 * skipped, that display settings persist at once without touching the game,
 * and that the FPS counter is opt-in, safe-area aware and cheap to keep up. */
#define main existing_menu_test_main
#include "test_menu_internal_res_native.c"
#undef main
#include <limits.h>
#include <stdlib.h>

static IssdConfig load_saved(void) {
    IssdConfig loaded;
    issd_config_init_defaults(&loaded);
    assert(issd_config_load(&loaded, "pages-test.ini"));
    return loaded;
}

static void press_down_to(IssdMenuRow row) {
    for (int guard = 0; guard < 64 && issd_menu_current_row() != row; guard++)
        issd_menu_navigate_down();
    assert(issd_menu_current_row() == row);
}

static void test_top_level_order_and_back(void) {
    issd_menu_init();
    issd_menu_open();
    /* The pause actions come first, then state, then one entry per area. */
    static const IssdMenuRow order[] = {
        ISSD_ROW_RESUME, ISSD_ROW_RESTART_MATCH, ISSD_ROW_BACK_TO_MAIN, ISSD_ROW_CONTINUE,
        ISSD_ROW_SAVE_STATE, ISSD_ROW_LOAD_STATE, ISSD_ROW_VOLUME,
        ISSD_ROW_OPEN_DISPLAY, ISSD_ROW_OPEN_GRAPHICS, ISSD_ROW_OPEN_CONTROLS,
        ISSD_ROW_OPEN_GAMEPLAY, ISSD_ROW_OPEN_MODS, ISSD_ROW_OPEN_PASSWORD,
        ISSD_ROW_OPEN_SYSTEM, ISSD_ROW_QUIT
    };
    for (unsigned i = 0; i < sizeof order / sizeof order[0]; i++) {
        assert(issd_menu_current_row() == order[i]);
        issd_menu_navigate_down();
    }
    assert(issd_menu_current_row() == ISSD_ROW_RESUME); /* wraps */
    issd_menu_navigate_up();
    assert(issd_menu_current_row() == ISSD_ROW_QUIT);

    /* Every area returns to the row that opened it, so the player never
     * loses their place. */
    static const struct { IssdMenuRow row; IssdMenuPage page; } areas[] = {
        { ISSD_ROW_OPEN_DISPLAY, ISSD_MENU_PAGE_DISPLAY },
        { ISSD_ROW_OPEN_SYSTEM, ISSD_MENU_PAGE_SYSTEM },
        { ISSD_ROW_OPEN_GRAPHICS, ISSD_MENU_PAGE_GRAPHICS },
        { ISSD_ROW_OPEN_GAMEPLAY, ISSD_MENU_PAGE_GAMEPLAY },
        { ISSD_ROW_OPEN_CONTROLS, ISSD_MENU_PAGE_CONTROLS },
        { ISSD_ROW_OPEN_MODS, ISSD_MENU_PAGE_MODS },
    };
    for (unsigned i = 0; i < sizeof areas / sizeof areas[0]; i++) {
        issd_menu_focus_row(areas[i].row);
        assert(g_overlay_menu.page == ISSD_MENU_PAGE_MAIN);
        issd_menu_confirm();
        assert(g_overlay_menu.page == areas[i].page);
        issd_menu_cancel();
        assert(g_overlay_menu.page == ISSD_MENU_PAGE_MAIN);
        assert(issd_menu_current_row() == areas[i].row);
        assert(issd_menu_is_open());
    }
    /* Left and right open an area as well, like they always did. */
    issd_menu_focus_row(ISSD_ROW_OPEN_DISPLAY);
    issd_menu_navigate_right();
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_DISPLAY);
    issd_menu_cancel();
    /* Escape on the top level closes the menu. */
    issd_menu_cancel();
    assert(!issd_menu_is_open());

    /* F1 from inside a page closes the menu; reopening starts on the top
     * level at a real row, never on a leftover position from that page. */
    issd_menu_open();
    issd_menu_focus_row(ISSD_ROW_OPEN_GRAPHICS);
    issd_menu_confirm();
    g_overlay_menu.current_item = 21; /* Graphics' Back row, past the end of the top level */
    issd_menu_toggle();
    assert(!issd_menu_is_open());
    issd_menu_toggle();
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_MAIN && issd_menu_current_row() == ISSD_ROW_RESUME);
    /* From the top level the cursor is remembered. */
    issd_menu_focus_row(ISSD_ROW_OPEN_MODS);
    issd_menu_toggle();
    issd_menu_toggle();
    assert(issd_menu_current_row() == ISSD_ROW_OPEN_MODS);
    issd_menu_close();
}

static void test_display_page(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_config_set_default_path("pages-test.ini");
    issd_menu_init();
    issd_menu_open();
    issd_menu_set_save_context_callback(prepare_context);
    const int contexts_before = prepared_contexts;

    issd_menu_focus_row(ISSD_ROW_OPEN_DISPLAY);
    issd_menu_confirm();
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_DISPLAY);
    /* The page opens on a setting, with its heading visible above it. */
    assert(issd_menu_current_row() == ISSD_ROW_ASPECT && g_overlay_menu.scroll == 0);

    /* Walk the whole page twice: headings are never landed on. */
    int landed = 0;
    for (int i = 0; i < 30; i++) {
        issd_menu_navigate_down();
        const IssdMenuRow row = issd_menu_current_row();
        assert(row != ISSD_ROW_HEADER_PICTURE && row != ISSD_ROW_HEADER_PERFORMANCE);
        landed++;
    }
    assert(landed == 30);
    issd_menu_focus_row(ISSD_ROW_ASPECT);
    issd_menu_cancel();
    issd_menu_focus_row(ISSD_ROW_OPEN_DISPLAY);
    issd_menu_confirm();
    issd_menu_navigate_up(); /* Back, from the first row */
    assert(issd_menu_current_row() == ISSD_ROW_BACK);

    /* Each display setting persists the moment it changes, in both directions,
     * and none of them prepares a game save context. */
    issd_menu_focus_row(ISSD_ROW_ASPECT);
    const IssdAspectRatio aspect = g_issd_config.aspect_ratio;
    issd_menu_navigate_right();
    assert((int)g_issd_config.aspect_ratio == ((int)aspect + 1) % ISSD_ASPECT_COUNT);
    assert(load_saved().aspect_ratio == g_issd_config.aspect_ratio);
    issd_menu_navigate_left();
    assert(g_issd_config.aspect_ratio == aspect);

    issd_menu_focus_row(ISSD_ROW_WIDESCREEN);
    const bool widescreen = g_issd_config.true_widescreen;
    issd_menu_confirm();
    assert(g_issd_config.true_widescreen == !widescreen && load_saved().true_widescreen == !widescreen);
    issd_menu_navigate_left();
    assert(g_issd_config.true_widescreen == widescreen && load_saved().true_widescreen == widescreen);

    issd_menu_focus_row(ISSD_ROW_FILTER);
    g_issd_config.scaling_filter = ISSD_FILTER_NEAREST;
    issd_menu_navigate_left();
    assert(g_issd_config.scaling_filter == ISSD_FILTER_SHARP);
    assert(load_saved().scaling_filter == ISSD_FILTER_SHARP);

    issd_menu_focus_row(ISSD_ROW_INTERNAL_RES);
    g_issd_config.internal_res = ISSD_RES_1X;
    issd_menu_navigate_right(); /* SHARP uses the intermediate */
    assert(g_issd_config.internal_res == ISSD_RES_2X && load_saved().internal_res == ISSD_RES_2X);

    issd_menu_focus_row(ISSD_ROW_TARGET_FPS);
    static const int presets[] = { 60, 120, 144, 165, 240, 0 };
    g_issd_config.target_fps = 60;
    for (int i = 1; i <= 6; i++) {
        issd_menu_navigate_right();
        assert(g_issd_config.target_fps == presets[i % 6]);
        assert(load_saved().target_fps == presets[i % 6]);
    }
    issd_menu_navigate_left();
    assert(g_issd_config.target_fps == 0);

    issd_menu_focus_row(ISSD_ROW_VSYNC);
    assert(g_issd_config.vsync);
    issd_menu_confirm();
    assert(!g_issd_config.vsync && !load_saved().vsync);
    issd_menu_confirm();
    assert(g_issd_config.vsync && load_saved().vsync);

    assert(prepared_contexts == contexts_before);

    /* Back is a row of its own and returns to the top level. */
    issd_menu_focus_row(ISSD_ROW_OPEN_DISPLAY);
    issd_menu_confirm();
    press_down_to(ISSD_ROW_BACK);
    issd_menu_confirm();
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_MAIN && issd_menu_current_row() == ISSD_ROW_OPEN_DISPLAY);
}

static void test_show_fps_setting(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_config_set_default_path("pages-test.ini");
    issd_menu_init();
    issd_menu_open();
    assert(!g_issd_config.show_fps && !issd_fps_overlay_visible()); /* opt-in */

    issd_menu_focus_row(ISSD_ROW_OPEN_DISPLAY);
    issd_menu_confirm();
    press_down_to(ISSD_ROW_SHOW_FPS);
    issd_menu_confirm();
    assert(g_issd_config.show_fps && issd_fps_overlay_visible());
    assert(load_saved().show_fps);
    issd_menu_navigate_left();
    assert(!g_issd_config.show_fps && !load_saved().show_fps);

    /* Turning it on starts a clean reading rather than showing a stale one. */
    char lines[2][40];
    issd_fps_reset();
    for (int i = 0; i < 70; i++) issd_fps_present((uint64_t)i * 1000, 60000);
    issd_fps_text(lines);
    assert(strstr(lines[0], "60 FPS"));
    issd_menu_navigate_right();
    issd_fps_text(lines);
    assert(strcmp(lines[0], "FPS --") == 0);
}

static void test_system_page_and_top_level_actions(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_config_set_default_path("pages-test.ini");
    issd_menu_init();
    issd_menu_open();
    issd_menu_focus_row(ISSD_ROW_OPEN_SYSTEM);
    issd_menu_confirm();
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_SYSTEM);
    assert(!(issd_menu_current_row() == ISSD_ROW_HEADER_ADVANCED ||
             issd_menu_current_row() == ISSD_ROW_HEADER_FILES));

    /* Debug/JPN flips the three guest flags and back, and is not saved here. */
    memset(g_ram, 0xAA, 0x20000);
    press_down_to(ISSD_ROW_DEBUG_JPN);
    issd_menu_confirm();
    assert(g_issd_config.debug_unhooked_code);
    assert(g_ram[0x1D854] == 1 && g_ram[0x1D856] == 1 && g_ram[0x1D858] == 1 && g_ram[0x1D855] == 0);
    issd_menu_navigate_left();
    assert(!g_issd_config.debug_unhooked_code);
    assert(g_ram[0x1D854] == 0 && g_ram[0x1D856] == 0 && g_ram[0x1D858] == 0);
    assert(g_ram[0x1D853] == 0xAA && g_ram[0x1D85A] == 0xAA);

    const int restarts = restart_requests;
    press_down_to(ISSD_ROW_SAVE_RESTART);
    issd_menu_confirm();
    assert(restart_requests == restarts + 1);
    press_down_to(ISSD_ROW_BACK);
    issd_menu_confirm();
    assert(issd_menu_current_row() == ISSD_ROW_OPEN_SYSTEM);

    const int quits = quit_requests;
    issd_menu_focus_row(ISSD_ROW_QUIT);
    issd_menu_confirm();
    assert(quit_requests == quits + 1);

    /* Volume steps by ten, stays within 0..100 and is saved at once. */
    issd_menu_focus_row(ISSD_ROW_VOLUME);
    g_issd_config.master_volume = 90;
    issd_menu_navigate_right();
    assert(g_issd_config.master_volume == 100 && load_saved().master_volume == 100);
    issd_menu_navigate_right();
    assert(g_issd_config.master_volume == 100);
    g_issd_config.master_volume = 5;
    issd_menu_navigate_left();
    assert(g_issd_config.master_volume == 0 && load_saved().master_volume == 0);
    issd_menu_navigate_left();
    assert(g_issd_config.master_volume == 0);
}

static void test_list_clicks(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_config_set_default_path("pages-test.ini");
    issd_menu_init();
    issd_menu_open();
    uint32_t *canvas = malloc(400 * 224 * sizeof *canvas);
    assert(canvas);
    issd_menu_render(canvas, 400, 224);
    /* 400x224: box_y is 2, rows start 18 below it and are 12 tall. */
    const int row0 = 2 + 18;
    const int box_x = (400 - 384) / 2;

    /* Left quarter of the Volume row lowers it, so touch can do both ways. */
    g_issd_config.master_volume = 50;
    assert(issd_menu_handle_click(box_x + 20, row0 + 6 * 12 + 4, 400, 224));
    assert(issd_menu_current_row() == ISSD_ROW_VOLUME && g_issd_config.master_volume == 40);
    assert(issd_menu_handle_click(box_x + 384 - 10, row0 + 6 * 12 + 4, 400, 224));
    assert(g_issd_config.master_volume == 50);
    assert(issd_menu_handle_click(box_x + 200, row0 + 6 * 12 + 4, 400, 224));
    assert(g_issd_config.master_volume == 60);

    /* A link opens its page on a tap anywhere along it. */
    assert(issd_menu_handle_click(box_x + 150, row0 + 7 * 12 + 4, 400, 224));
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_DISPLAY);
    issd_menu_render(canvas, 400, 224);

    /* A heading is not a button: tapping it changes nothing. */
    const int before = g_overlay_menu.current_item;
    assert(issd_menu_handle_click(box_x + 150, row0 + 0 * 12 + 4, 400, 224));
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_DISPLAY && g_overlay_menu.current_item == before);

    /* Tapping a toggle flips it; the footer strip goes back one level. */
    assert(!g_issd_config.show_fps);
    assert(issd_menu_handle_click(box_x + 150, row0 + 8 * 12 + 4, 400, 224));
    assert(issd_menu_current_row() == ISSD_ROW_SHOW_FPS && g_issd_config.show_fps);
    assert(issd_menu_handle_click(box_x + 150, 2 + 220 - 6, 400, 224));
    assert(g_overlay_menu.page == ISSD_MENU_PAGE_MAIN && issd_menu_current_row() == ISSD_ROW_OPEN_DISPLAY);
    /* And on the top level the same strip closes the menu. */
    assert(issd_menu_handle_click(box_x + 150, 2 + 220 - 6, 400, 224));
    assert(!issd_menu_is_open());
    free(canvas);
}

static void test_every_page_renders(void) {
    static const IssdMenuRow focus[] = {
        ISSD_ROW_RESUME, ISSD_ROW_OPEN_DISPLAY, ISSD_ROW_OPEN_SYSTEM
    };
    issd_config_init_defaults(&g_issd_config);
    issd_menu_init();
    issd_menu_open();
    uint32_t *native = malloc(400 * 224 * sizeof *native);
    uint32_t *display = malloc(1920 * 1080 * sizeof *display);
    assert(native && display);
    for (unsigned f = 0; f < sizeof focus / sizeof focus[0]; f++) {
        issd_menu_focus_row(focus[f]);
        if (f > 0) issd_menu_confirm(); /* open the area the row names */
        static const int sizes[][2] = { {256, 224}, {400, 224}, {400, 120}, {400, 60} };
        for (unsigned z = 0; z < sizeof sizes / sizeof sizes[0]; z++) {
            memset(native, 0, 400 * 224 * sizeof *native);
            issd_menu_render(native, sizes[z][0], sizes[z][1]);
            int lit = 0;
            for (int i = 0; i < sizes[z][0] * sizes[z][1]; i++) lit += native[i] != 0;
            assert(lit > 100);
        }
        issd_menu_render_display(display, 1920, 1080);
        int ink = 0;
        for (int i = 0; i < 1920 * 1080; i++) ink += display[i] == 0xFF00FF66 || display[i] == 0xFF66CCFF;
        assert(ink > 0); /* a highlighted row (or a heading) was drawn */
    }
    /* The top level fits a standard display without scrolling. */
    issd_menu_cancel();
    issd_menu_render(native, 400, 224);
    assert(g_overlay_menu.scroll == 0);
    free(native); free(display);
}

static void test_fps_counter(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_menu_init();
    int x, y, w, h, scale;
    char lines[2][40];

    /* Off means off: nothing to draw, no texture for a host to keep. */
    assert(!issd_fps_overlay_visible());
    assert(!issd_fps_overlay_layout(1920, 1080, &x, &y, &w, &h, &scale));

    g_issd_config.show_fps = true;
    issd_fps_reset();
    issd_fps_text(lines);
    assert(strcmp(lines[0], "FPS --") == 0); /* nothing measured yet */

    /* 60 presented frames a second and a game frame each: 60 / 60 / 16.7 ms.
     * Ticks are in a 1 MHz clock here, so a frame is 16667 ticks. */
    const unsigned rev0 = issd_fps_revision();
    uint64_t now = 1000000;
    for (int frame = 0; frame < 70; frame++) {
        issd_fps_sim();
        issd_fps_present(now, 1000000);
        now += 16667;
    }
    assert(issd_fps_revision() != rev0);
    issd_fps_text(lines);
    assert(strstr(lines[0], "60 FPS  GAME 60"));
    assert(strstr(lines[1], "16.7 ms  MAX 16.7"));

    /* The readout is only republished about twice a second, so a host can
     * keep its texture between updates instead of uploading every frame. */
    const unsigned rev1 = issd_fps_revision();
    issd_fps_sim();
    issd_fps_present(now, 1000000); now += 16667;
    assert(issd_fps_revision() == rev1);

    /* A hitch shows up as the worst frame: one 100 ms stall in a half second. */
    issd_fps_reset();
    now = 5000000;
    for (int frame = 0; frame < 40; frame++) {
        issd_fps_sim();
        issd_fps_present(now, 1000000);
        now += frame == 20 ? 100000 : 16667;
    }
    issd_fps_text(lines);
    assert(strstr(lines[1], "MAX 100.0"));

    /* While the menu pauses the game, the game rate reads PAUSED rather than
     * a misleading 0; the display rate keeps going. */
    issd_fps_reset();
    now = 9000000;
    for (int frame = 0; frame < 70; frame++) { issd_fps_present(now, 1000000); now += 16667; }
    issd_fps_text(lines);
    assert(strstr(lines[0], "60 FPS  GAME PAUSED"));

    /* A faster display than the game: 144 presented, 60 game frames. */
    issd_fps_reset();
    now = 20000000;
    for (int frame = 0; frame < 160; frame++) {
        if (frame % 144 < 60) issd_fps_sim();
        issd_fps_present(now, 1000000);
        now += 6944;
    }
    issd_fps_text(lines);
    assert(strstr(lines[0], "144 FPS"));

    /* Layout: fixed size, inside the safe area, scaled with the output. */
    assert(issd_fps_overlay_layout(1920, 1080, &x, &y, &w, &h, &scale));
    assert(scale == 2 && x > 0 && y > 0 && x + w < 1920 && y + h < 1080);
    assert(w == (20 * 8 + 8) * scale && h == (2 * 9 + 6) * scale);
    int x720, y720, w720, h720, s720;
    assert(issd_fps_overlay_layout(1280, 720, &x720, &y720, &w720, &h720, &s720));
    assert(s720 == 1);
    int x4k, y4k, w4k, h4k, s4k;
    assert(issd_fps_overlay_layout(3840, 2160, &x4k, &y4k, &w4k, &h4k, &s4k));
    assert(s4k == 5 && w4k > w);
    g_issd_config.overlay_scale = 3;
    assert(issd_fps_overlay_layout(1920, 1080, &x, &y, &w, &h, &scale) && scale == 3);
    g_issd_config.overlay_scale = 0;

    /* A display cutout or system bar pushes it inward (Android, handheld
     * overscan), and a hopelessly small area still yields a valid box. */
    issd_menu_set_safe_insets(120, 60, 0, 0);
    assert(issd_fps_overlay_layout(1920, 1080, &x, &y, &w, &h, &scale));
    assert(x >= 120 && y >= 60);
    issd_menu_set_safe_insets(INT_MAX, INT_MAX, INT_MAX, INT_MAX);
    assert(issd_fps_overlay_layout(1920, 1080, &x, &y, &w, &h, &scale));
    assert(w > 0 && h > 0 && x >= 0 && y >= 0 && x + w <= 1920 && y + h <= 1080);
    issd_menu_set_safe_insets(0, 0, 0, 0);
    assert(!issd_fps_overlay_layout(0, 0, &x, &y, &w, &h, &scale));
    assert(issd_fps_overlay_layout(160, 90, &x, &y, &w, &h, &scale));
    assert(scale == 1 && x + w <= 160 && y + h <= 90);

    /* Painting: a translucent panel with coloured digits, nothing outside it. */
    issd_fps_reset();
    now = 40000000;
    for (int frame = 0; frame < 70; frame++) {
        issd_fps_sim(); issd_fps_present(now, 1000000); now += 16667;
    }
    assert(issd_fps_overlay_layout(1920, 1080, &x, &y, &w, &h, &scale));
    uint32_t *pixels = malloc((size_t)(w + 8) * (h + 8) * sizeof *pixels);
    assert(pixels);
    for (int i = 0; i < (w + 8) * (h + 8); i++) pixels[i] = 0xDEADBEEF;
    issd_fps_overlay_render(pixels, w, h, scale);
    int backing = 0, green = 0, white = 0;
    for (int i = 0; i < w * h; i++) {
        backing += pixels[i] == 0xB0000000;
        green += pixels[i] == 0xFF66FF99;
        white += pixels[i] == 0xFFE0E0E0;
    }
    assert(backing > w * h / 2 && green > 20 && white > 20 && backing + green + white == w * h);
    assert(pixels[w * h] == 0xDEADBEEF); /* stayed inside w*h */

    /* A slipping game rate changes the colour, and a long frame warns too. */
    issd_fps_reset();
    now = 60000000;
    for (int frame = 0; frame < 40; frame++) {
        if (frame % 2 == 0) issd_fps_sim();
        issd_fps_present(now, 1000000); now += 16667;
    }
    issd_fps_overlay_render(pixels, w, h, scale);
    int amber = 0, red = 0;
    for (int i = 0; i < w * h; i++) { amber += pixels[i] == 0xFFFFAA00; red += pixels[i] == 0xFFFF5555; }
    assert(red > 20 && amber == 0); /* 30 game fps is a stumble */

    /* Garbage in, nothing out: no crash, nothing written. */
    issd_fps_overlay_render(NULL, w, h, scale);
    issd_fps_overlay_render(pixels, 0, h, scale);
    issd_fps_overlay_render(pixels, w, h, 0);
    issd_fps_present(1, 0);
    free(pixels);
}

int main(void) {
    issd_config_init_defaults(&g_issd_config);
    issd_match_init(g_ram, &g_issd_config, NULL, NULL);
    issd_menu_init();
    issd_menu_set_input_reset_callback(reset_input);
    test_top_level_order_and_back();
    test_display_page();
    test_show_fps_setting();
    test_system_page_and_top_level_actions();
    test_list_clicks();
    test_every_page_renders();
    test_fps_counter();
    return 0;
}
