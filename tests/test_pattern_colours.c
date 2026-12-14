#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "issd_mod.h"

/* A cartridge with just the table that matters: 43 addresses at $E7D8, each
 * pointing at a six-word record in bank $89 ($0007, four colours, $0007). */
static uint8_t rom[3 * 1024 * 1024];
#define PTRS   0xE7D8u
#define BANK89 0x48000u
#define C12_TABLE 0x10459u
#define C12_LIST  0x4832Au
#define REC(t) (0x9600u + (unsigned)(t) * 12u)       /* address in the bank */
#define OFF(t) (BANK89 + (REC(t) - 0x8000u))

static unsigned w(unsigned off, unsigned i) {
    return (unsigned)(rom[off + i * 2] | (rom[off + i * 2 + 1] << 8));
}
static void put(unsigned off, unsigned i, unsigned v) {
    rom[off + i * 2] = (uint8_t)v;
    rom[off + i * 2 + 1] = (uint8_t)(v >> 8);
}
static void build(void) {
    memset(rom, 0xEE, sizeof rom);
    for (unsigned t = 0; t < 43; t++) {
        const unsigned team = t < 42 ? t : 41;        /* the table's last word repeats */
        put(PTRS, t, REC(team));
    }
    put(C12_LIST, 0, 0x0015);
    for (unsigned t = 0; t < 84; t++) rom[C12_TABLE + t] = (uint8_t)(2 * (t % 5));
    for (unsigned t = 0; t < 42; t++) {
        put(OFF(t), 0, 0x0007);
        for (unsigned c = 1; c <= 4; c++) put(OFF(t), c, 0x1111u * c);
        put(OFF(t), 5, 0x0007);
    }
}
static void team(IssdModPack *p, int i, unsigned id) {
    memset(&p->teams[i], 0, sizeof p->teams[i]);
    p->teams[i].kit_record = -1;
    p->teams[i].team_id = id;
}

int main(void) {
    assert(issd_mod_init());
    assert(issd_mod_scan_and_load("tests/fixtures/mods") > 0);
    issd_mod_enable_from_list("Fixture Pack");
    IssdModPack *pack = NULL;
    for (int i = 0; i < issd_mod_get_pack_count(); i++) {
        IssdModPack *c = issd_mod_get_pack(i);
        if (strcmp(c->name, "Fixture Pack") == 0) pack = c;
    }
    assert(pack);

    build();
    pack->team_count = 3;
    team(pack, 0, 5);
    pack->teams[0].pattern_colour_rgb[3] = 0x80FF0000u;          /* 15 -> red   */
    team(pack, 1, 6);
    pack->teams[1].pattern_colour_rgb[1] = 0x8000FF00u;          /* 13 -> green */
    pack->teams[1].pattern_colour_rgb[2] = 0x800000FFu;          /* 14 -> blue  */
    team(pack, 2, 7);                                            /* nothing asked */
    issd_mod_result_reset();
    issd_mod_apply_to_rom(rom, sizeof rom);

    assert(w(OFF(5), 4) == 0x001F && "colour 15 is word 4, written as BGR555 red");
    assert(w(OFF(5), 2) == 0x2222 && w(OFF(5), 3) == 0x3333 && "others kept");
    assert(w(OFF(5), 1) == 0x1111 && "colour 12 is never written");
    assert(w(OFF(5), 0) == 0x0007 && w(OFF(5), 5) == 0x0007 && "marks kept");
    assert(w(OFF(6), 2) == 0x03E0 && w(OFF(6), 3) == 0x7C00 && "13 green, 14 blue");
    assert(w(OFF(6), 4) == 0x4444 && "15 kept");
    assert(w(OFF(7), 2) == 0x2222 && w(OFF(4), 4) == 0x4444 && "other teams untouched");
    assert(issd_mod_last_result()->warnings == 0);

    /* Colour 12: the team's two index bytes go to zero and its record's first
     * colour is set; nothing else moves. */
    build();
    pack->team_count = 2;
    team(pack, 0, 9);
    pack->teams[0].pattern_colour_rgb[0] = 0x800000FFu;          /* 12 -> blue */
    team(pack, 1, 10);                                           /* nothing asked */
    issd_mod_result_reset();
    issd_mod_apply_to_rom(rom, sizeof rom);
    assert(w(OFF(9), 1) == 0x7C00 && "colour 12 is word 1");
    assert(w(OFF(9), 2) == 0x2222 && w(OFF(9), 4) == 0x4444 && "13 and 15 kept");
    assert(rom[C12_TABLE + 18] == 0 && rom[C12_TABLE + 19] == 0 && "both strips");
    assert(rom[C12_TABLE + 20] == (uint8_t)(2 * (20 % 5)) && "next team's bytes kept");
    assert(w(OFF(10), 1) == 0x1111 && "other team untouched");

    /* A table that does not read as measured stops colour 12 only. */
    build();
    rom[C12_TABLE + 3] = 0x30;
    pack->team_count = 1;
    team(pack, 0, 9);
    pack->teams[0].pattern_colour_rgb[0] = 0x800000FFu;
    issd_mod_result_reset();
    issd_mod_apply_to_rom(rom, sizeof rom);
    assert(w(OFF(9), 1) == 0x1111 && rom[C12_TABLE + 18] == 0x00 + 2 * (18 % 5) &&
           "unrecognised index table: nothing written");
    assert(issd_mod_last_result()->warnings >= 1);

    /* The last team's record has no closing mark on the retail image. */
    build();
    put(OFF(41), 5, 0x001F);
    pack->team_count = 1;
    team(pack, 0, 41);
    pack->teams[0].pattern_colour_rgb[3] = 0x80FF0000u;
    issd_mod_result_reset();
    memset(issd_mod_result_mutable(), 0, sizeof(IssdModResult));
    issd_mod_apply_to_rom(rom, sizeof rom);
    assert(w(OFF(41), 4) == 0x001F && "the last record still takes colours");
    /* (a bonus team draws an unrelated "cannot unlock" warning on a fake ROM) */
    assert(!strstr(issd_mod_last_result()->detail, "pattern colours"));

    /* A cartridge whose record does not carry the marks is left alone. */
    build();
    put(OFF(20), 5, 0x1234);
    pack->team_count = 1;
    team(pack, 0, 5);
    pack->teams[0].pattern_colour_rgb[3] = 0x80FF0000u;
    issd_mod_result_reset();
    issd_mod_apply_to_rom(rom, sizeof rom);
    assert(w(OFF(5), 4) == 0x4444 && "unverified cartridge: nothing written");
    assert(issd_mod_last_result()->warnings >= 1);

    /* Two teams on one record would repaint both. */
    build();
    put(PTRS, 21, REC(20));
    issd_mod_result_reset();
    issd_mod_apply_to_rom(rom, sizeof rom);
    assert(w(OFF(5), 4) == 0x4444 && "shared record: nothing written");

    puts("pattern colours passed");
    return 0;
}
