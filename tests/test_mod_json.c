/* A mod pack is JSON, and has to behave like it.
 *
 * The loader used to match one "key": value per line and infer structure from
 * which key it saw last. Ordinary JSON broke it in ways that never announced
 * themselves: a team object listing "name" before "team_id" put the team's
 * name on the pack and the player's name on the team, and a file printed
 * without indentation produced nothing at all. Both loaded "successfully".
 *
 * These are the shapes a generator emits without thinking about it.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "issd_mod.h"

uint8_t g_ram[0x20000];

static const IssdModPack *load(const char *dir, const char *name,
                               const char *json) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs(json, f);
    fclose(f);

    issd_mod_init();
    const int i = issd_mod_load_pack(path);
    return i < 0 ? NULL : issd_mod_get_pack(i);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";

    /* --- key order is not structure ----------------------------------- */
    const IssdModPack *p = load(dir, "order.json",
        "{\n"
        "  \"name\": \"Ordered\",\n"
        "  \"teams\": [\n"
        "    {\n"
        "      \"name\": \"Brazil\",\n"
        "      \"players\": [\n"
        "        { \"name\": \"PELE\", \"position\": \"FW\", \"shirt_number\": 10 }\n"
        "      ],\n"
        "      \"formation\": \"4-2-3-1\",\n"
        "      \"team_id\": 30\n"
        "    }\n"
        "  ]\n"
        "}\n");
    assert(p);
    assert(strcmp(p->name, "Ordered") == 0);
    assert(p->team_count == 1);
    assert(p->teams[0].team_id == 30);
    assert(strcmp(p->teams[0].name, "Brazil") == 0);
    assert(strcmp(p->teams[0].formation, "4-2-3-1") == 0);
    assert(p->teams[0].player_count == 1);
    assert(strcmp(p->teams[0].players[0].name, "PELE") == 0);
    assert(p->teams[0].players[0].shirt_number == 10);

    /* --- whitespace is not structure ---------------------------------- */
    p = load(dir, "compact.json",
        "{\"name\":\"Compact\",\"teams\":[{\"team_id\":31,\"name\":\"Argentina\","
        "\"players\":[{\"shirt_number\":9,\"name\":\"BATI\",\"speed\":90}]}]}");
    assert(p);
    assert(p->team_count == 1 && p->teams[0].team_id == 31);
    assert(p->teams[0].player_count == 1);
    assert(p->teams[0].players[0].attributes.speed == 90);

    /* --- unknown keys are for editors, and must not derail parsing ----- */
    p = load(dir, "extra.json",
        "{\n"
        "  \"name\": \"Extra\",\n"
        "  \"editor\": { \"grid\": true, \"palette\": [1, 2, 3] },\n"
        "  \"teams\": [\n"
        "    { \"team_id\": 32, \"kits\": { \"home\": \"#FF0000\" },\n"
        "      \"players\": [ { \"shirt_number\": 1, \"height\": 182,\n"
        "                      \"notes\": null, \"name\": \"KEEPER\" } ] }\n"
        "  ]\n"
        "}\n");
    assert(p);
    assert(p->team_count == 1 && p->teams[0].team_id == 32);
    assert(strcmp(p->teams[0].players[0].name, "KEEPER") == 0);

    /* --- a team with no team_id is dropped, not applied to team 0 ------ */
    p = load(dir, "noid.json",
        "{ \"name\": \"NoId\", \"teams\": [ { \"name\": \"Nowhere\" } ] }");
    assert(p);
    assert(p->team_count == 0 && "a team without an id must not become team 0");
    assert(issd_mod_last_result()->errors > 0);

    /* --- malformed JSON is refused, with a line number ----------------- */
    assert(load(dir, "broken.json",
                "{\n  \"name\": \"Broken\",\n  \"teams\": [ {  \n") == NULL);
    assert(issd_mod_last_result()->errors > 0);
    assert(strstr(issd_mod_last_result()->detail, "line") != NULL);

    /* --- escapes, and comments packs have always been written with ----- */
    p = load(dir, "esc.json",
        "{\n"
        "  // which cup this is\n"
        "  \"name\": \"Say \\\"hi\\\"\",\n"
        "  /* the only team */\n"
        "  \"teams\": [ { \"team_id\": 33 } ]\n"
        "}\n");
    assert(p);
    assert(strcmp(p->name, "Say \"hi\"") == 0);
    assert(p->team_count == 1 && p->teams[0].team_id == 33);

    /* --- a squad longer than the cartridge holds is truncated, not a
     *     buffer overrun ----------------------------------------------- */
    {
        char json[4096];
        int n = snprintf(json, sizeof json,
                         "{\"name\":\"Big\",\"teams\":[{\"team_id\":0,\"players\":[");
        for (int i = 0; i < 40; i++)
            n += snprintf(json + n, sizeof json - n, "%s{\"shirt_number\":%d}",
                          i ? "," : "", i + 1);
        snprintf(json + n, sizeof json - n, "]}]}");
        p = load(dir, "big.json", json);
        assert(p);
        assert(p->teams[0].player_count == ISSD_MAX_PLAYERS_PER_TEAM);
    }

    /* --- skin tones ---------------------------------------------------
     *
     * A team names up to two skin/hair tones. The cartridge already keeps
     * two per team - the one baked into its kit record, and the alternate
     * a player's skin_tone nibble selects - so the pack data has the same
     * shape: the colours are written as colours and stored with the high
     * byte set, exactly as the kit colours above. */
    p = load(dir, "tones.json",
        "{\"name\":\"Tones\",\"teams\":[{\"team_id\":34,\"skin_tones\":["
        "{\"skin\":\"#EAC086\",\"hair\":\"#3A2A1A\"},"
        "{\"skin\":\"#6B4226\",\"hair\":\"#101010\"}]}]}");
    assert(p && p->team_count == 1);
    assert(p->teams[0].skin_rgb[0] == 0xFFEAC086u);
    assert(p->teams[0].hair_rgb[0] == 0xFF3A2A1Au);
    assert(p->teams[0].skin_rgb[1] == 0xFF6B4226u);
    assert(p->teams[0].hair_rgb[1] == 0xFF101010u);

    /* A team that says nothing keeps the cartridge's own tones; 0 is
     * what every writer already tests for "not given". */
    p = load(dir, "notones.json",
        "{\"name\":\"NoTones\",\"teams\":[{\"team_id\":34}]}");
    assert(p && p->team_count == 1);
    assert(p->teams[0].skin_rgb[0] == 0 && p->teams[0].skin_rgb[1] == 0);
    assert(p->teams[0].hair_rgb[0] == 0 && p->teams[0].hair_rgb[1] == 0);

    /* Black is a colour a team can ask for, not an absent key. */
    p = load(dir, "blacktone.json",
        "{\"name\":\"BlackTone\",\"teams\":[{\"team_id\":34,"
        "\"skin_tones\":[{\"skin\":\"#000000\"}]}]}");
    assert(p && p->team_count == 1);
    assert(p->teams[0].skin_rgb[0] == 0xFF000000u &&
           "black must not read as unset");
    assert(p->teams[0].hair_rgb[0] == 0 && "an omitted part is left alone");

    /* A third tone is past the two the cartridge offers, and is read past
     * the way a twenty-first player is: skipped, not an error. */
    p = load(dir, "threetones.json",
        "{\"name\":\"ThreeTones\",\"teams\":[{\"team_id\":34,\"skin_tones\":["
        "{\"skin\":\"#111111\"},{\"skin\":\"#222222\"},"
        "{\"skin\":\"#333333\"}]}]}");
    assert(p && p->team_count == 1);
    assert(p->teams[0].skin_rgb[1] == 0xFF222222u &&
           "only the first two tones are kept");

    /* --- an empty teams array is honest, not a crash ------------------- */
    p = load(dir, "empty.json", "{ \"name\": \"Empty\", \"teams\": [] }");
    assert(p && p->team_count == 0);

    /* --- kits, plates and photographs --------------------------------
     *
     * A colour is written the way everyone writes colours, with or
     * without the hash and in either case. The high byte is set on
     * anything valid so that black - a perfectly ordinary kit colour -
     * does not read as 'not given'. */
    p = load(dir, "kit.json", "{\"name\":\"Kit\",\"teams\":[{\"team_id\":35,\"plate_name\":\"CHIVAS\",\"photo\":\"chivas/team.bmp\",\"shirt\":\"#C8102E\",\"shorts\":\"123A6B\",\"socks\":\"#ffffff\",\"kit_record\":27}]}");
    assert(p && p->team_count == 1);
    assert(strcmp(p->teams[0].plate_name, "CHIVAS") == 0);
    assert(strcmp(p->teams[0].photo, "chivas/team.bmp") == 0);
    assert(p->teams[0].shirt_rgb  == 0xFFC8102Eu);
    assert(p->teams[0].shorts_rgb == 0xFF123A6Bu && "the hash is optional");
    assert(p->teams[0].socks_rgb  == 0xFFFFFFFFu && "lower case reads too");
    assert(p->teams[0].kit_record == 27);

    p = load(dir, "awaykit.json", "{\"name\":\"AwayKit\",\"teams\":[{\"team_id\":35,\"shirt\":\"#C8102E\",\"away_shirt\":\"#FFFFFF\",\"away_shorts\":\"123a6b\",\"away_socks\":\"#000000\"}]}");
    assert(p && p->team_count == 1);
    assert(p->teams[0].away_shirt_rgb == 0xFFFFFFFFu);
    assert(p->teams[0].away_shorts_rgb == 0xFF123A6Bu && "bare hex reads too");
    assert(p->teams[0].away_socks_rgb == 0xFF000000u && "black is not 'not given'");
    assert(p->teams[0].shirt_rgb == 0xFFC8102Eu);

    /* Anything that is not six hex digits leaves the part alone rather
     * than painting a team some arbitrary colour. */
    p = load(dir, "pattern.json", "{\"name\":\"Pat\",\"teams\":[{\"team_id\":1,\"shirt_pattern\":\"none\"},{\"team_id\":2,\"shirt_pattern\":\"stripes\"},{\"team_id\":3,\"shirt_pattern\":31},{\"team_id\":4,\"shirt_pattern\":99},{\"team_id\":5,\"shirt_pattern\":\"hoops\"}]}");
    assert(p && p->team_count == 5);
    assert(p->teams[0].shirt_pattern == ISSD_SHIRT_PATTERN_NONE);
    assert(p->teams[1].shirt_pattern == ISSD_SHIRT_PATTERN_STRIPES);
    assert(p->teams[2].shirt_pattern == ISSD_SHIRT_PATTERN_LIKE_TEAM &&
           p->teams[2].shirt_pattern_team == 31);
    assert(p->teams[3].shirt_pattern == ISSD_SHIRT_PATTERN_KEEP && "no such team");
    assert(p->teams[4].shirt_pattern == ISSD_SHIRT_PATTERN_KEEP && "unknown name");
    p = load(dir, "detail.json", "{\"name\":\"Det\",\"teams\":[{\"team_id\":1,\"pattern_colour_13\":\"#112233\",\"pattern_colour_15\":\"#FF0000\",\"pattern_colour_12\":\"#00FF00\"},{\"team_id\":2,\"pattern_colour_14\":\"oops\"}]}");
    assert(p && p->team_count == 2);
    assert((p->teams[0].pattern_colour_rgb[0] & 0xFFFFFFu) == 0x00FF00u && "12");
    assert((p->teams[0].pattern_colour_rgb[1] & 0xFFFFFFu) == 0x112233u && "13");
    assert(!p->teams[0].pattern_colour_rgb[2] && "14 not given");
    assert((p->teams[0].pattern_colour_rgb[3] & 0xFFFFFFu) == 0xFF0000u && "15");
    assert(!p->teams[1].pattern_colour_rgb[2] && "a mistyped colour is ignored");

    p = load(dir, "badkit.json", "{\"name\":\"BadKit\",\"teams\":[{\"team_id\":35,\"shirt\":\"red\",\"shorts\":\"#12\",\"socks\":12345}]}");
    assert(p && p->team_count == 1);
    assert(p->teams[0].shirt_rgb == 0 && p->teams[0].shorts_rgb == 0);
    assert(p->teams[0].socks_rgb == 0);
    assert(p->teams[0].kit_record == -1 && "unset means use the table");

    puts("mod json tests passed");
    return 0;
}
