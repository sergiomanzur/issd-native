#include "issd_config.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#ifdef ISSD_PS5
#include "issd_ps5.h"
#endif

IssdConfig g_issd_config;
static char s_default_config_path[1024] = "issd_native.cfg";

void issd_config_player_preset(IssdConfig *cfg, int player, int schema) {
    if (!cfg || player < 0 || player >= ISSD_PROFILE_PLAYERS || schema < 0 || schema > 2) return;
    IssdPlayerProfile *p = &cfg->player_profiles[player];
    p->schema = schema;
    memset(p->bindings, 0, sizeof(p->bindings));
#define B(source, bit) (p->bindings[bit] |= UINT64_C(1) << (source))
    B(0, 0); B(3, 9); B(4, 2); B(6, 3);
    B(11, 4); B(32, 4); B(12, 5); B(33, 5);
    B(13, 6); B(34, 6); B(14, 7); B(35, 7);
    B(9, 10); B(36, 11); B(37, 1);
    B(1, schema == 2 ? 1 : 8); B(2, schema == 2 ? 8 : 1);
    B(10, schema == 0 ? 11 : 1);
#undef B
}

void issd_config_set_default_path(const char *filepath) {
    if (!filepath || !filepath[0]) return;
    snprintf(s_default_config_path, sizeof(s_default_config_path), "%s", filepath);
}

const char *issd_config_get_default_path(void) {
    return s_default_config_path;
}

void issd_config_visual_preset(IssdConfig *cfg, int preset) {
    if (!cfg || preset < ISSD_VISUAL_ORIGINAL || preset > ISSD_VISUAL_ENHANCED) return;
    bool enhanced = preset == ISSD_VISUAL_ENHANCED;
    cfg->aspect_ratio = enhanced ? ISSD_ASPECT_16_9 : ISSD_ASPECT_4_3;
    cfg->true_widescreen = true;
    cfg->widescreen_menus = true;
    cfg->scaling_filter = preset == ISSD_VISUAL_ORIGINAL ? ISSD_FILTER_NEAREST : ISSD_FILTER_SHARP;
    cfg->internal_res = ISSD_RES_1X;
    cfg->integer_scaling = false;
    cfg->scanlines = false;
    cfg->ball_outline = cfg->color_boost = false;
    cfg->crt_strength = 100;
    cfg->ball_shadow = cfg->player_markers = cfg->player_names = enhanced;
    cfg->enhanced_running_animation = enhanced;
    cfg->radar_scale = enhanced ? 2 : 1;
    cfg->hud_scale = 1;
    cfg->radar_position = enhanced ? 2 : 0;
    cfg->radar_opacity = 75;
}

int issd_config_visual_preset_id(const IssdConfig *cfg) {
    if (!cfg) return ISSD_VISUAL_CUSTOM;
    for (int p = ISSD_VISUAL_ORIGINAL; p <= ISSD_VISUAL_ENHANCED; ++p) {
        IssdConfig expected = *cfg;
        issd_config_visual_preset(&expected, p);
        if (cfg->aspect_ratio == expected.aspect_ratio &&
            cfg->true_widescreen == expected.true_widescreen &&
            cfg->widescreen_menus == expected.widescreen_menus &&
            cfg->scaling_filter == expected.scaling_filter &&
            cfg->internal_res == expected.internal_res &&
            cfg->integer_scaling == expected.integer_scaling &&
            cfg->scanlines == expected.scanlines &&
            cfg->color_boost == expected.color_boost && cfg->crt_strength == expected.crt_strength &&
            cfg->ball_shadow == expected.ball_shadow &&
            cfg->player_markers == expected.player_markers && cfg->player_names == expected.player_names &&
            cfg->enhanced_running_animation == expected.enhanced_running_animation &&
            cfg->radar_scale == expected.radar_scale && cfg->hud_scale == expected.hud_scale &&
            cfg->radar_position == expected.radar_position && cfg->radar_opacity == expected.radar_opacity)
            return p;
    }
    return ISSD_VISUAL_CUSTOM;
}

/* Steam Deck's panel is 1280x800, so the 16:10 preset is its exact native
 * aspect. Steam exports SteamDeck=1 to launched titles; SteamOS alone is
 * not enough because a desktop SteamOS install can be any resolution.
 * This only ever seeds first-run defaults - an existing config file is
 * loaded afterwards and wins. */
