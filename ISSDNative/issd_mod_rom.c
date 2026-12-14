/* Applies loaded mod packs to the cartridge image.
 *
 * Rosters live in ROM, not RAM: the recompiled code is baked into C, but the
 * name and attribute tables are read from the ROM image at runtime. So a mod
 * is applied by patching that image once, after it is read and before the
 * engine starts. The previous implementation wrote nothing at all - it parsed
 * the JSON, printed "Injected custom team" and returned true - which is why
 * mods loaded cleanly and changed nothing.
 *
 * Offsets and encodings come from deps/ISSD-web-editor (MIT), a working ROM
 * editor for this exact cartridge, cross-checked against the ROM itself.
 */
#include "issd_mod.h"
#include "issd_formation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Layout of the roster tables: squads of 20 players, each with an 8 byte
 * name and 7 bytes of attributes, both flat arrays indexed by
 * team * 20 + player. */
/* 42, not 36: the cartridge carries a seventh group of six that the select
 * screen normally hides. See unlock_bonus_teams below. */
#define ROM_TEAMS             42
#define ROM_STOCK_TEAMS       36

/* LDX #$0006 / LDA $7ED856 / CMP #$0001 / BNE +3 / LDX #$0007, at $85:A566.
 * The flag is whatever the cartridge unlocks the bonus teams with; the
 * default beside it is the count the screen otherwise uses. Raising that
 * default is the whole unlock. Found by watching writes to the group count
 * in WRAM and following the interpreter's PC back. */
#define ROM_GROUP_COUNT_OPERAND 0x02A567u
#define ROM_PLAYERS_PER_TEAM  20

/* Adding a team rather than replacing one.
 *
 * The seventh group's six cells are real slots. What makes them unusable
 * is the squad loader at $80:CF2A:
 *
 *     LDX $0DA0          ; the team, doubled
 *     CPX #$0048         ; 72 - that is 36 teams
 *     BCC normal
 *     TXA / LDY #$D478 / JSL $A49C89     ; assemble from the group
 *   normal:
 *     LDA $878138,X      ; the roster pointer table
 *     TAX / LDA #$009F / LDY #$D478
 *     MVN $87,$7E        ; 160 bytes of names into WRAM
 *
 * Raise that compare and the slot reads a roster like any other team.
 * There are two of them, one per side of the match.
 *
 * The compare is an immediate, so in the generated C it is a baked-in
 * constant that no cartridge patch can reach - which is why this looked
 * impossible at first. recomp/aot_boot_deny.txt tiers the routine down to
 * the interpreter, and the cartridge bytes become authoritative again.
 *
 * Raising it past a slot that has no roster would leave that slot reading
 * the table's dead entry, so the gate only ever moves as far as the teams
 * actually added, and the all-star sides above them keep working.
 */
#define ROM_ALLSTAR_GATE_A    0x004F2Eu   /* CPX #$0048 operand */
#define ROM_ALLSTAR_GATE_B    0x004F50u   /* and the one for side B */
#define ROM_ALLSTAR_GATE_WAS  0x0048u     /* 36 teams, doubled */

/* 43 sixteen-bit pointers into bank $87, one per team, stride $A0. The
 * last seven are dummies, all naming the same address one past the end of
 * the 36 rosters. There is an identical second copy; nothing was seen
 * reading it, but keeping the two the same costs nothing. */
/* Which team sits in which cell of the select screen.
 *
 * The screen's six-by-seven grid is not in team order - its first cell is
 * England, which is team 2 - so nothing on that screen can be labelled
 * without this. Forty-two bytes, each a team index doubled, which is how
 * the screen indexes everything. Found by measuring the grid a match at a
 * time and then searching the cartridge for the order that came out.
 *
 * It is followed immediately by another table, so it cannot grow in
 * place - which is what an eighth group would need. */
#define ROM_CELL_TABLE        0x00DA3Fu
#define ROM_CELLS                   42

#define ROM_ROSTER_PTRS       0x038138u
#define ROM_ROSTER_PTRS_COPY  0x0398AEu
#define ROM_ROSTER_PTR_FIRST  0x818Eu     /* what entry 0 must hold */

/* Where the new rosters go: the tail of bank $87, which ends exactly six
 * squads later. The stadium name table moves into the same bank's free
 * space and stops well short of this. */
#define ROM_ADDED_ROSTERS     0x03FC40u
#define ROM_ADDED_BANK        0x87u
#define ROM_ROSTER_BYTES      (ROM_PLAYERS_PER_TEAM * ROM_NAME_BYTES)
#define ROM_NAME_BYTES         8
#define ROM_ATTR_BYTES         7
/* The editor overstates both table bases by exactly 512 bytes. Walking the
 * name table back from its value reaches real names 64 slots earlier, and
 * from the true start it runs exactly 720 slots - 36 squads of 20, which is
 * the count the editor assumed but could not reach from its own offset.
 * Reading from the wrong base still lands inside the table, so it silently
 * edits the wrong team rather than failing.
 *
 * The attribute base is confirmed the same 512 lower: at 0x50000 squad slot 0
 * carries a distinct position value for all 36 teams - the goalkeeper - which
 * the editor offset does not show. */
#define ROM_NAME_BASE     229774u
#define ROM_ATTR_BASE     327680u

/* Team shapes live apart from the roster, behind a pointer table.
 *
 * $8B:EF48 holds thirty-six 16-bit pointers, one per team, into bank $8B;
 * each names a 31-byte record holding the label the team select screen
 * prints, ten home positions, and ten role bytes. Found by recording every
 * cartridge offset a run touches and diffing runs that differed only by
 * which team was highlighted - two teams three apart in the roster read two
 * pointers six bytes apart, which is what gave the table away.
 *
 * The records themselves are packed end to end from $8B:EF9E, but nothing
 * requires that, so the pointer is always followed rather than computed. */
#define ROM_FORMATION_PTRS          0x05EF48u
#define ROM_FORMATION_BANK          0x0Bu
#define ROM_FORMATION_RECORD_BYTES  31u

/* Stadiums.
 *
 * Names are eight fixed 7-byte fields, right-aligned with 0x00 padding -
 * "  JAPAN", "ENGLAND" - running from 0x3CA9B to exactly where the word
 * STADIUM begins, which is why a ninth will not fit here.
 *
 * Pitch dimensions are eight (length, width) byte pairs. Found by
 * searching for the lengths the select screen prints - 114, 118, 126, 130,
 * 122, 122, 114, 138 - which occur in that order exactly once in the
 * cartridge. The code that reads them is at $82:FADD, reached by
 * LDA $82FADD,X with X twice the stadium index.
 *
 * They are what the screens print, and nothing else. Running the same
 * match on a 138x90 pitch and a 115x74 one, same inputs, leaves WRAM
 * byte-identical 1400 frames into play: the playfield does not change
 * size. Worth stating plainly, because the obvious reading of a field
 * called pitch_length is that it moves the touchlines.
 *
 * The count is a literal: LDA $4C / CMP #$0008 near $A2:9F6A. Raising it
 * would need every one of these tables extended, and they are packed
 * against their neighbours, so a stadium is replaced rather than added -
 * the same deal the 36 teams offer. */
#define ROM_STADIUMS            8
#define ROM_STADIUM_NAME_BASE   0x3CA9Bu
#define ROM_STADIUM_NAME_BYTES  7
#define ROM_STADIUM_PITCH_BASE  0x017AEDu

/* The range the cartridge's own stadiums span. The select screen draws a
 * preview from these, and it has not been looked at outside that range, so
 * a pack asking for a 40 yard pitch is clamped rather than trusted. */
#define ROM_PITCH_MIN_LENGTH   100
#define ROM_PITCH_MAX_LENGTH   140
#define ROM_PITCH_MIN_WIDTH     64
#define ROM_PITCH_MAX_WIDTH     96

/* What each slot is, for the log and for the editor's team list. The
 * cartridge draws these as graphics, so they are not text anywhere in it
 * and have to be written down once. In select screen order they are
 * scattered - the screen's first cell is England - so this is team order,
 * which is what everything here indexes by.
 *
 * tools/mod_studio parses this, and a test keeps the two in step. */
static const char *const kTeamName[ROM_TEAMS] = {
    "Italy",              "Holland",            "England",
    "Norway",             "Spain",              "Ireland",
    "Portugal",           "Denmark",            "Germany",
    "France",             "Belgium",            "Sweden",
    "Romania",            "Bulgaria",           "Russia",
    "Swiss",              "Greece",             "Croatia",
    "Austria",            "Wales",              "Scotland",
    "N.Ireland",          "Czech Rep.",         "Poland",
    "Japan",              "S.Korea",            "Turkey",
    "Nigeria",            "Cameroon",           "Morocco",
    "Brazil",             "Argentina",          "Columbia",
    "Mexico",             "U.S.A",              "Uruguay",
    "All Star",           "Eurostar A",         "Eurostar B",
    "Asian Star",         "African Star",       "All American Star",
};

const char *issd_mod_rom_team_name(int team) {
    if (team < 0 || team >= ROM_TEAMS) return NULL;
    return kTeamName[team];
}

/* The cartridge does not use ASCII. 0x00 renders as a space and doubles as
 * padding; letters run from 0x68. Generated from the editor's dictionary. */
static const struct { uint8_t code; char ch; } kCharset[] = {
    { 0x54, '.' }, { 0x68, 'A' }, { 0x69, 'B' }, { 0x6A, 'C' }, { 0x6B, 'D' }, { 0x6C, 'E' },
    { 0x6D, 'F' }, { 0x6E, 'G' }, { 0x6F, 'H' }, { 0x70, 'I' }, { 0x71, 'J' }, { 0x72, 'K' },
    { 0x73, 'L' }, { 0x74, 'M' }, { 0x75, 'N' }, { 0x76, 'O' }, { 0x77, 'P' }, { 0x78, 'Q' },
    { 0x79, 'R' }, { 0x7A, 'S' }, { 0x7B, 'T' }, { 0x7C, 'U' }, { 0x7D, 'V' }, { 0x7E, 'W' },
    { 0x7F, 'X' }, { 0x80, 'Y' }, { 0x81, 'Z' }, { 0x82, 'a' }, { 0x83, 'b' }, { 0x84, 'c' },
    { 0x85, 'd' }, { 0x86, 'e' }, { 0x87, 'f' }, { 0x88, 'g' }, { 0x89, 'h' }, { 0x8A, 'i' },
    { 0x8B, 'j' }, { 0x8C, 'k' }, { 0x8D, 'l' }, { 0x8E, 'm' }, { 0x8F, 'n' }, { 0x90, 'o' },
    { 0x91, 'p' }, { 0x92, 'q' }, { 0x93, 'r' }, { 0x94, 's' }, { 0x95, 't' }, { 0x96, 'u' },
    { 0x97, 'v' }, { 0x98, 'w' }, { 0x99, 'x' }, { 0x9A, 'y' }, { 0x9B, 'z' },
};

/* The stadium plate has a full stop, which the roster font does not use:
 * U.S.A is stored with 0x54 between the letters. */
#define CHAR_PERIOD 0x54u

static uint8_t encode_char(char c) {
    if (c == ' ') return 0x00;                 /* padding renders as a space */
    for (unsigned i = 0; i < sizeof(kCharset) / sizeof(kCharset[0]); i++)
        if (kCharset[i].ch == c) return kCharset[i].code;
    return 0x00;                               /* unrepresentable -> blank */
}

