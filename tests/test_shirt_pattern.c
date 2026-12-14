#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "issd_mod.h"

static uint8_t rom[3 * 1024 * 1024];
#define JERSEY 0x00CE8Au

static unsigned word(unsigned team) {
    return (unsigned)(rom[JERSEY + team * 2u] | (rom[JERSEY + team * 2u + 1u] << 8));
}
static void set(unsigned team, unsigned value) {
    rom[JERSEY + team * 2u] = (uint8_t)value;
    rom[JERSEY + team * 2u + 1u] = (uint8_t)(value >> 8);
}

int main(void) {
    assert(issd_mod_init());
    assert(issd_mod_scan_and_load("tests/fixtures/mods") > 0);
    issd_mod_enable_from_list("Fixture Pack");
    IssdModPack *pack = NULL;
    for (int i = 0; i < issd_mod_get_pack_count(); i++) {
        IssdModPack *candidate = issd_mod_get_pack(i);
        if (strcmp(candidate->name, "Fixture Pack") == 0) pack = candidate;
    }
    assert(pack);

    memset(rom, 0xEE, sizeof rom);
    for (unsigned t = 0; t < 42; t++) set(t, 0xC5D4);
    set(10, 0xD3D4);       /* a design another team can copy */
    set(11, 0x9999);       /* something this cartridge does not hold */
    set(13, 0xC6E4);       /* inside the block range but not a design start */
    set(3, 0xD7D4);        /* untouched by the pack */

    pack->team_count = 7;
    for (int i = 0; i < 7; i++) {
        memset(&pack->teams[i], 0, sizeof pack->teams[i]);
        pack->teams[i].kit_record = -1;
    }
    pack->teams[0].team_id = 5; pack->teams[0].shirt_pattern = ISSD_SHIRT_PATTERN_NONE;
    pack->teams[1].team_id = 6; pack->teams[1].shirt_pattern = ISSD_SHIRT_PATTERN_LIKE_TEAM;
    pack->teams[1].shirt_pattern_team = 10;
    pack->teams[2].team_id = 7; pack->teams[2].shirt_pattern = ISSD_SHIRT_PATTERN_LIKE_TEAM;
    pack->teams[2].shirt_pattern_team = 11;
    pack->teams[3].team_id = 8; pack->teams[3].shirt_pattern = ISSD_SHIRT_PATTERN_STRIPES;
    pack->teams[4].team_id = 9;           /* no pattern asked for */
    pack->teams[5].team_id = 12; pack->teams[5].stripes = true;
    pack->teams[5].shirt_pattern = ISSD_SHIRT_PATTERN_NONE;
    pack->teams[6].team_id = 14; pack->teams[6].shirt_pattern = ISSD_SHIRT_PATTERN_LIKE_TEAM;
    pack->teams[6].shirt_pattern_team = 13;
    issd_mod_result_reset();
    issd_mod_apply_to_rom(rom, sizeof rom);

    assert(word(5) == 0xF014 && "none is the blank design");
    assert(word(6) == 0xD3D4 && "copies another team's design");
    assert(word(7) == 0xC5D4 && "a word that is not a design is never copied");
    assert(word(8) == 0xDED4 && "stripes keeps meaning what it did");
    assert(word(9) == 0xC5D4 && word(3) == 0xD7D4 && "other teams untouched");
    assert(word(12) == 0xF014 && "shirt_pattern beats stripes");
    assert(word(14) == 0xC5D4 && "a word between two designs is never copied");
    assert(word(10) == 0xD3D4 && "the source is not changed");
    assert(issd_mod_last_result()->warnings >= 3);
    puts("shirt pattern passed");
    return 0;
}