bool issd_config_is_steam_deck(void) {
#ifdef _WIN32
    return false;
#else
    const char *deck = getenv("SteamDeck");
    return deck && deck[0] == '1';
#endif
}

void issd_config_init_defaults(IssdConfig *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));

    cfg->window_width = 1280;
    cfg->window_height = 720;
    cfg->fullscreen = false;
    cfg->vsync = true;
    cfg->show_fps = false;
    cfg->target_fps = 60;
    cfg->integer_scaling = false;
    cfg->scanlines = false;
    cfg->aspect_ratio = ISSD_ASPECT_4_3;
    cfg->internal_res = ISSD_RES_4X;
    cfg->scaling_filter = ISSD_FILTER_LINEAR;
    cfg->true_widescreen = true;
    cfg->widescreen_menus = true;
    cfg->enhanced_running_animation = false;
    cfg->crt_strength = 100;
    cfg->radar_scale = 1;
    cfg->hud_scale = 1;
    cfg->radar_position = 0;
    cfg->radar_opacity = 75;

    cfg->audio_freq = 48000;
    cfg->master_volume = 100;
    cfg->music_volume = 100;
    cfg->sfx_volume = 100;

    cfg->engine_mode = ISSD_MODE_ENHANCED;
    cfg->skip_intro = false;
    cfg->fast_menus = false;
    cfg->debug_unhooked_code = false;
    cfg->gameplay_goalkeeper_ai = false;
    cfg->gameplay_player_ai = false;
    cfg->gameplay_bug_fixes = false;
    cfg->gameplay_short_goal_kicks = false;
    cfg->gameplay_final_attack = false;
    cfg->team_strength = true;
    cfg->match_minutes = 0;
    cfg->match_preset = ISSD_MATCH_ORIGINAL;
    cfg->match_custom = (IssdMatchRules){1, 2, 0, 0, 0, 1};
    cfg->active_mod_packs[0] = 0;
    cfg->hd_texture_packs[0] = 0;
    snprintf(cfg->mods_dir, sizeof(cfg->mods_dir), "%s", "mods");

#ifdef ISSD_PS5
    /* The PKG bundles the cartridge at /app0/assets/rom and the mod packs at
     * /app0/assets/mods. The live settings file is under /download0. */
    cfg->window_width = 1920;
    cfg->window_height = 1080;
    cfg->fullscreen = true;
    cfg->aspect_ratio = ISSD_ASPECT_16_9;
    cfg->true_widescreen = true;
    cfg->widescreen_menus = true;
    snprintf(cfg->rom_path, sizeof(cfg->rom_path), "%s", issd_ps5_rom_path());
    snprintf(cfg->mods_dir, sizeof(cfg->mods_dir), "%s", issd_ps5_mods_dir());
#endif

    if (issd_config_is_steam_deck()) {
        cfg->aspect_ratio = ISSD_ASPECT_16_10;   /* 1280x800 native */
        cfg->true_widescreen = true;
        cfg->fullscreen = true;
        cfg->window_width = 1280;
        cfg->window_height = 800;
    }

    cfg->key_p1_up = 26;
    cfg->key_p1_down = 22;
    cfg->key_p1_left = 4;
    cfg->key_p1_right = 7;
    cfg->key_p1_a = 27;
    cfg->key_p1_b = 29;
    cfg->key_p1_x = 25;
    cfg->key_p1_y = 6;
    cfg->key_p1_l = 20;
    cfg->key_p1_r = 8;
    cfg->key_p1_start = 40;
    cfg->key_p1_select = 44;
    /* P2 on the right-hand side: arrows to move, then ,./ and M N H P for the
     * buttons - none of them a key the host reserves (F1-F11, Tab, 1-8, Esc). */
    cfg->keyboard_players = 1;
    cfg->key_p2_up = 82;
    cfg->key_p2_down = 81;
    cfg->key_p2_left = 80;
    cfg->key_p2_right = 79;
    cfg->key_p2_a = 56;      /* / */
    cfg->key_p2_b = 55;      /* . */
    cfg->key_p2_x = 16;      /* M */
    cfg->key_p2_y = 54;      /* , */
    cfg->key_p2_l = 17;      /* N */
    cfg->key_p2_r = 11;      /* H */
    cfg->key_p2_start = 19;  /* P */
    cfg->key_p2_select = 229; /* Right Shift */
    for (int i = 0; i < ISSD_PROFILE_PLAYERS; i++) {
        cfg->player_profiles[i].stick_deadzone = 12000;
        cfg->player_profiles[i].trigger_deadzone = 12000;
        issd_config_player_preset(cfg, i, 0);
    }
    for (int i = 0; i < ISSD_TOUCH_CONTROLS; i++) {
        cfg->touch_x[i] = cfg->touch_y[i] = -1;
        cfg->touch_size[i] = 100;
    }
}