/* Attributes are 4 bit fields, but the cartridge does not use all sixteen
 * levels. Measured across its own 720 players, every attribute sits between
 * nibble 2 and nibble 9, averaging about 6 - acceleration, for instance,
 * runs 2..9 with most players on 5, 6 or 7.
 *
 * Mapping an authored 0..99 straight onto 0..15 therefore put a normal
 * football rating of 70 to 90 at nibble 11 to 14: above anything the game
 * ships, and squeezed into so few steps that a whole squad came out
 * effectively identical. Mapping onto the range actually in use keeps modded
 * players comparable with stock ones and spreads a squad across real steps.
 *
 * 0 stays at the floor rather than wrapping, and 99 reaches the same ceiling
 * the cartridge's best players do rather than an unreachable one. */
#define RATING_NIBBLE_MIN 2u
#define RATING_NIBBLE_MAX 9u

static uint8_t rating_to_nibble(uint8_t rating) {
    if (rating > 99) rating = 99;
    const unsigned span = RATING_NIBBLE_MAX - RATING_NIBBLE_MIN;   /* 7 steps */
    unsigned n = RATING_NIBBLE_MIN + ((unsigned)rating * span + 49u) / 99u;
    return (uint8_t)(n > RATING_NIBBLE_MAX ? RATING_NIBBLE_MAX : n);
}

static void patch_name(uint8_t *rom, size_t base, const char *name) {
    for (int i = 0; i < ROM_NAME_BYTES; i++) {
        char c = name[i];
        if (c == '\0') {                       /* pad the rest of the field */
            for (; i < ROM_NAME_BYTES; i++) rom[base + i] = 0x00;
            return;
        }
        rom[base + i] = encode_char(c);
    }
}

/* Position codes in the high nibble of byte 4. Read off the cartridge: slot 0
 * and slot 11 carry 1 across all 36 teams - the two goalkeepers - and the
 * values then climb through the outfield in squad order. 3 and 5 occur as
 * in-between ratings, so a mod picks the four it can name and the game still
 * reads the rest of the table unchanged. */
/* The four names cover four of the six codes the cartridge uses. Positions
 * 3 and 5 sit between defence and midfield and between midfield and attack;
 * fifty-one of the seven hundred and twenty players have one. A pack can
 * name the raw number so a squad read out of the cartridge and written back
 * is unchanged, rather than being flattened to the nearest word. */
static uint8_t position_code(const char *pos) {
    if (!pos) return 4;
    if (pos[0] >= '0' && pos[0] <= '9') {
        unsigned v = (unsigned)(pos[0] - '0');
        if (pos[1] >= '0' && pos[1] <= '9') v = v * 10 + (unsigned)(pos[1] - '0');
        return (uint8_t)(v > 15 ? 4 : v);
    }
    if (pos[0] == 'G') return 1;   /* GK */
    if (pos[0] == 'D') return 2;   /* DF */
    if (pos[0] == 'F') return 6;   /* FW */
    return 4;                      /* MF, and anything unrecognised */
}

/* Byte 5 is the player's own slot index within the squad: it runs 0..19 and
 * each value appears exactly 36 times, once per team. It belongs to the
 * slot rather than to the player, so it is never rewritten. */
static void patch_attributes(uint8_t *rom, size_t base, const IssdModPlayer *p) {
    const IssdPlayerAttributes *a = &p->attributes;
    rom[base + 0] = (uint8_t)((rating_to_nibble(a->acceleration) << 4) |
                               rating_to_nibble(a->speed));
    rom[base + 1] = (uint8_t)((rating_to_nibble(a->shooting)     << 4) |
                               rating_to_nibble(a->technique));
    rom[base + 2] = (uint8_t)((rating_to_nibble(a->balance)      << 4) |
                               rating_to_nibble(a->intelligence));
    rom[base + 3] = (uint8_t)((rating_to_nibble(a->dribbling)    << 4) |
                               rating_to_nibble(a->jumping));
    /* High nibble is the position, low nibble stamina. The position was
     * previously preserved rather than written, so a pack could name a
     * player a goalkeeper and the game would still field him wherever the
     * original squad had that slot. */
    rom[base + 4] = (uint8_t)((position_code(p->position) << 4) |
                               rating_to_nibble(a->stamina));
    rom[base + 6] = (uint8_t)(((p->skin_tone & 0x0F) << 4) |
                               (p->hair_style & 0x0F));
    /* Keepers use the cartridge's zero hairstyle convention (all 72 stock
     * keepers). $83:C903 does read this nibble: nonzero allocates a special
     * hair actor through $83:CB2A, whose index is (nibble - 1) * 4. Preserve
     * authored outfield styles, but do not allocate that actor for a keeper. */
    if (position_code(p->position) == 1) rom[base + 6] &= 0xF0;
}

/* ------------------------------------------------- more stadiums ----- */

/* The eight are eight because four tables are packed against their
 * neighbours and the menu wrap literals say so. None of that is load-bearing:
 * each table moves to free space in its own bank, the single instruction
 * that indexes it is re-pointed, and the wrap limits are raised.
 *
 *   $82:FADD  turf pattern    LDA $82FADD,X   operand at 0x121FA0
 *   $82:FAED  pitch length    LDA $82FAED,X   operand at 0x12200A
 *   $82:FAEE  pitch width     LDA $82FAEE,X   operand at 0x12201D
 *   $82:FAFD  name OAM index  LDA $82FAFD,X   operand at 0x12203F
 *   $87:CA9B  names           ADC #$CA9B      operand at 0x03448B
 *   right wrap                CMP #$0008      operand at 0x121F6D
 *   left wrap                 LDA #$0007      operand at 0x121F40
 *   logical ID store          STA $1FA2       opcode at 0x02A507
 *
 * The name reader never appears in the recompiled C because it runs
 * interpreted. It was found by logging the interpreter's PC whenever
 * anything read the name table: $86:C494, where the code multiplies the
 * stadium number by seven and adds the base.
 *
 * Every site is checked against the bytes it is expected to hold before
 * anything is written, so a different cartridge revision is refused rather
 * than corrupted. */
#define ROM_STADIUM_LEFT_OPERAND   0x121F40u
#define ROM_STADIUM_SERIALIZER     0x02A4FEu
#define ROM_STADIUM_LOGICAL_STORE  0x02A507u
#define ROM_STADIUM_COUNT_OPERAND  0x121F6Du
#define ROM_STADIUM_NAME_OPERAND   0x03448Bu
#define ROM_FREE_BANK82            0x017B5Du   /* $82:FB5D, 1187 bytes */
#define ROM_FREE_BANK87            0x03FAC8u   /* $87:FAC8, 1336 bytes */

typedef struct { size_t operand; uint16_t from; } StadiumRef;

static const StadiumRef kStadiumRefs[] = {
    { 0x121FA0u, 0xFADDu },   /* turf */
    { 0x12200Au, 0xFAEDu },   /* length */
    { 0x12201Du, 0xFAEEu },   /* width, the same table one byte on */
    { 0x12203Fu, 0xFAFDu },   /* byte-indexed OAM name indices */
};

/* Where the tables live now. Stock until a pack asks for more. */
static unsigned s_stadium_slots = ROM_STADIUMS;
static size_t   s_stadium_name_base = ROM_STADIUM_NAME_BASE;
static size_t   s_stadium_pitch_base = ROM_STADIUM_PITCH_BASE;

static bool rom_is_free(const uint8_t *rom, size_t at, size_t len) {
    for (size_t i = 0; i < len; i++)
        if (rom[at + i] != 0xFF) return false;
    return true;
}

static bool expand_stadiums(uint8_t *rom, size_t rom_size, unsigned slots) {
    s_stadium_slots = ROM_STADIUMS;
    s_stadium_name_base = ROM_STADIUM_NAME_BASE;
    s_stadium_pitch_base = ROM_STADIUM_PITCH_BASE;
    if (slots <= ROM_STADIUMS) return false;
    if (slots > ISSD_MAX_STADIUMS) slots = ISSD_MAX_STADIUMS;

    const size_t need82 = (size_t)slots * 5u; /* turf words, pitch pairs, OAM bytes */
    const size_t need87 = (size_t)slots * ROM_STADIUM_NAME_BYTES;
    if (rom_size < 0x122042u || /* last long table-reference operand */
        rom_size < ROM_FREE_BANK87 + need87 ||
        !rom_is_free(rom, ROM_FREE_BANK82, need82) ||
        !rom_is_free(rom, ROM_FREE_BANK87, need87)) {
        issd_mod_result_note_error("no free space for extra stadiums");
        fprintf(stderr, "[ModLoader] The space these tables move into is not"
                        " free in this cartridge. Leaving 8 stadiums.\n");
        return false;
    }

    /* Refuse rather than corrupt if this is not the cartridge we measured. */
    static const uint8_t serializer[] = {
        0xAD, 0xA2, 0x1F, /* LDA selected logical stadium */
        0x29, 0x07, 0x00, /* AND #7: reuse one of eight validated match layouts */
        0x8D, 0x86, 0x00, /* STA constructor layout */
        0x8D, 0xA2, 0x1F  /* STA selected stadium: removed only when expanded */
    };
    if (rom[ROM_STADIUM_LEFT_OPERAND - 1] != 0xA9 ||
        rom[ROM_STADIUM_LEFT_OPERAND] != 7 ||
        rom[ROM_STADIUM_LEFT_OPERAND + 1] != 0 ||
        memcmp(rom + ROM_STADIUM_SERIALIZER, serializer, sizeof serializer) != 0 ||
        rom[ROM_STADIUM_COUNT_OPERAND - 1] != 0xC9 ||
        rom[ROM_STADIUM_COUNT_OPERAND] != ROM_STADIUMS ||
        rom[ROM_STADIUM_COUNT_OPERAND + 1] != 0 ||
        rom[ROM_STADIUM_NAME_OPERAND] != 0x9B ||
        rom[ROM_STADIUM_NAME_OPERAND + 1] != 0xCA ||
        rom[ROM_STADIUM_NAME_OPERAND - 1] != 0x69) {
        issd_mod_result_note_error("cartridge does not match; stadiums kept");
        fprintf(stderr, "[ModLoader] The stadium code is not where it is "
                        "expected in this cartridge. Leaving 8 stadiums.\n");
        return false;
    }
    for (unsigned i = 0; i < sizeof kStadiumRefs / sizeof kStadiumRefs[0]; i++) {
        const StadiumRef *r = &kStadiumRefs[i];
        const uint16_t have = (uint16_t)(rom[r->operand] | (rom[r->operand + 1] << 8));
        if (rom[r->operand - 1] != 0xBF || have != r->from ||
            rom[r->operand + 2] != 0x82) {
            issd_mod_result_note_error("cartridge does not match; stadiums kept");
            fprintf(stderr, "[ModLoader] Stadium table reference %u is not "
                            "where it is expected. Leaving 8 stadiums.\n", i);
            return false;
        }
    }

    /* Copy each table to its new home, repeating the cartridge's own entries
     * so a slot nobody has customised is still a working stadium. */
    size_t cursor = ROM_FREE_BANK82;
    size_t pitch_dst = 0;
    for (unsigned i = 0; i < sizeof kStadiumRefs / sizeof kStadiumRefs[0]; i++) {
        const StadiumRef *r = &kStadiumRefs[i];
        size_t dst;
        if (r->from == 0xFAEEu) {
            dst = pitch_dst + 1;          /* width shares the pitch table */
        } else {
            const size_t src = (size_t)0x10000u + (r->from - 0x8000u);
            dst = cursor;
            const size_t stride = r->from == 0xFAFDu ? 1u : 2u;
            for (unsigned k = 0; k < slots; k++) {
                const size_t e = src + (size_t)(k % ROM_STADIUMS) * stride;
                memcpy(rom + dst + k * stride, rom + e, stride);
            }
            cursor += (size_t)slots * stride;
            if (r->from == 0xFAEDu) pitch_dst = dst;
        }
        const uint16_t addr = (uint16_t)(0x8000u + (dst - 0x10000u));
        rom[r->operand] = (uint8_t)(addr & 0xFF);
        rom[r->operand + 1] = (uint8_t)(addr >> 8);
    }

    for (unsigned k = 0; k < slots; k++) {
        const size_t src = ROM_STADIUM_NAME_BASE +
            (size_t)(k % ROM_STADIUMS) * ROM_STADIUM_NAME_BYTES;
        const size_t dst = ROM_FREE_BANK87 + (size_t)k * ROM_STADIUM_NAME_BYTES;
        memcpy(rom + dst, rom + src, ROM_STADIUM_NAME_BYTES);
    }
    const uint16_t name_addr = (uint16_t)(0x8000u + (ROM_FREE_BANK87 - 0x38000u));
    rom[ROM_STADIUM_NAME_OPERAND] = (uint8_t)(name_addr & 0xFF);
    rom[ROM_STADIUM_NAME_OPERAND + 1] = (uint8_t)(name_addr >> 8);

    rom[ROM_STADIUM_COUNT_OPERAND] = (uint8_t)slots;
    rom[ROM_STADIUM_LEFT_OPERAND] = (uint8_t)(slots - 1);
    /* Keep the logical ID for custom plates/textures. The constructor still
     * receives logical ID & 7, so added slots share stock match geometry. */
    memset(rom + ROM_STADIUM_LOGICAL_STORE, 0xEA, 3);

    s_stadium_slots = slots;
    s_stadium_name_base = ROM_FREE_BANK87;
    s_stadium_pitch_base = pitch_dst;
    printf("[ModLoader] Stadiums expanded from %d to %u.\n", ROM_STADIUMS, slots);
    return true;
}