static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) *--end = '\0';
    return s;
}

static void copy_config_string(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size == 0) return;
    dst[0] = '\0';
    if (!src) return;

    char temp[1024];
    snprintf(temp, sizeof(temp), "%s", src);
    char *value = trim(temp);
    size_t len = strlen(value);
    while (len && (value[len - 1] == ',' || isspace((unsigned char)value[len - 1]))) {
        value[--len] = '\0';
    }
    bool quoted = len >= 2 && value[0] == '"' && value[len - 1] == '"';
    if (quoted) {
        value[len - 1] = '\0';
        value++;
    }

    size_t out = 0;
    for (size_t i = 0; value[i] && out + 1 < dst_size; i++) {
        if (quoted && value[i] == '\\' && value[i + 1]) {
            i++;
            if (value[i] == 'n') dst[out++] = '\n';
            else if (value[i] == 't') dst[out++] = '\t';
            else dst[out++] = value[i];
        } else {
            dst[out++] = value[i];
        }
    }
    dst[out] = '\0';
}

static bool parse_config_line(char *line, char *key, size_t key_size, char **value_out) {
    char *s = trim(line);
    if (!*s || *s == '#' || *s == ';' || *s == '{' || *s == '}') return false;

    char *sep = strchr(s, '=');
    if (!sep) sep = strchr(s, ':');
    if (!sep) return false;

    *sep = '\0';
    char *raw_key = trim(s);
    char *raw_value = trim(sep + 1);
    size_t key_len = strlen(raw_key);
    if (key_len >= 2 && raw_key[0] == '"' && raw_key[key_len - 1] == '"') {
        raw_key[key_len - 1] = '\0';
        raw_key++;
    }

    snprintf(key, key_size, "%s", raw_key);
    *value_out = raw_value;
    return key[0] != '\0';
}

static bool number_end(const char *end) {
    while (isspace((unsigned char)*end)) end++;
    if (*end == ',') end++;
    while (isspace((unsigned char)*end)) end++;
    return *end == '\0';
}

static bool parse_int(const char *value, int *out) {
    char *end;
    errno = 0;
    long long n = strtoll(value, &end, 10);
    if (end == value || !number_end(end)) return false;
    /* strtoll saturates on overflow; narrowing happens only after clamping. */
    *out = n < INT_MIN ? INT_MIN : n > INT_MAX ? INT_MAX : (int)n;
    return true;
}

static bool parse_mask(const char *value, uint64_t *out) {
    while (isspace((unsigned char)*value)) value++;
    if (*value == '-') return false;
    char *end;
    errno = 0;
    unsigned long long n = strtoull(value, &end, 10);
    if (end == value || errno == ERANGE || !number_end(end)) return false;
    *out = (uint64_t)n & ISSD_INPUT_SOURCE_MASK;
    return true;
}

static int clamp(int n, int low, int high) { return n < low ? low : n > high ? high : n; }

static void apply_config_value(IssdConfig *cfg, const char *key, const char *value,
                               uint16_t seen[ISSD_PROFILE_PLAYERS]) {
    int ival = 0;
    bool valid_int = parse_int(value, &ival);
    if (!strcmp(key, "match_minutes")) {
        if (valid_int && (ival==0||ival==1||ival==2||ival==3||ival==5||ival==7||ival==10||ival==15||ival==20))
            cfg->match_minutes=ival;
        return;
    }
    if (!strcmp(key,"gameplay_short_goal_kicks")) { if(valid_int)cfg->gameplay_short_goal_kicks=ival!=0; return; }
    if (!strcmp(key,"gameplay_final_attack")) { if(valid_int)cfg->gameplay_final_attack=ival!=0; return; }
    if (!strcmp(key,"team_strength")) { if(valid_int)cfg->team_strength=ival!=0; return; }
    char field[64];
    const char *rule_keys[] = {"match_preset", "match_duration", "match_difficulty",
        "match_offside", "match_fouls", "match_cards", "match_extra_time"};
    int *rule_values[] = {&cfg->match_preset, &cfg->match_custom.duration,
        &cfg->match_custom.difficulty, &cfg->match_custom.offside,
        &cfg->match_custom.fouls, &cfg->match_custom.cards, &cfg->match_custom.extra_time};
    const int rule_max[] = {3, 2, 4, 1, 1, 1, 1};
    for (unsigned i = 0; i < sizeof(rule_max)/sizeof(rule_max[0]); ++i) {
        if (!strcmp(key, rule_keys[i])) {
            if (valid_int) *rule_values[i] = clamp(ival, 0, rule_max[i]);
            return;
        }
    }
    for (int p = 0; p < ISSD_PROFILE_PLAYERS; p++) {
        IssdPlayerProfile *profile = &cfg->player_profiles[p];
        snprintf(field, sizeof(field), "player_%d_schema", p + 1);
        if (!strcmp(key, field)) { if (valid_int) profile->schema = clamp(ival, 0, 3); return; }
        snprintf(field, sizeof(field), "player_%d_stick_deadzone", p + 1);
        if (!strcmp(key, field)) { if (valid_int) profile->stick_deadzone = clamp(ival, 0, 30000); return; }
        snprintf(field, sizeof(field), "player_%d_trigger_deadzone", p + 1);
        if (!strcmp(key, field)) { if (valid_int) profile->trigger_deadzone = clamp(ival, 0, 30000); return; }
        for (int b = 0; b < ISSD_PROFILE_BINDINGS; b++) {
            snprintf(field, sizeof(field), "player_%d_bind_%d", p + 1, b);
            if (!strcmp(key, field)) {
                if (parse_mask(value, &profile->bindings[b])) seen[p] |= 1u << b;
                return;
            }
        }
    }
    for (int i = 0; i < ISSD_TOUCH_CONTROLS; i++) {
        snprintf(field, sizeof(field), "touch_%d_x", i);
        if (!strcmp(key, field)) { if (valid_int) cfg->touch_x[i] = clamp(ival, -1, 1000); return; }
        snprintf(field, sizeof(field), "touch_%d_y", i);
        if (!strcmp(key, field)) { if (valid_int) cfg->touch_y[i] = clamp(ival, -1, 1000); return; }
        snprintf(field, sizeof(field), "touch_%d_size", i);
        if (!strcmp(key, field)) { if (valid_int) cfg->touch_size[i] = clamp(ival, 50, 200); return; }
    }
    /* Presentation values reject malformed numbers and clamp before narrowing.
     * Missing keys retain defaults, including legacy files with no UI settings. */
    if (!strcmp(key, "output_resolution")) { if (valid_int) cfg->output_resolution = clamp(ival, 0, 4); return; }
    if (!strcmp(key, "overlay_scale")) { if (valid_int) cfg->overlay_scale = clamp(ival, 0, 4); return; }
    if (!strcmp(key, "radar_scale")) { if (valid_int) cfg->radar_scale = clamp(ival, 1, 3); return; }
    if (!strcmp(key, "hud_scale")) { if (valid_int) cfg->hud_scale = clamp(ival, 1, 3); return; }
    if (!strcmp(key, "radar_position")) { if (valid_int) cfg->radar_position = clamp(ival, 0, 4); return; }
    if (!strcmp(key, "radar_opacity")) { if (valid_int) cfg->radar_opacity = clamp(ival, 25, 100); return; }
    if (!strcmp(key, "ball_outline")) { cfg->ball_outline = false; return; }
    if (!strcmp(key, "color_boost")) { if (valid_int) cfg->color_boost = ival != 0; return; }
    if (!strcmp(key, "crt_strength")) { if (valid_int) cfg->crt_strength = ((clamp(ival, 0, 100) + 12) / 25) * 25; return; }
    if (!strcmp(key, "ball_shadow")) { if (valid_int) cfg->ball_shadow = ival != 0; return; }
    if (!strcmp(key, "player_markers")) { if (valid_int) cfg->player_markers = ival != 0; return; }
    if (!strcmp(key, "player_names")) { if (valid_int) cfg->player_names = ival != 0; return; }
    if (!strcmp(key, "widescreen_menus")) { if (valid_int) cfg->widescreen_menus = ival != 0; return; }
    if (!strcmp(key, "enhanced_running_animation")) { if (valid_int) cfg->enhanced_running_animation = clamp(ival, 0, 1) != 0; return; }
    if (!strcmp(key, "scaling_filter")) { if (valid_int) cfg->scaling_filter = (IssdScalingFilter)clamp(ival, 0, 3); return; }
    if (!strcmp(key, "internal_res")) { if (valid_int) cfg->internal_res = (IssdInternalResolution)clamp(ival, 0, 5); return; }
    if (!strcmp(key, "aspect_ratio")) { if (valid_int) cfg->aspect_ratio = (IssdAspectRatio)clamp(ival, 0, ISSD_ASPECT_COUNT - 1); return; }
    if (!strcmp(key, "camera_mode")) {
        cfg->camera_mode = valid_int && ival >= ISSD_CAMERA_CLASSIC && ival <= ISSD_CAMERA_TACTICAL_WIDE ?
            (IssdCameraMode)ival : ISSD_CAMERA_CLASSIC;
        return;
    }

    if (strcmp(key, "rom_path") == 0) copy_config_string(cfg->rom_path, sizeof(cfg->rom_path), value);
    else if (strcmp(key, "mods_dir") == 0) copy_config_string(cfg->mods_dir, sizeof(cfg->mods_dir), value);
    else if (strcmp(key, "window_width") == 0) cfg->window_width = ival;
    else if (strcmp(key, "window_height") == 0) cfg->window_height = ival;
    else if (strcmp(key, "fullscreen") == 0) cfg->fullscreen = (ival != 0);
    else if (strcmp(key, "vsync") == 0) cfg->vsync = (ival != 0);
    else if (strcmp(key, "show_fps") == 0) cfg->show_fps = (ival != 0);
    else if (strcmp(key, "target_fps") == 0) cfg->target_fps = ival;
    else if (strcmp(key, "integer_scaling") == 0) cfg->integer_scaling = (ival != 0);
    else if (strcmp(key, "scanlines") == 0) cfg->scanlines = (ival != 0);
    else if (strcmp(key, "true_widescreen") == 0) cfg->true_widescreen = (ival != 0);
    else if (strcmp(key, "audio_freq") == 0) cfg->audio_freq = ival;
    else if (strcmp(key, "master_volume") == 0) cfg->master_volume = ival;
    else if (strcmp(key, "music_volume") == 0) cfg->music_volume = ival;
    else if (strcmp(key, "sfx_volume") == 0) cfg->sfx_volume = ival;
    else if (strcmp(key, "engine_mode") == 0) cfg->engine_mode = (IssdEngineMode)ival;
    else if (strcmp(key, "skip_intro") == 0) cfg->skip_intro = (ival != 0);
    else if (strcmp(key, "fast_menus") == 0) cfg->fast_menus = (ival != 0);
    else if (strcmp(key, "debug_unhooked_code") == 0) cfg->debug_unhooked_code = (ival != 0);
    else if (strcmp(key, "gameplay_goalkeeper_ai") == 0) cfg->gameplay_goalkeeper_ai = (ival != 0);
    else if (strcmp(key, "gameplay_bug_fixes") == 0) cfg->gameplay_bug_fixes = (ival != 0);
    else if (strcmp(key, "gameplay_player_ai") == 0) cfg->gameplay_player_ai = (ival != 0);
    else if (strcmp(key, "active_mod_packs") == 0) { strncpy(cfg->active_mod_packs, value, sizeof(cfg->active_mod_packs)-1); cfg->active_mod_packs[sizeof(cfg->active_mod_packs)-1]=0; }
    else if (strcmp(key, "hd_texture_packs") == 0) { strncpy(cfg->hd_texture_packs, value, sizeof(cfg->hd_texture_packs)-1); cfg->hd_texture_packs[sizeof(cfg->hd_texture_packs)-1]=0; }
    /* Written by builds that only supported one pack of each kind. */
    else if (strcmp(key, "active_mod_pack") == 0) { strncpy(cfg->active_mod_packs, value, sizeof(cfg->active_mod_packs)-1); cfg->active_mod_packs[sizeof(cfg->active_mod_packs)-1]=0; }
    else if (strcmp(key, "hd_texture_pack") == 0) { strncpy(cfg->hd_texture_packs, value, sizeof(cfg->hd_texture_packs)-1); cfg->hd_texture_packs[sizeof(cfg->hd_texture_packs)-1]=0; }
    else if (strcmp(key, "key_p1_up") == 0) cfg->key_p1_up = ival;
    else if (strcmp(key, "key_p1_down") == 0) cfg->key_p1_down = ival;
    else if (strcmp(key, "key_p1_left") == 0) cfg->key_p1_left = ival;
    else if (strcmp(key, "key_p1_right") == 0) cfg->key_p1_right = ival;
    else if (strcmp(key, "key_p1_a") == 0) cfg->key_p1_a = ival;
    else if (strcmp(key, "key_p1_b") == 0) cfg->key_p1_b = ival;
    else if (strcmp(key, "key_p1_x") == 0) cfg->key_p1_x = ival;
    else if (strcmp(key, "key_p1_y") == 0) cfg->key_p1_y = ival;
    else if (strcmp(key, "key_p1_l") == 0) cfg->key_p1_l = ival;
    else if (strcmp(key, "key_p1_r") == 0) cfg->key_p1_r = ival;
    else if (strcmp(key, "key_p1_start") == 0) cfg->key_p1_start = ival;
    else if (strcmp(key, "key_p1_select") == 0) cfg->key_p1_select = ival;
    else if (strcmp(key, "keyboard_players") == 0) { if (valid_int) cfg->keyboard_players = ival >= 2 ? 2 : 1; }
    else if (strcmp(key, "key_p2_up") == 0) { if (valid_int) cfg->key_p2_up = ival; }
    else if (strcmp(key, "key_p2_down") == 0) { if (valid_int) cfg->key_p2_down = ival; }
    else if (strcmp(key, "key_p2_left") == 0) { if (valid_int) cfg->key_p2_left = ival; }
    else if (strcmp(key, "key_p2_right") == 0) { if (valid_int) cfg->key_p2_right = ival; }
    else if (strcmp(key, "key_p2_a") == 0) { if (valid_int) cfg->key_p2_a = ival; }
    else if (strcmp(key, "key_p2_b") == 0) { if (valid_int) cfg->key_p2_b = ival; }
    else if (strcmp(key, "key_p2_x") == 0) { if (valid_int) cfg->key_p2_x = ival; }
    else if (strcmp(key, "key_p2_y") == 0) { if (valid_int) cfg->key_p2_y = ival; }
    else if (strcmp(key, "key_p2_l") == 0) { if (valid_int) cfg->key_p2_l = ival; }
    else if (strcmp(key, "key_p2_r") == 0) { if (valid_int) cfg->key_p2_r = ival; }
    else if (strcmp(key, "key_p2_start") == 0) { if (valid_int) cfg->key_p2_start = ival; }
    else if (strcmp(key, "key_p2_select") == 0) { if (valid_int) cfg->key_p2_select = ival; }
}