/* ------------------------------------------------------------- kits ---- */

/* A kit is a seventeen-colour palette: two constants at each end, skin and
 * hair in the middle, and the eight colours that make a strip - three
 * shirt shades, three shorts shades, two sock shades.
 *
 * Which palette a team wears is a pointer, not an index, which is why
 * looking for an index table found nothing. $A4:BC4D reads the team
 * doubled out of $0DA0, uses it to index a table of addresses in bank $89,
 * and adds two:
 *
 *     LDA $A4,X          ; $0DA4 - which strip, home or change
 *     BIT #$0008
 *     LDA $A0,X          ; $0DA0 - the team, doubled
 *     TAX
 *     LDA $82827A,X      ; ... or $8282D0 for the change strip
 *     INC A / INC A      ; the palette starts two bytes in
 *
 * So there are two tables of 43 addresses each, at $82:827A and $82:82D0,
 * and reading them is exact for every team - including England, which a
 * match-by-match measurement could never pin down because England is the
 * opponent in every match. The measured table this replaces had that one
 * hole in it and 42 lines of transcription that could rot. */
/* The base of the palette run, for a pack that names a record directly. */
#define ROM_KIT_BASE        0x0483C0u

#define ROM_KIT_PTRS_HOME   0x01027Au
#define ROM_KIT_PTRS_AWAY   0x0102D0u
#define ROM_KIT_PTR_TEAMS         43
#define ROM_KIT_BANK            0x89u
#define ROM_KIT_STRIDE            34u   /* seventeen colours */
#define ROM_KIT_RECORDS           84
#define ROM_KIT_HAIR               1    /* one colour */
#define ROM_KIT_SKIN               2    /* five shades, dark to light */
#define ROM_KIT_SHIRT              7    /* three shades, dark to light */
#define ROM_KIT_SHORTS            10    /* three shades */
#define ROM_KIT_SOCKS             13    /* two shades */
/* Every kit ends with the same two colours. Checking them is how a
 * cartridge that is not this revision gets left alone rather than
 * scribbled on. */
#define ROM_KIT_TAIL_A        0x0120u
#define ROM_KIT_TAIL_B        0x001Fu
#define ROM_JERSEY_DETAILS_TABLE 0x00CE8Au

/* Where a team's strip lives, or 0 when the cartridge does not say. */
static size_t kit_offset(const uint8_t *rom, size_t rom_size, int team,
                         bool away) {
    if (team < 0 || team >= ROM_KIT_PTR_TEAMS) return 0;
    const size_t table = away ? ROM_KIT_PTRS_AWAY : ROM_KIT_PTRS_HOME;
    if (table + (size_t)team * 2 + 1 >= rom_size) return 0;
    const uint16_t addr = (uint16_t)(rom[table + team * 2] |
                                     (rom[table + team * 2 + 1] << 8));
    if (addr < 0x8000u) return 0;
    const size_t base = (size_t)(ROM_KIT_BANK & 0x7Fu) * 0x8000u;
    const size_t off = base + (addr - 0x8000u) + 2u;   /* the INC A pair */
    if (off + ROM_KIT_STRIDE > rom_size) return 0;
    return off;
}

/* SNES colour: five bits each, blue high. */
static uint16_t to_bgr555(uint32_t rgb, unsigned num, unsigned den) {
    unsigned r = ((rgb >> 16) & 0xFF) * num / den;
    unsigned g = ((rgb >>  8) & 0xFF) * num / den;
    unsigned b = ( rgb        & 0xFF) * num / den;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (uint16_t)((r * 31 / 255) | ((g * 31 / 255) << 5) |
                      ((b * 31 / 255) << 10));
}

static void write_colour(uint8_t *rom, size_t rec, unsigned slot, uint16_t c) {
    const size_t o = rec + (size_t)slot * 2;
    rom[o] = (uint8_t)(c & 0xFF);
    rom[o + 1] = (uint8_t)(c >> 8);
}

/* The cartridge shades a strip by darkening: the lit shade is the colour
 * itself, the others roughly three quarters and three fifths of it. Measured
 * off its own kits - England's red runs $F6, $BD, $94. */
static void write_part(uint8_t *rom, size_t rec, unsigned slot, uint32_t rgb,
                       int shades) {
    if (shades == 3) {
        write_colour(rom, rec, slot + 0, to_bgr555(rgb, 60, 100));
        write_colour(rom, rec, slot + 1, to_bgr555(rgb, 77, 100));
        write_colour(rom, rec, slot + 2, to_bgr555(rgb, 100, 100));
    } else {
        write_colour(rom, rec, slot + 0, to_bgr555(rgb, 62, 100));
        write_colour(rom, rec, slot + 1, to_bgr555(rgb, 95, 100));
    }
}

/* The cartridge shades a skin by darkening one base colour in five steps.
 * Measured off its own ramps, the steps sit at 46, 68, 82, 89 and 100
 * percent, running dark to light so the last is the colour a pack asked
 * for. Tone 1's free-space records use the same five steps. */
static void write_skin_steps(uint8_t *rom, size_t at, uint32_t rgb) {
    static const unsigned kSteps[5] = { 46, 68, 82, 89, 100 };
    unsigned i;
    for (i = 0; i < 5; i++)
        write_colour(rom, at, i, to_bgr555(rgb, kSteps[i], 100));
}

/* Inside a kit record the ramp starts at colour 2, after hair. */
static void write_skin_ramp(uint8_t *rom, size_t rec, uint32_t rgb) {
    write_skin_steps(rom, rec + (size_t)ROM_KIT_SKIN * 2u, rgb);
}

/* Paint the change strip of a team whose pack names one. The team keeps the
 * change record its own pointer already names; this only writes into it, and
 * only when that record is the team's alone, so naming an away kit can never
 * recolour another team or the team's own home strip.
 *
 * Parts the pack leaves out wear the home colour, so a replaced team does
 * not keep the displaced team's change colours. Skin and hair follow the
 * home record, so a player does not change complexion between strips. */