bool issd_config_load(IssdConfig *cfg, const char *filepath) {
    if (!cfg) return false;
    issd_config_init_defaults(cfg);

    const char *path = (filepath && filepath[0]) ? filepath : s_default_config_path;
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("[Config] No configuration file found at '%s', using defaults.\n", path);
        return false;
    }

    char line[1024];
    uint16_t seen[ISSD_PROFILE_PLAYERS] = {0};
    while (fgets(line, sizeof(line), f)) {
        char key[64];
        char *value = NULL;
        if (parse_config_line(line, key, sizeof(key), &value)) {
            apply_config_value(cfg, key, value, seen);
        }
    }

    fclose(f);
    /* Schema-only and unordered files receive preset defaults for missing bindings. */
    for (int p = 0; p < ISSD_PROFILE_PLAYERS; p++) {
        IssdConfig preset;
        int schema = cfg->player_profiles[p].schema;
        issd_config_player_preset(&preset, p, schema == 3 ? 0 : schema);
        for (int b = 0; b < ISSD_PROFILE_BINDINGS; b++)
            if (!(seen[p] & (1u << b))) cfg->player_profiles[p].bindings[b] = preset.player_profiles[p].bindings[b];
    }
    printf("[Config] Loaded configuration from '%s'.\n", path);
    return true;
}