static void patch_away_kit(uint8_t *rom, size_t rom_size, const char *pack_name,
                           const IssdModTeam *team, size_t rec,
                           size_t rec_away) {
    char why[112];
    if (!rec_away || rec_away + ROM_KIT_STRIDE > rom_size) {
        snprintf(why, sizeof why, "%s: team %u has no change strip to repaint",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return;
    }
    if (rec_away == rec) {
        snprintf(why, sizeof why,
                 "%s: team %u's change strip is its home strip; away kit skipped",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return;
    }
    const uint16_t tail_a =
        (uint16_t)(rom[rec_away + 30] | (rom[rec_away + 31] << 8));
    const uint16_t tail_b =
        (uint16_t)(rom[rec_away + 32] | (rom[rec_away + 33] << 8));
    if (tail_a != ROM_KIT_TAIL_A || tail_b != ROM_KIT_TAIL_B) {
        snprintf(why, sizeof why,
                 "%s: team %u's change strip is not where it was measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return;
    }
    /* Every pointer, home or change, that names this record. The team's own
     * change pointer is one; any other means painting it would recolour
     * someone else. */
    int wearers = 0;
    for (int t = 0; t < ROM_KIT_PTR_TEAMS; t++) {
        if (kit_offset(rom, rom_size, t, false) == rec_away) wearers++;
        if (kit_offset(rom, rom_size, t, true) == rec_away) wearers++;
    }
    if (wearers > 1) {
        snprintf(why, sizeof why,
                 "%s: team %u's change strip is worn by %d; away kit skipped",
                 pack_name, team->team_id, wearers);
        issd_mod_result_note_warning(why);
        return;
    }

    /* Complexion first, so a pack's own skin_tones (written below) win. */
    memcpy(rom + rec_away + (size_t)ROM_KIT_HAIR * 2u,
           rom + rec + (size_t)ROM_KIT_HAIR * 2u,
           (size_t)(ROM_KIT_SHIRT - ROM_KIT_HAIR) * 2u);
    const uint32_t shirt = team->away_shirt_rgb ? team->away_shirt_rgb
                                                : team->shirt_rgb;
    const uint32_t shorts = team->away_shorts_rgb ? team->away_shorts_rgb
                                                  : team->shorts_rgb;
    const uint32_t socks = team->away_socks_rgb ? team->away_socks_rgb
                                                : team->socks_rgb;
    if (shirt)  write_part(rom, rec_away, ROM_KIT_SHIRT,  shirt, 3);
    if (shorts) write_part(rom, rec_away, ROM_KIT_SHORTS, shorts, 3);
    if (socks)  write_part(rom, rec_away, ROM_KIT_SOCKS,  socks, 2);
    if (team->hair_rgb[0])
        write_colour(rom, rec_away, ROM_KIT_HAIR,
                     to_bgr555(team->hair_rgb[0], 100, 100));
    if (team->skin_rgb[0])
        write_skin_ramp(rom, rec_away, team->skin_rgb[0]);
    printf("[ModLoader] Team %u wears a new change strip.\n", team->team_id);
}

/* Repaint one team's strip. Returns true when anything changed. */
static bool patch_kit(uint8_t *rom, size_t rom_size, const char *pack_name,
                      const IssdModTeam *team) {
    const bool has_strip = team->shirt_rgb || team->shorts_rgb || team->socks_rgb;
    const bool has_tone0 = team->skin_rgb[0] || team->hair_rgb[0];
    const bool has_away = team->away_shirt_rgb || team->away_shorts_rgb ||
                          team->away_socks_rgb;
    if (!has_strip && !has_tone0 && !has_away) return false;
    /* A pack that names a change strip keeps the team's own change record
     * and paints it, instead of pointing the change strip at the home one. */
    const bool own_away = has_away && team->team_id < ROM_KIT_PTR_TEAMS;

    size_t rec = 0;
    if (team->kit_record >= 0) {
        if (team->kit_record >= ROM_KIT_RECORDS) {
            char why[112];
            snprintf(why, sizeof why, "%s: team %u's kit record is out of range",
                     pack_name, team->team_id);
            issd_mod_result_note_warning(why);
            return false;
        }
        /* An explicit record only chooses the strip when the pack also
         * gives a strip colour. On a skin-only entry the record nobody
         * points at cannot reach the pitch, so the table's own record is
         * used and the pack is told its record was ignored rather than
         * having a pointer moved behind its back. */
        if (has_strip) {
            rec = ROM_KIT_BASE + (size_t)team->kit_record * ROM_KIT_STRIDE;
        } else {
            char why[112];
            snprintf(why, sizeof why,
                     "%s: team %u's kit record needs a strip colour; "
                     "skin written to its own kit",
                     pack_name, team->team_id);
            issd_mod_result_note_warning(why);
        }
    }
    if (!rec) rec = kit_offset(rom, rom_size, team->team_id, false);
    if (!rec || rec + ROM_KIT_STRIDE > rom_size) {
        char why[112];
        snprintf(why, sizeof why, "%s: team %u has no strip to repaint",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    const uint16_t tail_a = (uint16_t)(rom[rec + 30] | (rom[rec + 31] << 8));
    const uint16_t tail_b = (uint16_t)(rom[rec + 32] | (rom[rec + 33] << 8));
    if (tail_a != ROM_KIT_TAIL_A || tail_b != ROM_KIT_TAIL_B) {
        char why[112];
        snprintf(why, sizeof why, "%s: team %u's strip is not where it was measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    /* With a strip colour, an explicit record selects the strip the team
     * wears, not just where to paint. Redirect only after the palette
     * signature passes, so a bad cartridge or override cannot change
     * either pointer table - and never on a skin-only entry. */
    if (has_strip && team->kit_record >= 0 &&
        team->team_id < ROM_KIT_PTR_TEAMS) {
        const uint16_t addr = (uint16_t)(0x8000u +
            (rec - (size_t)(ROM_KIT_BANK & 0x7Fu) * 0x8000u) - 2u);
        const size_t home_ptr = ROM_KIT_PTRS_HOME + (size_t)team->team_id * 2u;
        const size_t away_ptr = ROM_KIT_PTRS_AWAY + (size_t)team->team_id * 2u;
        if (home_ptr + 2u > rom_size || away_ptr + 2u > rom_size) return false;
        rom[home_ptr] = (uint8_t)addr;
        rom[home_ptr + 1u] = (uint8_t)(addr >> 8);
        if (!own_away) {
            rom[away_ptr] = (uint8_t)addr;
            rom[away_ptr + 1u] = (uint8_t)(addr >> 8);
        }
    }

    /* Sharing is induced, not shipped. The retail tables give every team its
     * own record, but a pack's kit_record can point this team at a record
     * another team already wears (or an earlier entry can redirect onto this
     * one). Count the wearers after the redirect and say so, rather than let
     * a pack wonder why Wales changed colour. */
    int sharers = 0;
    for (int t = 0; t < ROM_KIT_PTR_TEAMS; t++)
        if (kit_offset(rom, rom_size, t, false) == rec) sharers++;
    if (sharers > 1) {
        char why[112];
        snprintf(why, sizeof why, "%s: this strip is worn by %d teams",
                 pack_name, sharers);
        issd_mod_result_note_warning(why);
    }

    if (team->shirt_rgb)  write_part(rom, rec, ROM_KIT_SHIRT,  team->shirt_rgb, 3);
    if (team->shorts_rgb) write_part(rom, rec, ROM_KIT_SHORTS, team->shorts_rgb, 3);
    if (team->socks_rgb)  write_part(rom, rec, ROM_KIT_SOCKS,  team->socks_rgb, 2);

    /* Tone 0 lives in the record itself: colour 1 is hair and colours 2-6
     * the five-step skin ramp. Nothing else has to change - each player's
     * appearance nibble already selects between this and the tone-1
     * tables. */
    if (team->hair_rgb[0])
        write_colour(rom, rec, ROM_KIT_HAIR,
                     to_bgr555(team->hair_rgb[0], 100, 100));
    if (team->skin_rgb[0]) write_skin_ramp(rom, rec, team->skin_rgb[0]);

    /* Only a strip changes which record the change kit wears. Skin and
     * hair go into whichever record each table already names, because a
     * pack may recolour a team without repainting its shirts. */
    if (has_strip && !own_away && team->team_id < ROM_KIT_PTR_TEAMS) {
        size_t home_ptr = ROM_KIT_PTRS_HOME + (size_t)team->team_id * 2u;
        size_t away_ptr = ROM_KIT_PTRS_AWAY + (size_t)team->team_id * 2u;
        if (home_ptr + 2 <= rom_size && away_ptr + 2 <= rom_size) {
            rom[away_ptr]     = rom[home_ptr];
            rom[away_ptr + 1] = rom[home_ptr + 1];
        }
    }
    size_t rec_away = kit_offset(rom, rom_size, team->team_id, true);
    if (own_away) {
        patch_away_kit(rom, rom_size, pack_name, team, rec, rec_away);
    } else if (rec_away && rec_away + ROM_KIT_STRIDE <= rom_size && rec_away != rec) {
        /* A skin-only pack reaches the change record through its own table
         * entry, which the strip path never has to trust. Check the
         * signature the way the home record is checked before writing. */
        const uint16_t atail_a =
            (uint16_t)(rom[rec_away + 30] | (rom[rec_away + 31] << 8));
        const uint16_t atail_b =
            (uint16_t)(rom[rec_away + 32] | (rom[rec_away + 33] << 8));
        if (!has_tone0 ||
            (atail_a == ROM_KIT_TAIL_A && atail_b == ROM_KIT_TAIL_B)) {
            /* The change kit is picked by its own table, so its sharers
             * need not match the home record's. Recolouring a change kit
             * another team wears is the same surprise, so say so. */
            if (has_tone0) {
                int away_sharers = 0;
                for (int t = 0; t < ROM_KIT_PTR_TEAMS; t++)
                    if (kit_offset(rom, rom_size, t, true) == rec_away)
                        away_sharers++;
                if (away_sharers > 1) {
                    char why[112];
                    snprintf(why, sizeof why,
                             "%s: this change strip is worn by %d teams",
                             pack_name, away_sharers);
                    issd_mod_result_note_warning(why);
                }
            }
            if (has_strip) {
                if (team->shirt_rgb)  write_part(rom, rec_away, ROM_KIT_SHIRT,  team->shirt_rgb, 3);
                if (team->shorts_rgb) write_part(rom, rec_away, ROM_KIT_SHORTS, team->shorts_rgb, 3);
                if (team->socks_rgb)  write_part(rom, rec_away, ROM_KIT_SOCKS,  team->socks_rgb, 2);
            }
            if (team->hair_rgb[0])
                write_colour(rom, rec_away, ROM_KIT_HAIR,
                             to_bgr555(team->hair_rgb[0], 100, 100));
            if (team->skin_rgb[0])
                write_skin_ramp(rom, rec_away, team->skin_rgb[0]);
        } else {
            char why[112];
            snprintf(why, sizeof why,
                     "%s: team %u's change strip is not where it was measured",
                     pack_name, team->team_id);
            issd_mod_result_note_warning(why);
        }
    }

    if (team->stripes && team->team_id < ROM_TEAMS) {
        size_t joff = ROM_JERSEY_DETAILS_TABLE + (size_t)team->team_id * 2u;
        if (joff + 2 <= rom_size) {
            rom[joff]     = 0xD4;
            rom[joff + 1] = 0xDE;
            printf("[ModLoader] Team %u '%s' wears vertical stripes.\n", team->team_id, team->name);
        }
    }
    printf(has_strip || has_away ? "[ModLoader] Team %u wears a new strip.\n"
                     : "[ModLoader] Team %u wears new skin and hair colours.\n",
           team->team_id);
    return true;
}

/* ------------------------------------------------ shirt patterns ---- */

/* Each team's outfield sprites get their stripes, collar and trim from a
 * 16-bit word in a table at $81:CE8A, one per team. The word is an offset
 * into bank $98, where the cartridge keeps its jersey designs between
 * $C5D4 and $E5D4 in blocks of $100; $F014 is the blank design. The sprite code adds a
 * per-frame step to whatever the word names, so a design is a whole block
 * of frames and the word has to be the start of one - which is why a pack
 * names a design the cartridge already has (by the team that wears it)
 * instead of an address of its own. */
#define ROM_JERSEY_BLANK      0xF014u
#define ROM_JERSEY_STRIPES    0xDED4u
#define ROM_JERSEY_FIRST      0xC5D4u
#define ROM_JERSEY_END        0xE5D4u

/* The retail table holds 29 distinct designs, every one the start of a
 * 256-byte block (eight frames of 32 bytes) at $C5D4 + n * $100, and $F014 for
 * a plain shirt. A word between two blocks would start part way into a design,
 * so alignment is checked as well as range. */
static bool jersey_word_valid(unsigned word) {
    return word == ROM_JERSEY_BLANK ||
           (word >= ROM_JERSEY_FIRST && word < ROM_JERSEY_END &&
            (word - ROM_JERSEY_FIRST) % 0x100u == 0);
}

static bool patch_shirt_pattern(uint8_t *rom, size_t rom_size,
                                const char *pack_name, const IssdModTeam *team) {
    if (team->shirt_pattern == ISSD_SHIRT_PATTERN_KEEP) return false;
    char why[112];
    const size_t table_end = ROM_JERSEY_DETAILS_TABLE + (size_t)ROM_TEAMS * 2u;
    if (team->team_id >= ROM_TEAMS || table_end > rom_size) return false;
    const size_t dst = ROM_JERSEY_DETAILS_TABLE + (size_t)team->team_id * 2u;
    unsigned word = 0;
    switch (team->shirt_pattern) {
    case ISSD_SHIRT_PATTERN_NONE:    word = ROM_JERSEY_BLANK;   break;
    case ISSD_SHIRT_PATTERN_STRIPES: word = ROM_JERSEY_STRIPES; break;
    case ISSD_SHIRT_PATTERN_LIKE_TEAM: {
        if (team->shirt_pattern_team >= ROM_TEAMS) return false;
        const size_t src = ROM_JERSEY_DETAILS_TABLE +
                           (size_t)team->shirt_pattern_team * 2u;
        word = (unsigned)(rom[src] | (rom[src + 1] << 8));
        break;
    }
    default: return false;
    }
    /* A word that is not a design this cartridge is known to hold - another
     * revision, or a hack that moved them - is never copied, since pointing
     * a team at the middle of something else draws garbage. */
    if (!jersey_word_valid(word)) {
        snprintf(why, sizeof why,
                 "%s: team %u's shirt pattern is not where it was measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }
    rom[dst]     = (uint8_t)word;
    rom[dst + 1] = (uint8_t)(word >> 8);
    printf("[ModLoader] Team %u '%s' wears shirt pattern %04X.\n",
           team->team_id, team->name, word);
    return true;
}

/* ------------------------------------------- pattern colours ---- */

/* A shirt design's pixel numbers do not name the kit's own colours. Numbers
 * 12 to 15 name four colours each team keeps apart from its kit, in a table
 * of 43 words at file $00E7D8. Each word is the address, in bank $89, of a
 * six-word record:
 *
 *     $0007, colour 12, colour 13, colour 14, colour 15, $0007
 *
 * so the stripes the cartridge draws on Argentina and Wales (design number 15)
 * are colour 15 of the team's record, and Croatia's chequerboard (number 14)
 * is colour 14. Measured by changing those words on the retail image and
 * looking at a team in a match.
 *
 * Colour 12 is the odd one. The record's first colour is loaded into the
 * palette like the others, but three routines then overwrite it, one per place
 * a team's colours are set up (the pre-match screen, the match, and the
 * menu), all the same way: take the byte at DATA_828459 + team * 2 (+ 1 for
 * the change strip), and if it is not zero use it as a byte offset into a short
 * list of eleven colours at DATA_89832A and store that colour as colour 12.
 * Zero means "leave the record's own first colour alone". Every team's byte is
 * one of ten of those shared colours, which is why twelve teams show the same
 * dark red and why Northern Ireland, U.S.A. and EUROSTAR B draw their stripes
 * in white, red and black. Measured by catching the write that turns Brazil's
 * magenta record word into its dark green, then reading the routine that did it.
 *
 * So a pack sets colour 12 for one team without touching the shared list: both
 * of that team's bytes become zero and the colour goes into the record's first
 * word. That changes the home and the change strip together, like the rest of
 * the pattern colours. Number 10 (a dark brown, the same on every team) is not
 * in any of these and cannot be set.
 *
 * Each team's record is its own: the 42 addresses are distinct, so changing
 * one changes one team. The $0007 words at the ends are the signature - if one
 * is missing for any team, this is not the cartridge it was measured on and
 * nothing is written. The byte table must also read as it did: 84 even bytes,
 * none above the list's last colour, and the list's own $0015 length word. */
#define ROM_DETAIL_PTRS       0x00E7D8u
#define ROM_DETAIL_WORDS      6u
#define ROM_DETAIL_END_MARK   0x0007u
#define ROM_C12_INDEX_TABLE   0x010459u   /* DATA_828459: 2 bytes per team */
#define ROM_C12_LIST          0x04832Au   /* DATA_89832A: $0015, 11 colours */
#define ROM_C12_LIST_LAST     0x16u

static bool detail_record(const uint8_t *rom, size_t rom_size, unsigned team,
                          size_t *out) {
    const size_t base = (size_t)(ROM_KIT_BANK & 0x7Fu) * 0x8000u;
    if (team >= ROM_TEAMS ||
        ROM_DETAIL_PTRS + (size_t)ROM_KIT_PTR_TEAMS * 2u > rom_size)
        return false;
    const uint16_t addr = (uint16_t)(rom[ROM_DETAIL_PTRS + team * 2] |
                                     (rom[ROM_DETAIL_PTRS + team * 2 + 1] << 8));
    if (addr < 0x8000u) return false;
    const size_t off = base + (addr - 0x8000u);
    if (off + ROM_DETAIL_WORDS * 2u > rom_size) return false;
    const unsigned head = (unsigned)(rom[off] | (rom[off + 1] << 8));
    const unsigned tail = (unsigned)(rom[off + 10] | (rom[off + 11] << 8));
    /* ALL-AMERICAN-STAR's record is the last in the run and has no closing
     * mark on the retail image, so only its opening one is required. */
    if (head != ROM_DETAIL_END_MARK) return false;
    if (team != ROM_TEAMS - 1 && tail != ROM_DETAIL_END_MARK) return false;
    *out = off;
    return true;
}

/* The change-of-source bytes for colour 12 look as they did on the retail
 * image. */
static bool c12_table_ok(const uint8_t *rom, size_t rom_size) {
    if (ROM_C12_INDEX_TABLE + ROM_TEAMS * 2u > rom_size ||
        ROM_C12_LIST + 2u > rom_size)
        return false;
    if ((rom[ROM_C12_LIST] | (rom[ROM_C12_LIST + 1] << 8)) != 0x0015)
        return false;
    for (unsigned i = 0; i < ROM_TEAMS * 2u; i++) {
        const uint8_t b = rom[ROM_C12_INDEX_TABLE + i];
        if ((b & 1u) || b > ROM_C12_LIST_LAST) return false;
    }
    return true;
}

static bool patch_pattern_colours(uint8_t *rom, size_t rom_size,
                                  const char *pack_name,
                                  const IssdModTeam *team) {
    if (!team->pattern_colour_rgb[0] && !team->pattern_colour_rgb[1] &&
        !team->pattern_colour_rgb[2] && !team->pattern_colour_rgb[3])
        return false;
    if (team->team_id >= ROM_TEAMS) return false;   /* an added team */
    char why[112];
    size_t rec[ROM_TEAMS];
    bool ok = true;
    for (unsigned t = 0; ok && t < ROM_TEAMS; t++) {
        ok = detail_record(rom, rom_size, t, &rec[t]);
        /* A shared record would repaint someone else's shirt as well. */
        for (unsigned u = 0; ok && u < t; u++)
            if (rec[u] == rec[t]) ok = false;
    }
    if (team->pattern_colour_rgb[0] && !c12_table_ok(rom, rom_size)) ok = false;
    if (!ok) {
        snprintf(why, sizeof why,
                 "%s: team %u's pattern colours are not where they were measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }
    bool wrote = false;
    if (team->pattern_colour_rgb[0]) {
        /* Colour 12: stop the shared list overriding it, then set it. */
        rom[ROM_C12_INDEX_TABLE + team->team_id * 2u] = 0;
        rom[ROM_C12_INDEX_TABLE + team->team_id * 2u + 1u] = 0;
        write_colour(rom, rec[team->team_id], 1u,
                     to_bgr555(team->pattern_colour_rgb[0], 100, 100));
        wrote = true;
    }
    for (unsigned i = 1; i < 4; i++) {
        if (!team->pattern_colour_rgb[i]) continue;
        /* Words 2, 3 and 4 of the record are colours 13, 14 and 15. */
        write_colour(rom, rec[team->team_id], 1u + i,
                     to_bgr555(team->pattern_colour_rgb[i], 100, 100));
        wrote = true;
    }
    if (wrote)
        printf("[ModLoader] Team %u '%s' has its own pattern colours.\n",
               team->team_id, team->name);
    return wrote;
}

/* ------------------------------------------------ keeper kits ---- */

/* A team's keepers do not wear the outfield strip: their kits are a third
 * table of addresses, DATA_828326 (file 0x010326), 43 words like the home
 * and change tables and read the same way - take the team's token, load
 * the word, and add two to skip the length prefix. Each word names a
 * twenty-four-byte record in bank $89: a $0015 length word, then eleven
 * colours. Decoding those colours off the retail image shows five skin
 * shades in 0-4 (the same 46/68/82/89/100 ramp the outfield kit uses),
 * four keeper-kit shades in 5-8, and the same two constants every kit
 * ends with in 9-10. There is no hair colour in the record, so a keeper's
 * hair cannot follow a pack's tone-0 hair - only the skin can.
 *
 * The records are written in place, never in free space: all 43 retail
 * records are distinct, so repainting a team's own changes it alone and
 * costs the cartridge nothing. The length word is the signature - a
 * cartridge that keeps something else two bytes before the address is
 * warned about and left alone rather than scribbled on. */
#define ROM_KIT_PTRS_GK       0x010326u
#define ROM_KEEPER_PTR_TEAMS        43
#define ROM_KEEPER_LENGTH      0x0015u
#define ROM_KEEPER_STRIDE        24u

/* Repaint one team's keeper skin. Returns true when anything changed. */
static bool patch_keeper_skin(uint8_t *rom, size_t rom_size,
                              const char *pack_name, const IssdModTeam *team) {
    if (!team->skin_rgb[0]) return false;

    /* Keepers are per select-screen token, so an added team resolves to
     * the slot it was handed exactly as the tone-1 and head tables do. */
    const int slot = team->assigned_slot >= 0 ? team->assigned_slot
                                              : (int)team->team_id;
    if (slot < 0 || slot >= ROM_KEEPER_PTR_TEAMS) {
        char why[112];
        snprintf(why, sizeof why, "%s: team %u has no keeper slot",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    const size_t ptr = ROM_KIT_PTRS_GK + (size_t)slot * 2u;
    if (ptr + 2u > rom_size) return false;
    const uint16_t addr = (uint16_t)(rom[ptr] | (rom[ptr + 1] << 8));
    if (addr < 0x8000u) {
        char why[112];
        snprintf(why, sizeof why,
                 "%s: team %u's keeper kit is not where it was measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    const size_t base = (size_t)(ROM_KIT_BANK & 0x7Fu) * 0x8000u;
    /* The word addresses the length word, so the colours start two bytes
     * in, the same +2 the strip tables use. */
    const size_t rec = base + (addr - 0x8000u) + 2u;
    if (rec + ROM_KEEPER_STRIDE > rom_size) {
        char why[112];
        snprintf(why, sizeof why,
                 "%s: team %u's keeper kit is not where it was measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    const uint16_t length = (uint16_t)(rom[rec - 2] | (rom[rec - 1] << 8));
    if (length != ROM_KEEPER_LENGTH) {
        char why[112];
        snprintf(why, sizeof why,
                 "%s: team %u's keeper kit is not where it was measured",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    /* Colours 5-10 are the keeper's own strip and the shared constants;
     * only the five skin shades follow a pack. */
    write_skin_steps(rom, rec, team->skin_rgb[0]);
    printf("[ModLoader] Team %u's keepers follow its skin.\n", team->team_id);
    return true;
}

/* ------------------------------------------------- tone 1 skin/hair ---- */

/* A team has two skins. Tone 0 is the one baked into its kit record; tone 1
 * is reached through a pair of per-team tables, DATA_82837C for skin and
 * DATA_8283D2 for hair. CODE_8BCFBB ($8B:CFBB) reads them when it builds
 * each side's palettes: it takes the side's team token, loads the word from
 * each table, and skips that entry when the word is zero. The close-up
 * screen reads the same pair ($98:F869), and the appearance nibble that
 * chooses between the two tones is handled at $83:C9.., so the tables, the
 * portraits and the pitch all agree.
 *
 * An entry is not a pointer to a palette but the address of a
 * length-prefixed record in bank $89: $0009 then five BGR555 words for
 * skin, $0001 then one word for hair. The addresses live in that bank's own
 * space, so file = $48000 + (address - $8000). This is also why tone 1 can
 * be a per-team override at all: an empty entry costs the cartridge
 * nothing, and both tables have 43 entries, one per select-screen token.
 *
 * New records go in the $FF filler after the last asset of the bank -
 * DATA_89FA20, a sixteen-colour record ending at file $4FA42 - which runs
 * to the end of the bank at $4FFFF. Reading the cartridge shows the whole
 * run is filler and no pointer names it. A different revision of the image
 * is warned about rather than written to. */
#define ROM_TONE1_SKIN_PTRS   0x01037Cu
#define ROM_TONE1_HAIR_PTRS   0x0103D2u
#define ROM_TONE1_PTR_TEAMS         43
#define ROM_TONE1_FREE_BASE   0x04FA42u
#define ROM_TONE1_FREE_END    0x050000u
#define ROM_TONE1_SKIN_BYTES        12u   /* $0009 and five words */
#define ROM_TONE1_HAIR_BYTES         4u   /* $0001 and one word */
#define ROM_TONE1_SKIN_LENGTH  0x0009u
#define ROM_TONE1_HAIR_LENGTH  0x0001u

/* Point one team's tone-1 entries at fresh records in the free run.
 * `cursor` is shared by every team in one apply so records pack end to end
 * instead of landing on each other. Returns true when anything changed. */
static bool patch_tone1(uint8_t *rom, size_t rom_size, const char *pack_name,
                        const IssdModTeam *team, int slot, size_t *cursor) {
    const bool has_skin = team->skin_rgb[1] != 0;
    const bool has_hair = team->hair_rgb[1] != 0;
    if (!has_skin && !has_hair) return false;

    if (slot < 0 || slot >= ROM_TONE1_PTR_TEAMS) {
        char why[112];
        snprintf(why, sizeof why, "%s: team %u has no tone-1 entry",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    const size_t needed = (has_skin ? ROM_TONE1_SKIN_BYTES : 0u) +
                          (has_hair ? ROM_TONE1_HAIR_BYTES : 0u);
    const size_t skin_ptr = ROM_TONE1_SKIN_PTRS + (size_t)slot * 2u;
    const size_t hair_ptr = ROM_TONE1_HAIR_PTRS + (size_t)slot * 2u;
    if (skin_ptr + 2u > rom_size || hair_ptr + 2u > rom_size) return false;
    if (*cursor > ROM_TONE1_FREE_END ||
        needed > ROM_TONE1_FREE_END - *cursor) {
        char why[112];
        snprintf(why, sizeof why,
                 "%s: no room left for team %u's alternate skin",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }
    if (*cursor + needed > rom_size) return false;

    /* Never assume the run is free: another revision may keep something
     * here, and the table must be left as it was rather than point at a
     * record written over data. */
    for (size_t i = 0; i < needed; i++) {
        if (rom[*cursor + i] != 0xFF) {
            char why[112];
            snprintf(why, sizeof why,
                     "%s: the space for team %u's alternate skin is not free",
                     pack_name, team->team_id);
            issd_mod_result_note_warning(why);
            return false;
        }
    }

    size_t at = *cursor;
    if (has_skin) {
        /* The length word occupies the record's first word, so the five
         * steps follow it rather than sitting at a kit record's colour 2. */
        const uint16_t addr = (uint16_t)(0x8000u + at - 0x48000u);
        write_colour(rom, at, 0, ROM_TONE1_SKIN_LENGTH);
        write_skin_steps(rom, at + 2u, team->skin_rgb[1]);
        rom[skin_ptr]     = (uint8_t)(addr & 0xFF);
        rom[skin_ptr + 1] = (uint8_t)(addr >> 8);
        at += ROM_TONE1_SKIN_BYTES;
    }
    if (has_hair) {
        const uint16_t addr = (uint16_t)(0x8000u + at - 0x48000u);
        write_colour(rom, at, 0, ROM_TONE1_HAIR_LENGTH);
        write_colour(rom, at, 1, to_bgr555(team->hair_rgb[1], 100, 100));
        rom[hair_ptr]     = (uint8_t)(addr & 0xFF);
        rom[hair_ptr + 1] = (uint8_t)(addr >> 8);
        at += ROM_TONE1_HAIR_BYTES;
    }
    *cursor = at;
    printf("[ModLoader] Team %u wears an alternate skin and hair.\n",
           team->team_id);
    return true;
}

/* -------------------------------------- select-screen head portraits ---- */

/* The select screen shows two head portraits per team. DATA_82F95F (file
 * 0x1795F) holds two bytes per team, head 0 then head 1, and each byte is
 * twice the index of a combo palette in DATA_82F945. The twelve palettes
 * are length-prefixed and start at $89:DD6A (file 0x4DD6A). A record is
 * its $15 length word and eleven colours, so the next one is 24 bytes on -
 * the pointer table confirms it, $DD6A to $DD82 is $18. Only each palette's
 * first colour is skin, so combo i is identified by the word at file
 * 0x4DD6C + i*24.
 *
 * A modded tone picks the combo whose first colour is nearest to the
 * authored skin: expand the BGR555 word with v*255/31 per channel and take
 * the least squared channel distance. The loop only replaces on a strictly
 * closer word, so a tie stays with the lower combo index. The table itself
 * is 84 bytes and ends where DATA_82F9B3 begins - one pair for every
 * select-screen token, including the six slots an added team can take. */
#define ROM_HEAD_INDEX        0x01795Fu
#define ROM_HEAD_INDEX_TEAMS        42
#define ROM_HEAD_COMBO_SKIN   0x04DD6Cu
#define ROM_HEAD_COMBO_STRIDE       24
#define ROM_HEAD_COMBOS             12

/* The combo whose first colour is closest to `rgb`, or -1 when the palette
 * table is not wholly inside the image. */
static int head_combo(const uint8_t *rom, size_t rom_size, uint32_t rgb) {
    const long want_r = (long)((rgb >> 16) & 0xFFu);
    const long want_g = (long)((rgb >>  8) & 0xFFu);
    const long want_b = (long)( rgb        & 0xFFu);
    int best = 0;
    long best_dist = -1;
    int i;
    for (i = 0; i < ROM_HEAD_COMBOS; i++) {
        const size_t at = ROM_HEAD_COMBO_SKIN +
                          (size_t)i * ROM_HEAD_COMBO_STRIDE;
        uint16_t c;
        long dr, dg, db, dist;
        if (at + 2u > rom_size) return -1;
        c = (uint16_t)(rom[at] | (rom[at + 1] << 8));
        dr = (long)((c & 31u) * 255u / 31u) - want_r;
        dg = (long)(((c >> 5) & 31u) * 255u / 31u) - want_g;
        db = (long)(((c >> 10) & 31u) * 255u / 31u) - want_b;
        dist = dr * dr + dg * dg + db * db;
        if (best_dist < 0 || dist < best_dist) {
            best_dist = dist;
            best = i;
        }
    }
    return best;
}

/* Point one team's two head bytes at the combos nearest its authored
 * tones. A tone whose skin is not given keeps the cartridge's portrait.
 * `slot` is the select-screen table index - the stock id, or the slot an
 * added team was handed. Returns true when a byte changed. */
static bool patch_heads(uint8_t *rom, size_t rom_size, const char *pack_name,
                        const IssdModTeam *team, int slot) {
    if (!team->skin_rgb[0] && !team->skin_rgb[1]) return false;

    if (slot < 0 || slot >= ROM_HEAD_INDEX_TEAMS) {
        char why[112];
        snprintf(why, sizeof why,
                 "%s: team %u has no select-screen head slot",
                 pack_name, team->team_id);
        issd_mod_result_note_warning(why);
        return false;
    }

    const size_t at = ROM_HEAD_INDEX + (size_t)slot * 2u;
    if (at + 2u > rom_size) return false;

    bool wrote = false;
    int tone;
    for (tone = 0; tone < 2; tone++) {
        int combo;
        if (!team->skin_rgb[tone]) continue;
        combo = head_combo(rom, rom_size, team->skin_rgb[tone]);
        if (combo < 0) return wrote;
        rom[at + (size_t)tone] = (uint8_t)(combo * 2);
        wrote = true;
    }
    if (wrote)
        printf("[ModLoader] Team %u's select-screen heads follow its skin "
               "tones.\n", team->team_id);
    return wrote;
}

/* Turn `count` of the seventh group's cells into teams with rosters of
 * their own. Returns how many were made real - 0 if this cartridge is not
 * the one the offsets were measured on, in which case nothing is written. */
static int open_added_slots(uint8_t *rom, size_t rom_size, int count) {
    if (count <= 0) return 0;
    if (count > ISSD_MAX_ADDED_TEAMS) count = ISSD_MAX_ADDED_TEAMS;
    if (ROM_ADDED_ROSTERS + (size_t)ISSD_MAX_ADDED_TEAMS * ROM_ROSTER_BYTES >
        rom_size)
        return 0;

    /* Every site is checked before anything is written, so a cartridge
     * that is not this revision is left alone rather than scribbled on. */
    const size_t gates[2] = { ROM_ALLSTAR_GATE_A, ROM_ALLSTAR_GATE_B };
    for (int i = 0; i < 2; i++) {
        const uint16_t was = (uint16_t)(rom[gates[i]] | (rom[gates[i] + 1] << 8));
        if (rom[gates[i] - 1] != 0xE0 || was != ROM_ALLSTAR_GATE_WAS) {
            issd_mod_result_note_error(
                "cannot add teams: the squad loader is not where it was measured");
            fprintf(stderr,
                    "[ModLoader] The squad loader at $80:CF2A is not the one these "
                    "offsets were measured on. No teams added.\n");
            return 0;
        }
    }
    const uint16_t first = (uint16_t)(rom[ROM_ROSTER_PTRS] |
                                      (rom[ROM_ROSTER_PTRS + 1] << 8));
    if (first != ROM_ROSTER_PTR_FIRST) {
        issd_mod_result_note_error("cannot add teams: no roster pointer table");
        return 0;
    }

    /* Ruling 5 (2026-11-19): a cartridge pack may be a complete hack that
     * keeps its own data in this run. The retail cartridge leaves it $FF, and
     * the same rule as rom_is_free above applies - only $FF is blank. Refuse
     * the whole addition - raising the gate without rosters behind it would
     * point the seventh group at the dead table entry - and say so where the
     * menu can report it. */
    if (!rom_is_free(rom, ROM_ADDED_ROSTERS,
                     (size_t)count * ROM_ROSTER_BYTES)) {
        issd_mod_result_note_warning(
            "no room to add teams: $87:FC40 is occupied");
        fprintf(stderr,
                "[ModLoader] The space added teams need at $87:FC40 is not "
                "free in this cartridge. No teams added.\n");
        return 0;
    }

    const uint16_t gate = (uint16_t)((ROM_STOCK_TEAMS + count) * 2);
    for (int i = 0; i < 2; i++) {
        rom[gates[i]] = (uint8_t)(gate & 0xFF);
        rom[gates[i] + 1] = (uint8_t)(gate >> 8);
    }

    /* A fresh roster each, and both copies of the table pointed at it. The
     * blocks start as the cartridge's own squad 0 so a slot whose pack
     * lists no players still shows names rather than rubbish. */
    for (int i = 0; i < count; i++) {
        const size_t block = ROM_ADDED_ROSTERS + (size_t)i * ROM_ROSTER_BYTES;
        memcpy(rom + block, rom + ROM_NAME_BASE, ROM_ROSTER_BYTES);
        const uint16_t addr =
            (uint16_t)(0x8000u + (block - (size_t)(ROM_ADDED_BANK & 0x7Fu) * 0x8000u));
        const size_t entry = (size_t)(ROM_STOCK_TEAMS + i) * 2u;
        rom[ROM_ROSTER_PTRS + entry]          = (uint8_t)(addr & 0xFF);
        rom[ROM_ROSTER_PTRS + entry + 1]      = (uint8_t)(addr >> 8);
        rom[ROM_ROSTER_PTRS_COPY + entry]     = (uint8_t)(addr & 0xFF);
        rom[ROM_ROSTER_PTRS_COPY + entry + 1] = (uint8_t)(addr >> 8);
    }
    printf("[ModLoader] %d team(s) added: slots %d-%d now have rosters.\n",
           count, ROM_STOCK_TEAMS, ROM_STOCK_TEAMS + count - 1);
    return count;
}

/* Offer the seventh group. Checked against the bytes it should hold, so a
 * cartridge that is not this revision is left alone. */
static bool unlock_bonus_teams(uint8_t *rom, size_t rom_size) {
    if (rom_size <= ROM_GROUP_COUNT_OPERAND) return false;
    if (rom[ROM_GROUP_COUNT_OPERAND - 1] != 0xA2 ||
        rom[ROM_GROUP_COUNT_OPERAND] != 6) {
        issd_mod_result_note_warning("cannot unlock the bonus teams here");
        return false;
    }
    rom[ROM_GROUP_COUNT_OPERAND] = 7;
    printf("[ModLoader] Bonus teams unlocked: %d teams in 7 groups.\n", ROM_TEAMS);
    return true;
}

/* Write one stadium. Returns true when anything changed. */
static bool patch_stadium(uint8_t *rom, size_t rom_size, const char *pack_name,
                          const IssdModStadium *st) {
    if (st->stadium_id < 0) {
        char why[96];
        snprintf(why, sizeof why, "%s: a stadium has no stadium_id", pack_name);
        issd_mod_result_note_warning(why);
        fprintf(stderr, "[ModLoader] %s\n", why);
        return false;
    }
    if ((unsigned)st->stadium_id >= s_stadium_slots) {
        char why[96];
        snprintf(why, sizeof why, "%s: stadium %d does not exist",
                 pack_name, st->stadium_id);
        issd_mod_result_note_warning(why);
        fprintf(stderr,
                "[ModLoader] '%s': stadium_id %d is out of range; there "
                "are %u stadiums. Raise \"stadium_count\" to make more.\n",
                pack_name, st->stadium_id, s_stadium_slots);
        return false;
    }

    const size_t name = s_stadium_name_base +
                        (size_t)st->stadium_id * ROM_STADIUM_NAME_BYTES;
    const size_t pitch = s_stadium_pitch_base + (size_t)st->stadium_id * 2u;
    if (name + ROM_STADIUM_NAME_BYTES > rom_size || pitch + 2 > rom_size)
        return false;

    bool changed = false;
    if (st->name[0]) {
        /* Right-aligned with leading blanks, the way the cartridge stores
         * its own: the screen centres the field, so a left-aligned name
         * sits off to one side. */
        uint8_t enc[ROM_STADIUM_NAME_BYTES];
        int n = 0;
        for (const char *c = st->name; *c && n < ROM_STADIUM_NAME_BYTES; c++)
            enc[n++] = (*c == '.') ? (uint8_t)CHAR_PERIOD : encode_char(*c);
        const int pad = ROM_STADIUM_NAME_BYTES - n;
        for (int i = 0; i < pad; i++) rom[name + i] = 0x00;
        for (int i = 0; i < n; i++) rom[name + pad + i] = enc[i];
        changed = true;
        if ((int)strlen(st->name) > ROM_STADIUM_NAME_BYTES) {
            char why[96];
            snprintf(why, sizeof why, "%s: stadium name cut to %d characters",
                     pack_name, ROM_STADIUM_NAME_BYTES);
            issd_mod_result_note_warning(why);
        }
    }

    if (st->pitch_length) {
        uint8_t v = st->pitch_length;
        if (v < ROM_PITCH_MIN_LENGTH) v = ROM_PITCH_MIN_LENGTH;
        if (v > ROM_PITCH_MAX_LENGTH) v = ROM_PITCH_MAX_LENGTH;
        rom[pitch + 0] = v;
        changed = true;
    }
    if (st->pitch_width) {
        uint8_t v = st->pitch_width;
        if (v < ROM_PITCH_MIN_WIDTH) v = ROM_PITCH_MIN_WIDTH;
        if (v > ROM_PITCH_MAX_WIDTH) v = ROM_PITCH_MAX_WIDTH;
        rom[pitch + 1] = v;
        changed = true;
    }

    if (changed)
        printf("[ModLoader] Stadium %d: '%s' %dx%d yards\n", st->stadium_id,
               st->name[0] ? st->name : "(name kept)",
               rom[pitch + 0], rom[pitch + 1]);
    return changed;
}

/* LoROM: bank $80+n covers file offset n * $8000, mapped at $8000-$FFFF. */
static size_t formation_record_offset(const uint8_t *rom, uint8_t team_id) {
    const size_t entry = ROM_FORMATION_PTRS + (size_t)team_id * 2u;
    const unsigned ptr = (unsigned)rom[entry] | ((unsigned)rom[entry + 1] << 8);
    if (ptr < 0x8000u) return 0;       /* not a bank address: table is wrong */
    return (size_t)ROM_FORMATION_BANK * 0x8000u + (ptr - 0x8000u);
}

static void warn_unknown_formation(const char *pack, const char *name) {
    char why[96];
    snprintf(why, sizeof why, "%s: unknown formation %s", pack, name);
    issd_mod_result_note_warning(why);
    fprintf(stderr, "[ModLoader] '%s': unknown formation \"%s\". Known: ",
            pack, name);
    for (int i = 0; i < issd_formation_count(); i++)
        fprintf(stderr, "%s\"%s\"", i ? ", " : "", issd_formation_at(i)->name);
    fprintf(stderr, ".\n");
}

/* The label only names the shape; the positions and roles are the shape. A
 * pack that lists its players' positions differently from the formation it
 * asked for gets a warning rather than a silent correction, because which of
 * the two is wrong is the author's call. */
static void warn_position_mismatch(const IssdModTeam *team,
                                   const IssdFormation *f, int n) {
    int want[3] = {0, 0, 0};   /* defenders, midfielders, forwards */
    for (int i = 0; i < ISSD_FORMATION_SLOTS; i++) {
        uint8_t r = f->slots[i].role;
        if (r == ISSD_ROLE_DEFENDER || r == ISSD_ROLE_DEFENDER_ATTACK) want[0]++;
        else if (r == ISSD_ROLE_FORWARD) want[2]++;
        else want[1]++;
    }
    int have[3] = {0, 0, 0};
    const int outfield = n < 11 ? n : 11;
    for (int p = 1; p < outfield; p++) {   /* slot 0 is the keeper */
        char c = team->players[p].position[0];
        if (c == 'D') have[0]++;
        else if (c == 'F') have[2]++;
        else have[1]++;
    }
    if (outfield == 11 &&
        (have[0] != want[0] || have[1] != want[1] || have[2] != want[2]))
        fprintf(stderr,
                "[ModLoader] team %u '%s': formation \"%s\" lines up %d-%d-%d "
                "but the first eleven are listed %d-%d-%d. The pitch follows "
                "the formation; the squad list follows the positions.\n",
                team->team_id, team->name, f->name,
                want[0], want[1], want[2], have[0], have[1], have[2]);
}

/* Write a team's shape. Returns true when the record was rewritten. */
static bool patch_formation(uint8_t *rom, size_t rom_size,
                            const char *pack_name, const IssdModTeam *team,
                            int player_count) {
    if (!team->formation[0]) return false;

    const IssdFormation *base = issd_formation_find(team->formation);
    if (!base) { warn_unknown_formation(pack_name, team->formation); return false; }

    IssdFormation f;
    if (!issd_formation_apply_tactics(&f, base, team->tactics))
        fprintf(stderr,
                "[ModLoader] '%s': unknown tactics \"%s\" (attacking, balanced "
                "or defensive). Using the formation as authored.\n",
                pack_name, team->tactics);

    const size_t off = formation_record_offset(rom, team->team_id);
    if (!off || off + ROM_FORMATION_RECORD_BYTES > rom_size) {
        fprintf(stderr,
                "[ModLoader] '%s': team %u's formation record is outside the "
                "cartridge image. Leaving its shape alone.\n",
                pack_name, team->team_id);
        return false;
    }

    rom[off] = f.label;
    for (int i = 0; i < ISSD_FORMATION_SLOTS; i++) {
        rom[off + 1 + (size_t)i * 2] = (uint8_t)f.slots[i].depth;
        rom[off + 2 + (size_t)i * 2] = (uint8_t)f.slots[i].width;
        rom[off + 21 + (size_t)i]    = f.slots[i].role;
    }

    warn_position_mismatch(team, &f, player_count);
    printf("[ModLoader]   shape \"%s\"%s%s, shown as %s\n", f.name,
           team->tactics[0] ? " / " : "", team->tactics,
           issd_formation_label_text(f.label));
    return true;
}

/* Switching packs at runtime has to start from the untouched cartridge:
 * patches are destructive, so applying a second pack over the first would
 * leave whichever fields the second does not mention still holding the
 * first one's values. A pristine copy is kept for that. */
static uint8_t *s_live;
static uint8_t *s_pristine;
static size_t   s_size;

int issd_mod_cell_team(int cell) {
    if (!s_live || cell < 0 || cell >= ROM_CELLS) return -1;
    if (ROM_CELL_TABLE + (size_t)cell >= s_size) return -1;
    return s_live[ROM_CELL_TABLE + cell] / 2;
}

int issd_mod_team_cell(int team) {
    for (int cell = 0; cell < ROM_CELLS; cell++)
        if (issd_mod_cell_team(cell) == team) return cell;
    return -1;
}

void issd_mod_rom_set_image(uint8_t *rom, size_t rom_size) {
  s_live = rom; s_size = rom_size;
  free(s_pristine);
  s_pristine = (uint8_t *)malloc(rom_size);
  if (s_pristine) memcpy(s_pristine, rom, rom_size);
}

bool issd_mod_copy_applied_rom(uint8_t *destination, size_t size) {
  if (!destination || !s_live || size != s_size) return false;
  if (destination != s_live) memcpy(destination, s_live, size);
  return true;
}

int issd_mod_reapply(void) {
  if (!s_live || !s_pristine) return 0;
  /* Counts describe the stack as it is now, not as it was before the
   * player changed it, so they start from zero every time. */
  issd_mod_result_reset();
  memcpy(s_live, s_pristine, s_size);      /* back to vanilla first */
  return issd_mod_apply_to_rom(s_live, s_size);
}

int issd_mod_apply_to_rom(uint8_t *rom, size_t rom_size) {
    if (!rom) return 0;

    const size_t name_end = ROM_NAME_BASE +
        (size_t)ROM_TEAMS * ROM_PLAYERS_PER_TEAM * ROM_NAME_BYTES;
    const size_t attr_end = ROM_ATTR_BASE +
        (size_t)ROM_TEAMS * ROM_PLAYERS_PER_TEAM * ROM_ATTR_BYTES;
    if (rom_size < name_end || rom_size < attr_end) {
        bool wants_issd_tables = false;
        int active_packs = 0;
        for (int slot = 0; ; slot++) {
            const int pi = issd_mod_pack_at_order(slot);
            if (pi < 0) break;
            const IssdModPack *p = issd_mod_get_pack(pi);
            if (!p) continue;
            active_packs++;
            if (p->team_count > 0 || p->stadium_count > 0 ||
                p->stadium_slots > 0 || p->unlock_bonus_teams)
                wants_issd_tables = true;
        }
        issd_mod_result_mutable()->packs_applied = active_packs;
        if (wants_issd_tables) {
            fprintf(stderr,
                    "[ModLoader] ROM is %zu bytes, too small to hold the roster "
                    "tables (need %zu). Not patching.\n",
                    rom_size, attr_end > name_end ? attr_end : name_end);
        }
        return 0;
    }

    int players_patched = 0, teams_patched = 0, formations_patched = 0;
    int stadiums_patched = 0, kits_patched = 0, tone1_patched = 0;
    int heads_patched = 0, keepers_patched = 0;
    /* Tone-1 records share the free run at the end of bank $89. The cursor
     * starts at its base on every apply so re-applying the same stack is
     * deterministic rather than walking further each time. */
    size_t tone1_cursor = ROM_TONE1_FREE_BASE;

    /* Expansion rewrites code and moves tables, so it happens once, before
     * any pack writes a stadium. The largest ask across the stack wins:
     * packs that only replace a stadium do not care how many there are. */
    {
        unsigned want = ROM_STADIUMS;
        for (int slot = 0; ; slot++) {
            const int pi = issd_mod_pack_at_order(slot);
            if (pi < 0) break;
            const IssdModPack *p = issd_mod_get_pack(pi);
            if (p && (unsigned)p->stadium_slots > want)
                want = (unsigned)p->stadium_slots;
        }
        expand_stadiums(rom, rom_size, want);
    }

    if (issd_mod_wants_bonus_teams()) unlock_bonus_teams(rom, rom_size);

    /* Adding teams rewrites the cartridge's code, so like the stadium
     * expansion it happens once, before any pack writes a squad. Slots go
     * out in stack order, which is the order the Mods page shows. */
    int added_wanted = issd_mod_added_team_count();
    if (added_wanted > ISSD_MAX_ADDED_TEAMS) {
        char why[112];
        snprintf(why, sizeof why, "%d teams added; only %d slots exist",
                 added_wanted, ISSD_MAX_ADDED_TEAMS);
        issd_mod_result_note_warning(why);
        added_wanted = ISSD_MAX_ADDED_TEAMS;
    }
    const int added_open = open_added_slots(rom, rom_size, added_wanted);
    int next_slot = ROM_STOCK_TEAMS;

    /* Which pack last wrote each team, so an overlap can be named rather
     * than silently resolved. Stacking two packs that both rewrite Mexico
     * is legal - the later one wins - but it is almost never intended. */
    const char *owner[ROM_TEAMS];
    memset(owner, 0, sizeof owner);

    /* In stack order, not scan order: the pack enabled last wins. */
    for (int slot = 0; ; slot++) {
        const int pi = issd_mod_pack_at_order(slot);
        if (pi < 0) break;
        IssdModPack *pack = issd_mod_get_pack(pi);
        if (!pack) continue;
        issd_mod_result_mutable()->packs_applied++;

        for (int ti = 0; ti < pack->team_count; ti++) {
            IssdModTeam *team = &pack->teams[ti];

            /* An added team takes the next opened slot. It is resolved
             * here rather than at load time because the stack decides the
             * order, and the stack can change without reloading. */
            team->assigned_slot = -1;
            if (team->new_team) {
                if (next_slot >= ROM_STOCK_TEAMS + added_open) {
                    char why[112];
                    snprintf(why, sizeof why, "%s: no slot left to add '%s'",
                             pack->name, team->name);
                    issd_mod_result_note_warning(why);
                    continue;
                }
                team->assigned_slot = next_slot++;
                team->team_id = (uint8_t)team->assigned_slot;
                /* The cells an added team can have are the seventh
                 * group's, so one of the all-star sides gives its up.
                 * Say which: silently losing ALL STAR is the kind of
                 * thing a modder finds out about from a player. */
                const char *gave = issd_mod_rom_team_name(team->assigned_slot);
                printf("[ModLoader] Added team '%s' as slot %d%s%s%s.\n",
                       team->name, team->assigned_slot,
                       gave ? ", in place of " : "", gave ? gave : "",
                       gave ? " on the select screen" : "");
                if (gave) {
                    char why[112];
                    snprintf(why, sizeof why,
                             "%s: '%s' takes %s's cell",
                             pack->name, team->name, gave);
                    issd_mod_result_note_warning(why);
                }
            }

            if (team->team_id >= ROM_TEAMS) {
                char why[96];
                snprintf(why, sizeof why, "%s: team %u does not exist",
                         pack->name, team->team_id);
                issd_mod_result_note_warning(why);
                fprintf(stderr,
                        "[ModLoader] '%s': team_id %u is out of range. The "
                        "select screen holds %d teams. To add one rather "
                        "than replace it, say \"new_team\": true and leave "
                        "team_id out.\n",
                        pack->name, team->team_id, ROM_TEAMS);
                continue;
            }
            if (owner[team->team_id]) {
                char why[96];
                snprintf(why, sizeof why, "%s overrides %s on team %u",
                         pack->name, owner[team->team_id], team->team_id);
                issd_mod_result_note_warning(why);
                fprintf(stderr, "[ModLoader] %s.\n", why);
            }
            owner[team->team_id] = pack->name;

            int n = team->player_count;
            if (n > ROM_PLAYERS_PER_TEAM) {
                fprintf(stderr,
                        "[ModLoader] '%s': team %u lists %d players; only the "
                        "first %d fit the cartridge's squad slots.\n",
                        pack->name, team->team_id, n, ROM_PLAYERS_PER_TEAM);
                issd_mod_result_note_warning("squad longer than 20");
                n = ROM_PLAYERS_PER_TEAM;
            }

            /* Names run out at 36. The last six squads are assembled from
             * their group at kick-off - there is no roster behind them to
             * write to, and the eight bytes per player past the table
             * belong to something else. Ratings and shape are real for all
             * of them, so those still go in. */
            const bool has_roster = team->team_id < ROM_STOCK_TEAMS ||
                                    team->assigned_slot >= 0;
            /* An added team's names live in the block opened for it, not
             * in the cartridge's own table - that table has 36 squads in
             * it and whatever follows is not a 37th. */
            const size_t roster_base =
                team->assigned_slot >= 0
                    ? ROM_ADDED_ROSTERS +
                          (size_t)(team->assigned_slot - ROM_STOCK_TEAMS) *
                              ROM_ROSTER_BYTES
                    : ROM_NAME_BASE +
                          (size_t)team->team_id * ROM_PLAYERS_PER_TEAM *
                              ROM_NAME_BYTES;
            if (!has_roster && n > 0) {
                char why[112];
                snprintf(why, sizeof why,
                         "%s: team %u picks its players, so names are ignored",
                         pack->name, team->team_id);
                issd_mod_result_note_warning(why);
                fprintf(stderr,
                        "[ModLoader] '%s': team %u is an all-star side - the game "
                        "takes its twenty players from its own group at kick-off, "
                        "so the names in this pack cannot reach it. Ratings, "
                        "shape and strip still apply.\n", pack->name, team->team_id);
            }

            const size_t slot = (size_t)team->team_id * ROM_PLAYERS_PER_TEAM;
            for (int p = 0; p < n; p++) {
                if (has_roster)
                    patch_name(rom, roster_base + (size_t)p * ROM_NAME_BYTES,
                               team->players[p].name);
                patch_attributes(rom, ROM_ATTR_BASE + (slot + p) * ROM_ATTR_BYTES,
                                 &team->players[p]);
                players_patched++;
            }
            teams_patched++;
            /* A team entry may carry no players at all: "leave this squad
             * alone, just change how it lines up" is a reasonable thing for a
             * pack to say, and reporting it as zero players patched reads as
             * a failure when nothing failed. */
            if (n > 0)
                printf("[ModLoader] Patched team %u '%s' (%d players)\n",
                       team->team_id, team->name, n);
            else
                printf("[ModLoader] Team %u '%s': squad left as it is\n",
                       team->team_id, team->name);
            if (patch_formation(rom, rom_size, pack->name, team, n))
                formations_patched++;
            /* After the strip, so a pattern the pack names beats `stripes`. */
            if (team->stripes && team->shirt_pattern != ISSD_SHIRT_PATTERN_KEEP) {
                char why[112];
                snprintf(why, sizeof why,
                         "%s: team %u gives both stripes and shirt_pattern; "
                         "shirt_pattern wins", pack->name, team->team_id);
                issd_mod_result_note_warning(why);
            }
            if (patch_kit(rom, rom_size, pack->name, team)) {
                kits_patched++;
                /* The keeper record is a separate palette behind its own
                 * table, so the strip write above never reaches it. It is
                 * painted only when the outfield kit was, or a refused kit
                 * would leave the same team with two complexions. Tone 1
                 * has no keeper counterpart, so only tone 0 is followed. */
                if (team->skin_rgb[0] &&
                    patch_keeper_skin(rom, rom_size, pack->name, team))
                    keepers_patched++;
            }
            patch_shirt_pattern(rom, rom_size, pack->name, team);
            patch_pattern_colours(rom, rom_size, pack->name, team);
            /* Tone 1 and the select-screen heads are not part of the kit
             * record, so both are reached by the team's table slot - the
             * stock id, or the slot an added team was just handed. */
            {
                const int table_slot = team->assigned_slot >= 0
                                           ? team->assigned_slot
                                           : (int)team->team_id;
                if (patch_tone1(rom, rom_size, pack->name, team, table_slot,
                                &tone1_cursor))
                    tone1_patched++;
                if (patch_heads(rom, rom_size, pack->name, team, table_slot))
                    heads_patched++;
            }
        }

        for (int si = 0; si < pack->stadium_count; si++)
            if (patch_stadium(rom, rom_size, pack->name, &pack->stadiums[si]))
                stadiums_patched++;
    }

    if (players_patched)
        printf("[ModLoader] Applied %d player(s) across %d team(s) to the "
               "cartridge image.\n", players_patched, teams_patched);
    if (formations_patched)
        printf("[ModLoader] Reshaped %d team(s).\n", formations_patched);

    if (kits_patched)
        printf("[ModLoader] Repainted %d strip(s).\n", kits_patched);

    if (keepers_patched)
        printf("[ModLoader] Gave %d team(s)' keepers the team skin.\n",
               keepers_patched);

    if (tone1_patched)
        printf("[ModLoader] Wrote alternate skin and hair for %d team(s).\n",
               tone1_patched);

    if (heads_patched)
        printf("[ModLoader] Select-screen heads follow the new skin for %d "
               "team(s).\n", heads_patched);

    if (stadiums_patched)
        printf("[ModLoader] Rebuilt %d stadium(s).\n", stadiums_patched);

    IssdModResult *r = issd_mod_result_mutable();
    r->stadiums_patched = stadiums_patched;
    r->teams_patched = teams_patched;
    r->players_patched = players_patched;
    r->formations_patched = formations_patched;
    return players_patched;
}