bool issd_config_save(const IssdConfig *cfg, const char *filepath) {
    if (!cfg) return false;
    const char *path = (filepath && filepath[0]) ? filepath : s_default_config_path;
    FILE *f = fopen(path, "w");
    if (!f) return false;

    fprintf(f, "# ISSD Native configuration\n");
    fprintf(f, "# ROM files are not distributed with this project. Select or provide your own valid cartridge dump.\n");
    fprintf(f, "rom_path=%s\n", cfg->rom_path);
    fprintf(f, "mods_dir=%s\n", cfg->mods_dir);
    fprintf(f, "window_width=%d\n", cfg->window_width);
    fprintf(f, "window_height=%d\n", cfg->window_height);
    fprintf(f, "fullscreen=%d\n", cfg->fullscreen ? 1 : 0);
    fprintf(f, "vsync=%d\n", cfg->vsync ? 1 : 0);
    fprintf(f, "show_fps=%d\n", cfg->show_fps ? 1 : 0);
    fprintf(f, "target_fps=%d\n", cfg->target_fps);
    fprintf(f, "integer_scaling=%d\n", cfg->integer_scaling ? 1 : 0);
    fprintf(f, "scanlines=%d\n", cfg->scanlines ? 1 : 0);
    fprintf(f, "aspect_ratio=%d\n", (int)cfg->aspect_ratio);
    fprintf(f, "internal_res=%d\n", (int)cfg->internal_res);
    fprintf(f, "scaling_filter=%d\n", (int)cfg->scaling_filter);
    fprintf(f, "true_widescreen=%d\n", cfg->true_widescreen ? 1 : 0);
    fprintf(f, "widescreen_menus=%d\n", cfg->widescreen_menus ? 1 : 0);
    fprintf(f, "camera_mode=%d\n", (int)cfg->camera_mode);
    fprintf(f, "output_resolution=%d\n", clamp(cfg->output_resolution, 0, 4));
    fprintf(f, "overlay_scale=%d\n", clamp(cfg->overlay_scale, 0, 4));
    fprintf(f, "ball_outline=0\n");
    fprintf(f, "color_boost=%d\n", cfg->color_boost ? 1 : 0);
    fprintf(f, "crt_strength=%d\n", ((clamp(cfg->crt_strength, 0, 100) + 12) / 25) * 25);
    fprintf(f, "ball_shadow=%d\n", cfg->ball_shadow ? 1 : 0);
    fprintf(f, "player_markers=%d\n", cfg->player_markers ? 1 : 0);
    fprintf(f, "player_names=%d\n", cfg->player_names ? 1 : 0);
    fprintf(f, "enhanced_running_animation=%d\n", cfg->enhanced_running_animation ? 1 : 0);
    fprintf(f, "radar_scale=%d\n", clamp(cfg->radar_scale, 1, 3));
    fprintf(f, "hud_scale=%d\n", clamp(cfg->hud_scale, 1, 3));
    fprintf(f, "radar_position=%d\n", clamp(cfg->radar_position, 0, 4));
    fprintf(f, "radar_opacity=%d\n", clamp(cfg->radar_opacity, 25, 100));
    fprintf(f, "audio_freq=%d\n", cfg->audio_freq);
    fprintf(f, "master_volume=%d\n", cfg->master_volume);
    fprintf(f, "music_volume=%d\n", cfg->music_volume);
    fprintf(f, "sfx_volume=%d\n", cfg->sfx_volume);
    fprintf(f, "engine_mode=%d\n", (int)cfg->engine_mode);
    fprintf(f, "skip_intro=%d\n", cfg->skip_intro ? 1 : 0);
    fprintf(f, "fast_menus=%d\n", cfg->fast_menus ? 1 : 0);
    fprintf(f, "debug_unhooked_code=%d\n", cfg->debug_unhooked_code ? 1 : 0);
    fprintf(f, "gameplay_goalkeeper_ai=%d\n", cfg->gameplay_goalkeeper_ai ? 1 : 0);
    fprintf(f, "gameplay_player_ai=%d\n", cfg->gameplay_player_ai ? 1 : 0);
    fprintf(f, "gameplay_bug_fixes=%d\n", cfg->gameplay_bug_fixes ? 1 : 0);
    fprintf(f,"gameplay_short_goal_kicks=%d\ngameplay_final_attack=%d\nteam_strength=%d\nmatch_minutes=%d\n",
            cfg->gameplay_short_goal_kicks,cfg->gameplay_final_attack,cfg->team_strength,cfg->match_minutes);
    fprintf(f, "match_preset=%d\nmatch_duration=%d\nmatch_difficulty=%d\n",
            cfg->match_preset, cfg->match_custom.duration, cfg->match_custom.difficulty);
    fprintf(f, "match_offside=%d\nmatch_fouls=%d\nmatch_cards=%d\nmatch_extra_time=%d\n",
            cfg->match_custom.offside, cfg->match_custom.fouls,
            cfg->match_custom.cards, cfg->match_custom.extra_time);
    fprintf(f, "active_mod_packs=%s\n", cfg->active_mod_packs);
    fprintf(f, "hd_texture_packs=%s\n", cfg->hd_texture_packs);
    fprintf(f, "key_p1_up=%d\n", cfg->key_p1_up);
    fprintf(f, "key_p1_down=%d\n", cfg->key_p1_down);
    fprintf(f, "key_p1_left=%d\n", cfg->key_p1_left);
    fprintf(f, "key_p1_right=%d\n", cfg->key_p1_right);
    fprintf(f, "key_p1_a=%d\n", cfg->key_p1_a);
    fprintf(f, "key_p1_b=%d\n", cfg->key_p1_b);
    fprintf(f, "key_p1_x=%d\n", cfg->key_p1_x);
    fprintf(f, "key_p1_y=%d\n", cfg->key_p1_y);
    fprintf(f, "key_p1_l=%d\n", cfg->key_p1_l);
    fprintf(f, "key_p1_r=%d\n", cfg->key_p1_r);
    fprintf(f, "key_p1_start=%d\n", cfg->key_p1_start);
    fprintf(f, "key_p1_select=%d\n", cfg->key_p1_select);
    fprintf(f, "keyboard_players=%d\n", cfg->keyboard_players >= 2 ? 2 : 1);
    fprintf(f, "key_p2_up=%d\n", cfg->key_p2_up);
    fprintf(f, "key_p2_down=%d\n", cfg->key_p2_down);
    fprintf(f, "key_p2_left=%d\n", cfg->key_p2_left);
    fprintf(f, "key_p2_right=%d\n", cfg->key_p2_right);
    fprintf(f, "key_p2_a=%d\n", cfg->key_p2_a);
    fprintf(f, "key_p2_b=%d\n", cfg->key_p2_b);
    fprintf(f, "key_p2_x=%d\n", cfg->key_p2_x);
    fprintf(f, "key_p2_y=%d\n", cfg->key_p2_y);
    fprintf(f, "key_p2_l=%d\n", cfg->key_p2_l);
    fprintf(f, "key_p2_r=%d\n", cfg->key_p2_r);
    fprintf(f, "key_p2_start=%d\n", cfg->key_p2_start);
    fprintf(f, "key_p2_select=%d\n", cfg->key_p2_select);
    for (int p = 0; p < ISSD_PROFILE_PLAYERS; p++) {
        const IssdPlayerProfile *profile = &cfg->player_profiles[p];
        fprintf(f, "player_%d_schema=%d\n", p + 1, clamp(profile->schema, 0, 3));
        fprintf(f, "player_%d_stick_deadzone=%d\n", p + 1, clamp(profile->stick_deadzone, 0, 30000));
        fprintf(f, "player_%d_trigger_deadzone=%d\n", p + 1, clamp(profile->trigger_deadzone, 0, 30000));
        for (int b = 0; b < ISSD_PROFILE_BINDINGS; b++)
            fprintf(f, "player_%d_bind_%d=%" PRIu64 "\n", p + 1, b, profile->bindings[b] & ISSD_INPUT_SOURCE_MASK);
    }
    for (int i = 0; i < ISSD_TOUCH_CONTROLS; i++) {
        fprintf(f, "touch_%d_x=%d\n", i, clamp(cfg->touch_x[i], -1, 1000));
        fprintf(f, "touch_%d_y=%d\n", i, clamp(cfg->touch_y[i], -1, 1000));
        fprintf(f, "touch_%d_size=%d\n", i, clamp(cfg->touch_size[i], 50, 200));
    }

    fclose(f);
    printf("[Config] Saved configuration to '%s'.\n", path);
    return true;
}
