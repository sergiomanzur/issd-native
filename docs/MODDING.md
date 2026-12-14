# Modding ISSD Native

Current limits and feature status are summarized in
[Supported features](SUPPORTED_FEATURES.md). Older reverse-engineering
assumptions are not hardware or whole-campaign certification; see
[Acceptance checks](ACCEPTANCE_TESTS.md) for outstanding validation.

A mod is a file you drop into `mods/`. Nothing is compiled, nothing is
patched on disk, and the cartridge you supply is never modified: packs are
applied to a copy of it in memory each time the game starts.

There are three kinds:

| Kind | What it is | What it changes |
|---|---|---|
| **Roster pack** | one `.json` file (and any images beside it) | player names, stats, appearance, formations, tactics, kit colours, the select screen's name plate and squad photograph, stadiums |
| **Tile pack** | a folder of `.bmp` files | the background graphics, at higher resolution |
| **Cartridge pack** | one `.json` file plus a patch or image beside it | the whole cartridge, for playing a complete ROM hack |

```text
ISSDNative/
  ISSDNative.exe
  mods/
    world_cup_2026_mexico.json      <- a roster pack
    chivas_guadalajara.json         <- another one
    chivas_guadalajara/             <- images it names
      team_photo.bmp
    title_screen_hd/                <- a tile pack
      0a3f19c4b7e25d80.bmp
      ...
    world_cup_2026/                 <- a cartridge pack's patch
      world_cup_2026.ips
```

---

## 1. Turning mods on

Open the pause menu, choose **Mods...**, and tick what you want.

```text
                  MODS
  -- TEAMS, STATS, FORMATIONS --
 >[ ] All-Star Legends
  [x] Formation Showcase
  [ ] FIFA World Cup 2026
  [x] World Cup 2026 - Mexico
  -- HD TILES --
  [x] title_screen_hd
  SAVE & RESTART (apply)
  Back

  Applied cleanly
  2p 20plr 7frm 397tile
```

Then choose **SAVE & RESTART**. Roster packs are applied to the cartridge
image before the engine boots and the game caches squads as a match loads,
so they cannot take effect part way through a session. The restart is what
applies them.

Tile packs are only images and take effect the moment you tick them.

The two lines at the bottom are the result of the last apply, and the same
message appears over the game for a few seconds after a restart:

| Message | Meaning |
|---|---|
| `Applied cleanly` | every enabled pack was used in full |
| `Applied, 2 warnings` | it worked, but something was ignored - see below |
| `1 PACK FAILED` | a pack could not be used at all; the next line names it |
| `Vanilla - nothing enabled` | no mods are on |

The counts are packs, players, formations and tiles.

---

## 2. Mods stack

Any number of packs can be on at once, and they are applied **top to
bottom in the order the list shows**. Where two packs change the same
thing, the later one wins.

Ticking a pack puts it at the bottom of the stack, so if you want one to
win, untick it and tick it again.

Overlaps are reported rather than silently resolved:

```text
[ModLoader] Formation Showcase overrides World Cup 2026 - Mexico on team 33.
```

That is a warning, not an error - stacking a roster pack under a formation
pack is a perfectly good way to work. It is there so you know which one you
are actually seeing.

Because packs stack, the most useful ones are **small and single-purpose**:
a squad pack, a formation pack, a tile pack. A pack that changes everything
cannot be combined with anything.

The enabled set is saved as `active_mod_packs` and `hd_texture_packs` in
the config file, as `|` separated lists in apply order. You can edit those
by hand if you prefer.

---

## 2a. The editor

There is a visual editor for all of this:

```
tools/mod_studio/dist/ISSDModStudio.exe      built
python tools/mod_studio_launch.py            from source
python tools/build_mod_studio.py             rebuild the .exe
```

It reads and writes the same `.json` files this guide describes, so the
two are interchangeable - edit a pack by hand, open it in the editor, and
back again. **Check pack** runs the same rules `tools/validate_mod.py`
does.

### Starting from what is already there

**Import from cartridge** reads your own dump and brings teams and grounds
in as they are: twenty names each, their positions, appearance and
ratings, the shape the team plays and the colours it wears.
Open Mexico, change two players, save. A team pane in *replace* mode also
has a **Load this team from the cartridge** button for one at a time.

An import that is saved and applied unchanged leaves the game exactly as
it was - all 720 players written back produce byte-identical squads in
memory, which is the test that keeps it honest.

It is worth a look even if you prefer a text editor, for three things it
draws that a file cannot show you: the strip in the shades the cartridge
will really store, the formation as a shape, and - the one that catches
everybody - the band each rating quantises into. See
`tools/mod_studio/README.md`.

The rest of this guide is the file format, which is what the editor
writes.

---

## 3. Your first pack

Save this as `mods/my_first_mod.json` and restart with it ticked:

```json
{
  "name": "My First Mod",
  "author": "you",
  "version": "1.0.0",
  "description": "Renames one Brazilian.",
  "teams": [
    {
      "team_id": 30,
      "name": "Brazil",
      "players": [
        {
          "shirt_number": 10,
          "name": "PELE",
          "position": "FW",
          "acceleration": 95,
          "speed": 92,
          "shooting": 99,
          "technique": 99,
          "balance": 88,
          "intelligence": 99,
          "dribbling": 99,
          "jumping": 85,
          "stamina": 90,
          "goalkeeping": 10
        }
      ]
    }
  ]
}
```

That replaces **squad slot 0** of team 30 - the goalkeeper - with a forward
called PELE. Which is the first thing worth understanding.

---

## 4. Slots, not players

Every team has exactly **20 squad slots**, and a pack fills them in the
order it lists players. The first player in your `players` array becomes
slot 0, the second slot 1, and so on. `shirt_number` is a label; it does
not choose the slot.

The slots mean something:

| Slot | Who it is |
|---|---|
| 0 | goalkeeper |
| 1-10 | the rest of the starting eleven, in formation order |
| 11 | reserve goalkeeper |
| 12-19 | outfield substitutes |

So list your keeper first, then your back line, then midfield, then
forwards. If you list fewer than 20, the rest of the squad is left as the
cartridge has it. More than 20 and the extras are ignored, with a warning.

A pack can **replace** one of the 36, or **add** up to six more.

### Replacing

Name the `team_id` and the team is taken over completely - squad, shape,
strip, name plate and squad photograph. That is how a World Cup pack is
built: the countries are already there and only need rewriting.

### Adding

```json
  { "new_team": true, "name": "Chivas de Guadalajara", "players": [ ... ] }
```

No `team_id`: the pack is given one of six slots and told which in the log.
Nothing is replaced - all 36 countries stay exactly as they are.

`mods/chivas_guadalajara.json` is the worked example. It adds a 37th team
with its own squad, a 4-3-3, the red-and-white strip, a name plate and a
squad photograph, and touches no existing team.

The six slots are the seventh group the cartridge hides - ALL STAR,
EUROSTAR A and B, ASIAN STAR, AFRICAN STAR, ALL AMERICAN STAR. Adding a
team switches that group on and turns its first cell into a real team;
add two and the first two cells become real, and so on. Cells you do not
take stay as they were, and the loader names the side whose cell each
added team took.

**They do come out of that group.** An eighth page would avoid it, and it
draws correctly with all six of its new teams selectable. Confirming one
still does not work: twenty tables the game indexes by team have been
relocated and there are more, some of which are shared pools that must not
be. `docs/REVERSE_ENGINEERING.md` has where it stands and what would
close it.

**They are not spare squads to begin with.** Each is assembled when the
match loads out of the group it belongs to - team 36+g takes twenty
players from the six rosters of group g, which is why ALL AMERICAN STAR
fields Brazil's keeper. `new_team` is what gives one a roster of its own,
written into free cartridge space.

So, if you would rather leave them as all-star sides and just adjust them,
name the `team_id` (36-41) and give **no** `players`:

| | |
|---|---|
| `players` | use `new_team` instead - listing them here is an error |
| attributes | applied; they are real and stored per team |
| `formation` / `tactics` | applied |
| `shirt` / `shorts` / `socks` | applied |
| `plate_name` / `photo` | applied |

A pack that only wants the group visible can still say
`"unlock_bonus_teams": true` without adding anything.

Team ids run 0 to 35 in the order the team select screen shows them,
six per group. Read off the screen one team at a time:

| id | team | id | team | id | team |
|---|---|---|---|---|---|
| 0 | Italy | 1 | Holland | 2 | England |
| 3 | Norway | 4 | Spain | 5 | Ireland |
| 6 | Portugal | 7 | Denmark | 8 | Germany |
| 9 | France | 10 | Belgium | 11 | Sweden |
| 12 | Romania | 13 | Bulgaria | 14 | Russia |
| 15 | Swiss | 16 | Greece | 17 | Croatia |
| 18 | Austria | 19 | Wales | 20 | Scotland |
| 21 | N. Ireland | 22 | The Czech Rep. | 23 | Poland |
| 24 | Japan | 25 | S. Korea | 26 | Turkey |
| 27 | Nigeria | 28 | Cameroon | 29 | Morocco |
| 30 | Brazil | 31 | Argentina | 32 | Columbia |
| 33 | Mexico | 34 | U.S.A | 35 | Uruguay |

The groups are, in the order the screen pages through them: 0-5 Europe 1,
6-11 Europe 2, 12-17 **Europe 4**, 18-23 **Europe 3**, 24-29 Asia-Africa,
30-35 N.S. America. Three and four really are that way round.

---

Current sources after v0.3.0-beta.1 also replace native big-name sprites and
flag objects in competition displays and the moving coin-toss introduction.
The replacement follows the game's active objects and sorted team identities;
it is clipped at the original viewport edges even in widened views. Names use
`plate_name`; flags use the existing `flag` file. This requires no new pack
schema. A missing flag leaves the original flag visible. These source fixes are
not included in the published beta yet.

## 5. Roster pack reference

A pack is ordinary JSON. Key order does not matter, whitespace does not
matter, and any key the game does not recognise is skipped - so a pack can
carry whatever an editor wants to keep alongside it. Line (`//`) and block
(`/* */`) comments are accepted too, which JSON does not strictly allow.

A file that will not parse is refused with a line number rather than
half-read.

### Pack

| Key | Type | Notes |
|---|---|---|
| `name` | text | What the menu shows. **Also the pack's identity** in the saved list, so changing it loses the tick. |
| `author` | text | |
| `version` | text | |
| `description` | text | |
| `teams` | array | one entry per team you are changing |

### Team

| Key | Type | Notes |
|---|---|---|
| `new_team` | true | **Adds** a team instead of replacing one. Leave `team_id` out; a slot is assigned and named in the log. Six are available. |
| `team_id` | 0-35, or 36-41 for an all-star side | Required unless `new_team` is set. A typo here is why a pack "loads but does nothing". |
| `name` | text | For your own reference and the log. |
| `plate_name` | text, 12 max | What the **select screen's name plate** and current-source native competition/pre-match big-name sprites should read. The cartridge's plates are graphics, one per team, so the host draws this one instead. Leave it out and the cartridge's own stands. |
| `photo` | filename | A 32-bit `.bmp` beside the pack, drawn over the **squad photograph**. Any size; it is sampled into the 96x72 the frame leaves. |
| `flag` | filename | A supported 32-bit `.bmp` beside the pack, used for select-screen/HUD flags and, in current sources, verified competition and moving pre-match flag sprites. Empty or unreadable artwork keeps the cartridge graphic. |
| `stripes` | boolean | Uses the original jersey-detail mapping for vertical shirt stripes. Not general sprite artwork replacement. |
| `shirt` | `"#RRGGBB"` | Shirt colour. The three shades the cartridge uses are derived from it. |
| `shorts` | `"#RRGGBB"` | Shorts colour. |
| `socks` | `"#RRGGBB"` | Sock colour. |
| `shirt_pattern` | `"none"`, `"stripes"`, or a team number 0-41 | The stripes, collar and trim laid over the shirt colour. `"none"` draws plain; `"stripes"` is the same as `stripes: true`; a number gives the team the design that team wears, so the cartridge's own designs are all reachable by naming who wears them. Wins over `stripes` when both are given. See section 6c. |
| `away_shirt`, `away_shorts`, `away_socks` | `"#RRGGBB"` | The change (away) strip. Give any of them and the team's own change palette is painted with these; leave all out and the change strip follows the home strip as before. A part left out wears the home colour. See section 6b. |
| `pattern_colour_12`, `pattern_colour_13`, `pattern_colour_14`, `pattern_colour_15` | `"#RRGGBB"` | The four colours a shirt design draws in (the "detail colours"). Each team has its own. They recolour the stripes or blocks of whatever `shirt_pattern` the team wears; they do not touch `shirt`, `shorts` or `socks`. See section 6c. |
| `kit_record` | 0-83 | Redirects the team's home and away strip to this palette before painting it. Use it to move a team onto another record - see section 6a. Needs a strip colour to take effect. |
| `skin_tones` | array | One or two `{ "skin": "#RRGGBB", "hair": "#RRGGBB" }` objects: the team's default tone and its alternate. A player's `skin_tone` picks between them. See section 6a. |
| `formation` | text | See section 6. Optional. |
| `tactics` | text | `attacking`, `balanced`, `defensive`. Optional. |
| `players` | array | Optional: leave it out to change only the shape. |

A pack may also carry a `stadiums` array alongside `teams`; see section 8.

### Player

| Key | Type | Notes |
|---|---|---|
| `shirt_number` | 1-99 | **Required.** Starts a player entry. |
| `name` | text | **8 characters**, A-Z a-z, space and a full stop. Longer names are cut; anything else becomes a space. Leading spaces are how the cartridge sits a name on screen - `" Pabi"` - and are kept. |
| `position` | `GK` `DF` `MF` `FW`, or 0-15 | The letters shown beside the name. The cartridge has six codes, not four: 3 and 5 sit between defence and midfield and between midfield and attack, and 51 of its 720 players have one. Write the number to keep one exactly. |
| `skin_tone` | 0-1 | Which of the team's two skins the player is drawn with: 0 the default, 1 the alternate. Both come from the team's `skin_tones`; a team without them keeps the cartridge's own pair. 2 selects the goalkeeper's palette and 3 the referee's, so neither is a skin tone an outfield player can wear. |
| `hair_style` | 0-15 | The low half of the appearance byte: a hair actor variant. 0 is the ordinary head; 1-13 select the alternatives the cartridge's own squads use, through its hair actor routines ($83:C903 and $83:CAD7). Outfield values are preserved. For `GK` or numeric position 1, this is always stored as 0, matching all 72 stock keepers; `skin_tone` is still preserved. |
| the ten attributes | 0-99 | see below |

### Attributes

- `acceleration` - how fast he reaches top speed
- `speed` - top speed
- `shooting` - shot power and accuracy
- `technique` - first touch, curve, volleys
- `balance` - resistance to being knocked off the ball
- `intelligence` - positioning, both attacking and defending
- `dribbling` - close control when turning
- `jumping` - heading reach
- `stamina` - how long he lasts
- `goalkeeping` - only meaningful in slot 0 and slot 11

Write these on the familiar 0-99 scale. **They are not stored that way.**
The cartridge holds each attribute in four bits, and across its own 720
players it only ever uses values 2 to 9 - so 0-99 is mapped onto that band,
eight steps wide.

Two consequences worth knowing before you author a squad:

- **Use the whole range.** Ratings all bunched in the 70s and 80s land on
  the same two or three steps and your whole squad plays identically. A
  world-class forward should be near 99 and his stamina when he is a poor
  defender should be near 20.
- **Differences smaller than about 12 points disappear.** 80 and 85 are the
  same player.

---

## 6. Formations and Tactics

A team's shape is not derived from its players' listed positions. The
cartridge keeps it in a record of its own, and a mod pack sets it with two
keys on the team:

```json
{
  "team_id": 33,
  "name": "Mexico",
  "formation": "4-2-3-1",
  "tactics": "attacking"
}
```

Both are optional. Leaving `formation` out keeps the team's original shape.
Names are matched with case and separators ignored, so `4-2-3-1`, `4231` and
`4 2 3 1` are the same formation.

### Available formations

| Name | Shape | Printed as |
|---|---|---|
| `4-4-2` | Flat back four, flat midfield four, two strikers | 4-4-2 |
| `4-4-2 diamond` | Back four, a holder, two wide, one behind the strikers | 4-4-2 |
| `4-3-3` | Back four, a midfield three, a front three | 4-3-3 |
| `4-2-3-1` | Two holding midfielders, three behind a lone striker | 4-5-1 |
| `4-1-4-1` | An anchor behind a midfield four, one striker | 4-5-1 |
| `4-5-1` | Back four, a flat five across midfield, one striker | 4-5-1 |
| `3-5-2` | Three at the back, wing backs, two strikers | 3-5-2 |
| `3-4-3` | Three at the back, four across, a front three | 3-4-3 |
| `3-4-2-1` | Three at the back, two shadow strikers behind a lone man | 3-4-3 |
| `5-3-2` | Five at the back, three in the middle, two up | 5-3-2 |
| `5-4-1` | Five at the back, four across, one striker | 5-4-1 |
| `4-2-4` | Back four, two in midfield, four forwards | 4-2-4 |
| `3-3-4` | Three at the back, three in the middle, four up | 3-3-4 |
| `2-3-5` | The pyramid. Two at the back and five forwards | 2-3-5 |

The **Printed as** column is what the team select screen shows. The screen
can only draw three numbers, so a four-band shape is labelled the way a
newspaper would have labelled it in 1995: a 4-2-3-1 reads as 4-5-1. What the
players actually do on the pitch follows the shape, not the label - the two
holding midfielders in a 4-2-3-1 really do sit behind the other three.

### Tactics

| Value | Effect |
|---|---|
| `attacking` | The whole side starts six units further up the pitch; full backs overlap and midfielders push on. |
| `balanced` (default) | The formation as authored. |
| `defensive` | The whole side sits six units deeper and nobody is given an attacking role. |

`strategy` is accepted as an alias for `tactics`.

Tactics never change how many players are in each line, so the printed label
stays true whichever preset is used.

### Seeing a formation in game

Pick the team, then from the pre-match menu choose **FORMATION CHANGE**.
That screen draws all eleven at their home positions across DF / MF / FW
bands, and highlights the label in its **TYPE OF FORMATION** list. A small
arrow beside a player marks an attacking role, so a side set to
`defensive` shows none at all.

`mods/formation_showcase.json` puts six different shapes on the six N.S.
America teams and changes no squads, so they can be stepped through
side by side.

### A team entry may change only the shape

A team needs no `players` list at all. Naming just `team_id` and
`formation` leaves the squad exactly as the cartridge has it and changes
only how it lines up.

### Squad order matters

A formation assigns positions by squad order, not by the `position` string.
Slot 0 in the `players` list is the goalkeeper, and players 1 to 10 fill the
formation's ten outfield slots in the order listed. For `4-2-3-1` that is:
four defenders, the two holding midfielders, the three behind the striker,
and the striker last.

If the `position` strings of the first eleven do not add up to the same
number of defenders, midfielders and forwards as the formation, the loader
says so on startup and carries on: the pitch follows the formation and the
squad list follows the positions, and which of the two is wrong is the
author's call.

### How this is stored

For anyone extending the tooling: `$8B:EF48` holds thirty-six 16-bit
pointers, one per team, into bank `$8B`. Each names a 31-byte record:

| Offset | Bytes | Meaning |
|---|---|---|
| `+0` | 1 | Label index, 0-15. The three-number string the team select screen prints. |
| `+1` | 20 | Ten `(depth, width)` signed byte pairs, one per outfield player in squad order. Negative depth is further up the pitch. |
| `+21` | 10 | Ten role bytes: 1 defender, 5 overlapping defender, 2 midfielder, 6 attacking midfielder, 3 forward. |

The label indices, all sixteen read off the screen one at a time, are:
`0` 4-5-1, `1` 4-4-2, `2` 4-3-3, `3` 4-2-4, `4` 3-5-2, `5` 3-4-3, `6` 3-3-4,
`7` 3-2-5, `8` 2-5-3, `9` 2-4-4, `10` 2-3-5, `11` 5-4-1, `12` 5-3-2,
`13` 5-2-3, `14` 1-5-4, `15` 1-4-5.

The label is independent of the record's own contents, so it has to be kept
consistent by hand. `tests/test_formation.c` asserts that every entry in the
library counts its roles the way its label claims.

---

## 6a. Strips, skin tones, plates and squad photographs

Four things carry a team's identity on screen, and each is reached a
different way; a later subsection turns a description of a player into the
palette he is drawn with.

### The strip

```json
  { "team_id": 35, "shirt": "#C8102E", "shorts": "#123A6B", "socks": "#FFFFFF" }
```

The cartridge keeps a seventeen-colour palette per kit: three shirt shades,
three shorts shades, two sock shades, a hair colour, a five-step skin ramp,
plus two constants at the end that every record shares. The hair and skin
are part of the record, so each record carries a pair; a pack sets them with
`skin_tones`. Give the colour you want and the shades are
derived from it the way the cartridge shades its own - the lit shade is your
colour, the others roughly three quarters and three fifths of it. Leave a
part out and it is not touched. `#RRGGBB`, with or without the hash, upper or
lower case.

Palette recoloring alone is flat per part. The mod loader also supports vertical
shirt stripes through the `stripes` field and the original jersey-detail
mapping; this does not provide arbitrary replacement sprite artwork.

**Naming a change strip.** By default a pack that gives a strip also points
the team's change strip at its home strip, so a replaced team does not keep
the displaced team's away colours. Add `away_shirt`, `away_shorts` or
`away_socks` and the loader instead leaves the change pointer alone and paints
the team's own change record, copying hair and skin from the home record so a
player does not change complexion between strips:

```json
  { "team_id": 35, "shirt": "#C8102E", "shorts": "#123A6B", "socks": "#FFFFFF",
    "away_shirt": "#FFFFFF", "away_shorts": "#C8102E", "away_socks": "#FFFFFF" }
```

A part left out wears the home colour. The change record is only painted when
it belongs to that team alone: if another team's home or change pointer names
it (for example a `kit_record` that landed on it), or an earlier pack already
pointed it at the home strip, the loader warns and leaves it alone rather than
recolour someone else. `stripes` is per team, so a striped home strip stripes
the change strip too.

**Shirt patterns.** Each team's players get their stripes, collar and trim
from a design the cartridge keeps in bank `$98`, chosen by a one-word entry in
a per-team table at `$81:CE8A`. A pack picks among the designs the cartridge
already has:

```json
  { "team_id": 35, "shirt": "#006847", "shirt_pattern": 31 }
```

`31` gives Uruguay the design Argentina wears. The retail cartridge holds 29
designs and a plain one, so the choice is by who wears them (team numbers are
in section 4):

| Design | Worn by |
|---|---|
| plain | England, Austria, Czech Rep., Uruguay |
| thin vertical lines (what `stripes` writes) | Argentina, Wales |
| the same lines in another colour slot | N. Ireland, U.S.A., EUROSTAR B |
| chequerboard | Croatia |
| horizontal band | Germany |
| horizontal bars | Turkey, AFRICAN STAR |
| shared collar and trim detail | Italy and Holland; Ireland and Scotland; Greece and Mexico; Swiss and Nigeria; Brazil and Colombia |
| their own design | every other team |

The descriptions come from the designs' graphics in the retail cartridge. A
a design draws in the wearing team's detail colours (see section 6c) and collar
and trim follow `shorts`, so the same one looks different on different teams.
`"none"` removes the detail and `"stripes"` is
the design `stripes: true` has always used. Only the cartridge's own designs
are offered. An entry is written only when it is the plain design or the start
of a design block (`$98:C5D4` to `$98:E4D4`, in steps of `$100`); on a
cartridge that keeps something else there the loader warns and leaves the team
alone, because a word that points into the middle of other data draws garbage.
The design is shared by the home and change
strips. It does not draw new patterns: hoops and halves appear only if the
cartridge already holds a design like that.

**Home and away strips are not shared.** The loader reads each team's home
and away palette addresses from the cartridge's pointer tables; measured on
the retail image, those 86 pointers name 86 distinct records, so recolouring
a team's strip changes only that team. The sharing the cartridge does have is
in the alternate skin and hair records: eleven teams point at four skin
records and thirty-four at four hair records. Pack tone-1 writes always add
fresh records in `$89:FA42` and repoint only the writing team's entries, so
they never reach those shared records; the sharing matters only to someone
editing the cartridge image directly.

`kit_record` redirects both of a team's strip pointers to a record from 0 to
83 after checking the palette's signature, leaving its former records alone.
An invalid record or signature leaves the pointers unchanged. Selecting a
record that another team still wears can recolour that team, so allocation
must account for both home and away pointers and every team the pack leaves
untouched.

The shipped Liga MX and World Cup packs redirect teams to records 36-43.
Those records originally serve as away strips for teams that both packs
replace; their away pointers move to their home strips when those
replacements load. The allocation avoids the original home and all-star
palettes. These numbers are a pack-specific choice, not a guarantee that
records 36-43 are free for every other pack.

### The two skin tones

```json
  { "team_id": 35, "skin_tones": [
      { "skin": "#EAC086", "hair": "#3A2A1A" },
      { "skin": "#6B4226", "hair": "#101010" }
  ] }
```

A team has two skins, and each player's `skin_tone` chooses between them. The
first object is tone 0, the team's default; the second is tone 1, the
alternate. Either part can be left out, and a part left out stays as it was.
A team that gives no `skin_tones` keeps the cartridge's own pair. The key is
all or nothing: once it is present, both the validator and the game's loader
require an array of one or two tone objects, and `"skin_tones": null` is
refused like any other value that is not an array. Leave the key out entirely
to keep what the cartridge has.

Tone 0 is stored in the team's kit record, beside its strip: colour 1 is
hair, and colours 2 to 6 are a five-step skin ramp. The ramp is derived from
the colour you give by darkening it to 46, 68, 82, 89 and 100 percent, dark to
light, so the colour in the pack is the lightest of the five - the way the
cartridge shades its own skins. Skin colours without a strip colour are
written into whichever record the team already wears; `kit_record` selects a
record only when there is a strip to paint, and the loader says so when it is
ignored. Tone 0 is written into both records the cartridge's tables name for
the team, its home record and its change record.

Tone 1 has no place in the kit record, so the loader writes it into free
space at the end of bank `$89` (`$89:FA42`, file offset `$4FA42`) and points
the team's entry in two 43-word tables at it: `DATA_82837C` for skin and
`DATA_8283D2` for hair. Each entry is the address of a length-prefixed
record - `$0009` and five colours for skin, `$0001` and one colour for hair.
The loader checks that the space still holds filler before writing, and backs
out with a warning rather than overwrite a different cartridge revision.

The select screen draws two head portraits per team, and those follow the
tones: each is pointed at whichever of the cartridge's twelve head palettes
is nearest the skin colour given. The portraits are fixed artwork, so this is
a nearest match rather than a recolour.

The goalkeeper and the referee are drawn with palettes of their own, which is
why `skin_tone` 2 and 3 put a footballer in the keeper's or the official's
colours instead - orange or green when the rest of the side wears something
else.

### Naming a look instead of a palette

A pack can describe a player by what he looks like:

```json
  { "shirt_number": 10, "name": "Mbappe",
    "skin": "dark", "hair_color": "blond", "hair_style": 12 }
```

The loader does not read `skin` or `hair_color`; they are labels for the
fitter, which turns them into the team's `skin_tones` and the player's
`skin_tone`. Run `python tools/fit_looks.py --pack <pack.json>` after
labelling: it finds the retail cartridge, picks the two palettes closest to
what the squad asked for, rewrites the pack into `skin_tones` and
`skin_tone`, and warns for each player it cannot show exactly. Add
`--base <rom>` when the cartridge is not in the working directory, and
`--out <pack.json>` to write a new file instead of rewriting the pack in
place.
[APPEARANCE_GUIDE.md](APPEARANCE_GUIDE.md) has the vocabulary (two skin tones,
five hair colours, and fourteen `hair_style` values - the standard head and
thirteen overlays) and a ready-to-paste prompt for labelling photos with an
LLM.

### Label, fit, play

1. **Label.** Give each player `skin` (`light` or `dark`), `hair_color`
   (`black`, `brown`, `blond`, `red` or `grey`) and `hair_style`. The guide's
   LLM prompt answers with exactly those keys.
2. **Fit.** Run

   ```sh
   python tools/fit_looks.py --pack mods/my_pack.json
   ```

   The fitter finds the retail cartridge in the working directory and
   hash-checks it; pass `--base <rom>` when it lives elsewhere. It rewrites
   the pack in place, so add `--out mods/my_pack_fitted.json` for a
   non-destructive rewrite. Teams without look keys are not changed, but a
   file that needs a rewrite is re-serialised: comments and formatting are
   not preserved unless `--out` keeps the original. `--dry-run` reports what
   would change without writing.
3. **Play.** Drop the fitted pack in `mods/` and enable it. A pack that still
   carries `skin` or `hair_color` loads - the loader skips keys it does not
   know - but the look does nothing until the fitter has converted it.

A team has two palettes, so the fitter can serve two skin-and-hair
combinations. It searches for the pair that serves the most requests, then
warns for each player it cannot show exactly, naming the closest palette used.
That warning is the honest ceiling of the format: three hair colours in one
squad cannot all be drawn, and the right response is to accept the closest
match or relabel, not to run the fitter again hoping for a different answer.

Three players - light and blond, dark and black, light and black - in a team
whose own tone 0 is dark and brown:

```json
  { "team_id": 27, "name": "Example FC",
    "skin_tones": [
      { "hair": "#201000" },
      { "skin": "#FAA98C", "hair": "#201000" }
    ],
    "players": [
      { "shirt_number": 1, "name": "A", "skin_tone": 1, "hair_style": 4 },
      { "shirt_number": 2, "name": "B", "skin_tone": 0, "hair_style": 0 },
      { "shirt_number": 3, "name": "C", "skin_tone": 1, "hair_style": 8 }
    ] }
```

The pair it kept is dark/black and light/black, so the light-and-blond player
is served the closest light palette and named in a warning. Tone 0 keeps the
cartridge's own skin ramp, so its `skin` is omitted and only its `hair` is
written; a tone that changes its skin gets a `skin` value as well. The hex
values come from the cartridge's donor records; the shape is what stays fixed.

### The name plate

```json
  { "team_id": 35, "plate_name": "CHIVAS" }
```

The plate beside the flag on the select screen is a graphic, one per team,
so there is no way to add a word. The host paints over it instead - the
same trick the stadium plate uses. Twelve characters fit. A pack can also set
`flag` to a supported 32-bit BMP path beside its JSON; the native renderer uses
that replacement on the select screen and in-game HUD. An empty path retains
the cartridge flag.

The plate in the **match** HUD is a different graphic and still shows the
cartridge's name.

### The squad photograph

```json
  { "team_id": 35, "photo": "chivas_guadalajara/team_photo.bmp" }
```

A 32-bit BMP, anywhere beside the pack file, drawn into the frame on the
select screen. The frame's inside is **96 x 72**; any size is accepted and
sampled to fit, so author at 96x72 for pixel-exact work or larger if you
would rather draw big. The cartridge's grey mount is left showing around
it.

Most editors save 32-bit BMPs bottom-up; both orders are read.

---

## 6b. Away kits

A team has a home kit and an away kit. The game wears the away kit when the two
teams' colours would clash, and you can also pick it by hand before a match
(see "Seeing it in a match" below). Without these keys, a pack that sets a home
kit leaves the away kit pointing at the home kit.

```json
{
  "team_id": 35,
  "name": "Uruguay",
  "shirt": "#7BAFD4", "shorts": "#000000", "socks": "#000000",
  "away_shirt": "#FFFFFF", "away_shorts": "#000000"
}
```

### The keys

| Key | What it sets |
|---|---|
| `away_shirt` | the away shirt colour, as `"#RRGGBB"` |
| `away_shorts` | the away shorts colour |
| `away_socks` | the away sock colour |

- Give any one of them and the team gets its own away kit.
- A part you leave out copies the home colour.
- Skin and hair match the home kit, so a player looks the same in both.
- If another team shares this team's away kit data, the loader warns and leaves
  it alone instead of recolouring that other team.
- The goalkeeper's kit is separate and not covered.

### Seeing it in a match

On the pre-match menu, scroll to **TEAM COLORS**. Each team shows **TYPE 1**
(home kit), **TYPE 2** (away kit) and **EDIT**. Pick TYPE 2 to look at an away
kit without needing a clash. EDIT changes colours for that match only.

---

## 6c. Shirt patterns and detail colours

The stripes, bands and marks drawn on a shirt are called its **pattern**. A
pattern is drawn on top of the shirt colour using a few extra colours called the
**detail colours**. Both can be set per team.

```json
{ "team_id": 30, "shirt": "#e0e000", "shirt_pattern": 31, "pattern_colour_15": "#ff00ff" }
```

### Choosing a pattern: `shirt_pattern`

| Value | Result |
|---|---|
| `"none"` | a plain shirt |
| `"stripes"` | thin vertical stripes |
| `0` to `41` | the pattern that team wears |

The game has one pattern per team, so you choose by naming a team. You can only
use patterns that already exist: no new shapes, and no hoops or halves.

The pattern applies to both the home and the away kit.

**To give a team another team's pattern, use that team's number.** For example,
to give a shirt Sweden's pattern, write `"shirt_pattern": 11`. To give it
Argentina's thin stripes, write `31`.

![Every team's shirt pattern, labelled with its team number and the detail-colour numbers it uses](img/shirt_patterns.png)

The picture is a simplified front view: a plain grey shirt with the pattern
drawn on the chest, each dot coloured by its detail-colour number (see
"Colouring a pattern" below). The real colours in the game depend on the team.
The table says the same in words.

| Team | Name | Colours it uses | What it looks like |
|---|---|---|---|
| 0 | Italy | 12 | a few dots and a 2x2 blob; nearly plain |
| 1 | Holland | 12 | a few dots and a 2x2 blob; nearly plain |
| 2 | England | none | plain, nothing drawn |
| 3 | Norway | 12, 14 | curved marks at both sides of the chest |
| 4 | Spain | 10, 12 | one vertical line on each side of the chest |
| 5 | Ireland | 12, 15 | thin vertical lines across the chest plus a small centre mark |
| 6 | Portugal | 12, 13 | sparse curved marks at the collar and sides |
| 7 | Denmark | 13 | marks at both shoulders plus a small centre block |
| 8 | Germany | 13, 14, 15 | solid horizontal band across the upper chest, shaded in three steps |
| 9 | France | 12, 14 | zig-zag lattice down both sides of the chest |
| 10 | Belgium | 12 | marks at both shoulders plus a short centre mark |
| 11 | Sweden | 12, 14, 15 | side panels with a short centre column |
| 12 | Romania | 12, 15 | V-shaped chest mark |
| 13 | Bulgaria | 14, 15 | diagonal marks at both sides |
| 14 | Russia | 12, 13 | curved marks at the sides plus a centre block |
| 15 | Swiss | 15 | one 2x2 block at the centre of the chest |
| 16 | Greece | 13 | one 2x2 block at the centre of the chest |
| 17 | Croatia | 14 | chequerboard |
| 18 | Austria | none | plain, nothing drawn |
| 19 | Wales | 15 | thin vertical lines; `"stripes"` gives this one |
| 20 | Scotland | 12, 15 | thin vertical lines across the chest plus a small centre mark |
| 21 | N.Ireland | 12 | thin vertical lines |
| 22 | Czech.Rep | none | plain, nothing drawn |
| 23 | Poland | 14 | marks at both shoulders plus a small centre block |
| 24 | Japan | 12, 14, 15 | V-shaped lattice |
| 25 | S.Korea | 12, 13, 14, 15 | wide V-shaped lattice |
| 26 | Turkey | 12, 13 | one horizontal bar across the chest, two-tone |
| 27 | Nigeria | 15 | one 2x2 block at the centre of the chest |
| 28 | Cameroon | 10 | one 2x2 block at the centre of the chest |
| 29 | Morocco | 10, 14, 15 | triangular V chest with bars across the shoulders |
| 30 | Brazil | 12 | one 2x2 block at the centre of the chest |
| 31 | Argentina | 15 | thin vertical lines; `"stripes"` gives this one |
| 32 | Colombia | 12 | one 2x2 block at the centre of the chest |
| 33 | Mexico | 13 | one 2x2 block at the centre of the chest |
| 34 | U.S.A | 12 | thin vertical lines |
| 35 | Uruguay | none | plain, nothing drawn |
| 36 | ALL-STAR | 13 | centre column with marks at both sides |
| 37 | EUROSTAR-A | 12 | sparse curved marks at the sides |
| 38 | EUROSTAR-B | 12 | thin vertical lines |
| 39 | ASIAN-STAR | 10, 14 | wide diamond lattice |
| 40 | AFRICAN-STAR | 12, 13 | one horizontal bar across the chest, two-tone |
| 41 | ALL-AMERICAN-STAR | 12 | marks at the shoulders and a block on the lower chest |

"Colours it uses" lists which detail-colour numbers (below) the pattern is drawn
in. The number 10 is a fixed dark brown.

### Colouring a pattern: the detail colours

Every team has four detail colours, numbered **12, 13, 14 and 15**. A pattern is
drawn in some of them. They belong to the team, not to its kit, so the same
pattern looks different on different teams, and changing `shirt`, `shorts` or
`socks` does not change them.

| Key | Number | Example of what it colours |
|---|---|---|
| `pattern_colour_12` | 12 | the thin stripes of patterns 21, 34 and 38 |
| `pattern_colour_13` | 13 | the blocks of pattern 36 |
| `pattern_colour_14` | 14 | the chequerboard of pattern 17 |
| `pattern_colour_15` | 15 | the stripes of patterns 19 and 31 |

- Values are `"#RRGGBB"`. Leave a key out to keep the team's own colour.
- They apply to both the home and the away kit.
- Number 10 (the dark brown) is the same on every team and can't be changed.
- The team's flag on the match scoreboard uses the same colours.
- Pick a `shirt` colour that differs from the pattern colours, or the pattern
  won't show against it.

To work out which numbers a pattern needs, look at the "Colours it uses" column
above. To recolour only the stripes of pattern 31, for example, set
`pattern_colour_15` and leave the rest.

### Worked example: a red shirt with a yellow sun

The goal: a red home kit with a yellow burst on the chest, and a white away kit.

1. **Pick a pattern from the picture above.** The burst on team 24 (Japan) looks
   closest, so use `"shirt_pattern": 24`.
2. **Read its "Colours it uses".** Pattern 24 says `colours: 12 14 15`, so it is
   drawn in three colours.
3. **Write one key for each of those numbers.** `12` and `14` get yellow, `15` a
   slightly darker gold. Numbers a pattern does not use can be left out.
4. **Set the kit colours** as usual, including the `away_*` ones.

```json
{
  "team_id": 16,
  "name": "North Macedonia",
  "shirt": "#D20000", "shorts": "#D20000", "socks": "#D20000",
  "away_shirt": "#FFFFFF", "away_shorts": "#FFFFFF", "away_socks": "#FFFFFF",
  "shirt_pattern": 24,
  "pattern_colour_12": "#FFD800",
  "pattern_colour_14": "#FFD800",
  "pattern_colour_15": "#F2A800"
}
```

The result, home kit on the left and away kit on the right:

![A red shirt with a yellow burst on the chest, and a white shirt with the same burst](img/example_red_yellow_sun.png)

Notes on what you see:
- The same pattern is drawn on the away kit. Yellow on white is faint, so a
  darker gold works better there.
- The collar and cuffs take the shorts colour, which is why they are red.
- On a plain white kit the shorts look light grey rather than white. That is how
  the game shades them.

### Checking a pack

`python tools/validate_mod.py <pack.json>` checks that the away and detail
colours are `"#RRGGBB"` and that `shirt_pattern` is `"none"`, `"stripes"` or a
team number from 0 to 41. To see what a pack will look like before you play it,
use `tools/preview_kit.py` (section 9). Mod Studio keeps these keys when it saves a pack but
does not draw them yet.

---

## 7. High Resolution Tiles

A tile pack replaces the cartridge's 8x8 background graphics with larger
images. It is a directory of BMPs under `mods/`, and it changes nothing
about the cartridge: the game still runs its own graphics, and the
replacements are drawn over them as the frame is enlarged for the window.

```text
mods/
  title_screen_hd/
    0a3f19c4b7e25d80.bmp      32x32, a 4x replacement for one 8x8 tile
    1b77e0c9f2a41d63.bmp
    ...
```

Pick one from the pause menu under **HD Tiles**, or set
`hd_texture_pack=title_screen_hd` in the config. Packs are only images, so
switching takes effect immediately - no restart, unlike a roster mod.

Replacements are drawn into the enlarged frame, so **Internal** has to be
2X or higher. At 1X there is nothing to put the extra detail into and the
menu row says `NEEDS 2X+`.

### Making one

Play to the screen you want, dumping what the game draws:

```sh
ISSDNative --headless 3700 --dump-tiles tiles --dump-tiles-from 3650
```

Every distinct background tile is written as an 8x8 32-bit BMP named after
its identity, alongside a `tiles.csv` listing each one's colour depth and
the frame it first appeared on. A run walks through every screen before the
one you want, so `--dump-tiles-from` skips the ones you do not.

Then enlarge them:

```sh
python tools/upscale_tiles.py tiles mods/my_pack --scale 4
```

The filenames are the identities, so anything in that directory under the
right name is used. Replace any of them by hand - with an AI upscaler, or
redrawn from scratch - and the game picks that up instead. Any square
32-bit BMP whose edge is a multiple of 8 works, so a pack can mix 2x and 8x
tiles; each is sampled to whatever the current scale is.

A folder of files called `6bc41b4898647d62.bmp` is not something you can
find a penalty spot in, though, so the editor's **Pitch tiles** pane shows
the dump as pictures instead, sorted so the grass comes first, and writes
replacements into a pack for you. See `tools/mod_studio/README.md`.

### What a tile's name means

The name is a hash of the tile's own graphics **and** the colours it is
drawn in. The cartridge reuses one piece of artwork across several
palettes - the same crowd tile in a dozen kit colours - and a pack author
almost always wants to treat those as separate images, so they are.

The flip side is that a tile drawn in a palette that fades in or out is a
different tile at every step of the fade, and will not be replaced unless
every step is in the pack.

### What does not get replaced

- **Sprites.** Players, the ball and most UI text are objects, not
  background tiles. Only backgrounds are covered.
- **Anything drawn on top.** A background pixel is replaced only when the
  frame still holds exactly the colour that tile would have put there, so a
  pixel covered by a sprite, a higher layer, or colour maths is left as the
  game drew it. This is what keeps players in front of the pitch instead of
  behind it.
- **Transparent pixels.** Colour index 0 shows whatever is behind it, so
  there is nothing to replace.
- **The widescreen margins**, which are reconstructed rather than drawn from
  a tilemap.
- **Mode 7**, which is not a tilemap at all.

Expect roughly two thirds of a screen to be background. On the title screen
it measures 66%.

### Shipped example

`mods/title_screen_hd` is the title screen's 397 tiles enlarged 4x. It is
there to show the pipeline working end to end, not because a smooth filter
is the best a pack can do - it is the floor, and hand-made or AI-upscaled
art goes in the same folder under the same names.

---

## 8. Stadiums

The cartridge ships eight stadiums. Any of them can be replaced, and
`stadium_count` adds more - up to thirty-two.

```json
{
  "name": "My Pack",
  "stadiums": [
    {
      "stadium_id": 7,
      "name": "AKRON",
      "pitch_length": 115,
      "pitch_width": 74
    }
  ]
}
```

A pack may hold only `stadiums` and no `teams` at all.

### Adding stadiums

```json
  "stadium_count": 9,
  "stadiums": [
    { "stadium_id": 8, "name": "AKRON", "pitch_length": 115, "pitch_width": 74 }
  ]
```

`stadium_count` is how many the game offers at all. Raising it moves four
tables into free space, extends them, and re-points the code that reads
them. It also updates both menu wrap directions and preserves the logical
selection during match setup. New slots start as copies of the cartridge's
own menu entries and can have distinct names and displayed pitch dimensions.

Without a `stadium_profile`, logical slot `n` inherits match layout `n & 7`.
Raising the count or changing display yards alone does not change geometry.
An independent profile instead selects its own base template, shortened pitch
length and optional authored native artwork/local HD resources. Width and
scenery remain template constraints. See [the profile contract](STADIUM_PROFILE_CONTRACT.md)
and [measured acceptance](INDEPENDENT_STADIUM_ACCEPTANCE.md).

Mod Studio can create and edit these profiles, preview the compiled background,
import images, generate HD variants and export a portable pack. Its **Test in
game** button stages a private session; **Stop test** closes that session's
game. Open `mods/independent_stadium_example/mod.json` for two original-art
examples, MEADOW and HARBOR. For direct loading, place the exported JSON and
its dependencies in the selected mods root; the loader scans that root's JSON
files, not nested pack directories.

After upgrading to this expansion repair, start a fresh match with expanded
packs. Pre-fix expanded-pack saves have a different patched gameplay context
and are rejected rather than loaded against incompatible data. Existing saves
are not rewritten; no migration is implemented.

Across a stack of packs the **largest** `stadium_count` wins, so a pack
that only replaces a stadium does not need to care how many there are.

Name a stadium you have added and the game draws its plate for you, so
there is no ceiling from the cartridge's supply of plate graphics. A slot
you add but never name inherits the original name graphic for its layout,
which the validator warns about.

If this cartridge is not the USA revision the tables were measured on,
every patch site is checked before anything is written and the expansion
is refused rather than applied to the wrong bytes.

### Two names

```json
  { "stadium_id": 8, "name": "AKRON", "display_name": "EST. AKRON" }
```

`name` goes into the cartridge and is what the **pre-match** screen prints:
seven characters, because that is the size of the field it lives in.

`display_name` is what the **select screen's plate** shows, and the host
draws that, so it holds twelve. Leave it out and the plate shows `name`.
Anything over nine characters is drawn at a tighter pitch so it still fits.


| id | stadium | pitch |
|---|---|---|
| 0 | JAPAN | 114 x 74 |
| 1 | U.S.A | 118 x 82 |
| 2 | SPAIN | 126 x 90 |
| 3 | ITALY | 130 x 82 |
| 4 | ENGLAND | 122 x 82 |
| 5 | GERMANY | 122 x 74 |
| 6 | BRAZIL | 114 x 90 |
| 7 | NIGERIA | 138 x 90 |

`name` is at most **7 characters**, letters, spaces and full stops - which
is why the cartridge's own list is countries rather than grounds. It is
stored right-aligned, as the cartridge stores its own, because the plate
centres the field.

`pitch_length` and `pitch_width` are in yards and are clamped to 100-140
by 64-96, the range the cartridge's own stadiums span.

### What a renamed stadium actually changes

Be clear about this before building a pack around it.

| | Changes? |
|---|---|
| Pre-match screen (`AKRON STADIUM 115y`) | **yes** |
| Pitch dimensions printed on the select screen | **yes** |
| Pitch preview drawn on the select screen | **yes** |
| The name plate on the select screen | **yes** - the host draws it |
| The turf pattern | **yes** - via the table a new slot inherits |
| How the pitch actually plays | **no** |

That last row is measured, not assumed: the same match played on the
138 x 90 pitch and on a 115 x 74 one, with identical inputs, leaves WRAM
byte-identical 1400 frames in. The numbers are what the screens print. A
field called `pitch_length` invites the opposite reading, so it is worth
saying twice.

The stands, crowd and advertising boards are background tiles, so a tile
pack (section 7) is how a stadium gets its own look.

### Shipped example

`mods/world_cup_2026_mexico.json` puts Chivas' Estadio Akron in slot 7.
Nothing else in the shipped packs uses that slot, and the 2026 tournament
has no Nigerian venue.

---

## 9. Generating packs with a tool

If a script or an AI agent is writing the pack, three things matter more
than anything in the syntax.

### Check it before you ship it

```sh
python tools/validate_mod.py mods/my_pack.json
```

It exits non-zero on anything that would break, and warns about the things
that load fine and then disappoint. `--strict` fails on warnings too, which
is what you want in a generate-and-check loop. The formation names it
checks against are read out of the game's own source, so it cannot drift.

### See the kits before you play

```sh
python tools/preview_kit.py mods/my_pack.json
```

Draws every team in the pack that sets a kit colour or a shirt pattern, with the
home kit on the left and the away kit on the right, into the folder
`kit_previews/` (one picture per team; `--out` and `--scale` change that). Section
6c's worked example is drawn this way.

It also lists which `pattern_colour_*` keys the chosen pattern uses, and warns
about any you have not set, so you know which ones are worth writing.

- It is a simplified front view, not a game screenshot, and needs no game files.
- A colour you leave out is drawn mid grey, because the game then uses the
  team's own colour and the tool can't know it.
- A team that sets detail colours but no `shirt_pattern` keeps its own pattern,
  which the tool can't draw. Add a `shirt_pattern` to see the colours on a shape.

### Slots are positional

The order of the `players` array **is** the team sheet. `shirt_number` is a
label. Slot 0 is the goalkeeper, 1-10 are the rest of the eleven in
formation order, 11 is the reserve keeper, 12-19 are substitutes.

The commonest generated-pack mistake is a squad sorted by shirt number.
That gives you a goalkeeper at right back.

### Ratings quantise to eight steps

0-99 is the scale you write; the cartridge stores four bits and uses only
eight of the sixteen values. A squad rated 78-98 - which is what "these are
all world class players" naturally produces - lands on **two** steps, and
every one of them plays the same.

Spread a squad across the whole range. If your best player is 95, your
worst at that attribute should be near 20, not near 80. The validator
warns when an attribute uses two steps or fewer.

This is the mapping:

| You write | Stored as | Roughly |
|---|---|---|
| 0-7 | 2 | hopeless |
| 8-21 | 3 | poor |
| 22-35 | 4 | below average |
| 36-49 | 5 | average |
| 50-63 | 6 | good |
| 64-77 | 7 | very good |
| 78-91 | 8 | excellent |
| 92-99 | 9 | the best the game has |

Goalkeeping is the exception: it only means anything in slots 0 and 11, so
two clusters there is correct.

### A worked prompt

If you are asking a model for a pack, this is the shape of instruction that
produces a working one:

> Write a mod pack replacing team 30 with the 1970 Brazil squad. Output
> JSON only. `team_id` must be 30. The `players` array is positional:
> slot 0 is the goalkeeper, slots 1-4 defenders, 5-8 midfielders, 9-10
> forwards, slot 11 the reserve goalkeeper, 12-19 substitutes. Names are
> at most 8 characters, letters and spaces only - use surnames. Ratings
> are 0-99 and must span that range: the weakest player at an attribute
> should be near 20 where the strongest is near 95, because the game
> stores only eight steps. Set `formation` to one of: 4-4-2, 4-4-2
> diamond, 4-3-3, 4-2-3-1, 4-1-4-1, 4-5-1, 3-5-2, 3-4-3, 3-4-2-1, 5-3-2,
> 5-4-1, 4-2-4, 3-3-4, 2-3-5.

Then run the validator and feed any errors back.

---

## 10. When something does not work

The console window carries the detail; the menu carries the summary.

| What you see | What it means |
|---|---|
| `X has no teams - check the team_id keys` | The file parsed but no `team_id` was found. Usually a typo, or `team_id` written as a string (`"30"` instead of `30`). |
| `cannot open mods/x.json` | Unreadable or locked. |
| `team_id 40 is out of range` | Only 0-35 exist. |
| `A overrides B on team 33` | Both packs change that team; A is later in the stack and wins. |
| `unknown formation "X"` | Not in the library; section 6 lists the names. The team keeps its own shape. |
| `formation "4-2-3-1" lines up 4-5-1 but the first eleven are listed 4-3-3` | Your `position` letters and your formation disagree. The pitch follows the formation. |
| `squad longer than 20` | Only the first 20 are used. |
| Pack ticked, nothing changed | Did you **SAVE & RESTART**? Roster packs only apply at boot. |
| Tile pack ticked, nothing changed | Tiles need **Internal** at 2X or higher. The row reads `NEEDS 2X+` when it is not. |

---

## 10a. Cartridge packs

A cartridge pack replaces the whole cartridge image instead of editing tables
inside it. It is how a complete ROM hack - new squads, kits, title screens,
graphics, menu artwork - can be played as a mod while you still supply your own
retail cartridge. The substituted image exists only in memory for that session;
the file on disk is never modified.

There are two ways to carry the replacement, and a pack names exactly one:

- an **image**, a `.sfc` or `.smc` ROM beside the pack (32 KB to 8 MB; a
  512-byte copier header is stripped automatically); or
- a **patch**, an `.ips` (including expanded ROMs up to 8 MB) or `.bps` (BPS v1
  with CRC-32 verification) applied at load time to your own retail cartridge.
  The patch holds only the differences, so this is the shape to share: it
  contains no ROM content and works with any dump that passes the launcher's
  existing verification.

```json
{
  "name": "World Cup 2026",
  "author": "the hack's author",
  "version": "1.0.0",
  "cartridge": {
    "patch": "world_cup_2026/world_cup_2026.ips",
    "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
  }
}
```

`image` and `patch` both resolve beside the pack file, the same rule the team
and stadium graphics use. Naming both is an error - one would silently lose -
so the resolver ignores that pack's cartridge declaration and keeps walking the
stack: a lower enabled cartridge pack supplies the image, and the retail
cartridge plays only when no other cartridge pack is enabled. The pack itself
still loads, and its teams and stadiums still apply on top. A `cartridge` block
that names neither changes no cartridge and the validator rejects it. `sha256`
is optional: when present, it is the expected hash of the substituted image,
and a mismatch keeps the retail cartridge rather than playing something the
author did not intend.

### Making one with the converter

`tools/convert_rom_hack.py` builds the pack, the patch and a compatibility
report from a hack image, IPS patch or BPS patch:

```sh
python tools/convert_rom_hack.py --rom "World Cup 2026.sfc" \
  --name "World Cup 2026" --author "its author"

python tools/convert_rom_hack.py --ips world_cup_2026.ips \
  --name "World Cup 2026"

python tools/convert_rom_hack.py --bps world_cup_2026.bps \
  --name "World Cup 2026"

python tools/convert_rom_hack.py --patch world_cup_2026.bps \
  --name "World Cup 2026"
```

`--patch` accepts either an IPS or BPS patch and detects the format from its
header. `--base` names the retail cartridge to diff against (and, in
`--ips`/`--bps`/`--patch` mode, to apply the patch to). Without it, the tool looks for
`International Superstar Soccer Deluxe (USA).sfc` in the current directory and
verifies its hash; a missing or wrong file is a clear error, never a guess.
`--rom` re-emits an IPS from the difference (including expanded ROMs up to
8 MB), so a full hack image becomes a small patch; a 512-byte copier header on
the input is dropped first. `--bps` preserves the BPS v1 patch directly. The
output is `mods/<slug>.json`, `mods/<slug>/<slug>.ips` (or `.bps`) and
`mods/<slug>/REPORT.md`. The JSON passes `tools/validate_mod.py` as written.

### What the loader enforces

The loader accepts full images (`.sfc`/`.smc`, copier headers auto-stripped)
and patches (`.ips` with optional expansion or `.bps`) producing a SNES ROM
from 32 KB up to 8 MB, in **LoROM**, **HiROM**, or **ExHiROM** layout, with
**ROM-only (`0x00`)**, **battery SRAM (`0x01`/`0x02`)**, or runtime-supported
coprocessors (SuperFX, SA-1, S-DD1, Cx4). Images over 8 MB, missing a valid
SNES header, or claiming an unmodelled coprocessor are refused with a clear
reason.

A patch is applied to a retained, immutable copy of your retail cartridge, and
only after that base hashes to the retail SHA-256. The check runs on every path,
not just the launcher. A pack's optional `sha256` is checked on the resulting
image. Any refusal is non-fatal and keeps the retail cartridge in play: the
console says which pack and why, and the mods page carries the warning.

### In the stack

When more than one cartridge pack is enabled, the one enabled last plays: packs
are applied in list order and the topmost enabled cartridge pack wins; if it
cannot be used, the retail cartridge plays. Lower cartridge packs are not
tried, which is what being on top means. The console log names the active pack
at boot; a shadowed pack's cartridge is simply not used. Its teams and
stadiums still apply like any other regular pack. Like roster packs, switching
a cartridge pack takes effect on **SAVE & RESTART**.

Regular packs still apply on top of the substituted cartridge, but only some
of their writes are guarded against a changed image. The kit palette tails, the
stadium expansion sites, the added-team gate and its `$87:FC40` roster run, the
bonus-team group count and the tone-1 free run are checked against the bytes
the retail cartridge has there; when a check fails, that write is refused with
a warning and the hack is left alone.

Everything else is written at its retail offset without a revision check.
Roster names and attributes, formations, stadium names and pitch dimensions,
the select-screen head index and the stripes flag all overwrite whatever the
cartridge pack put at those addresses. A roster pack layered over a hack will
therefore replace the hack's squads and shapes there, byte for byte. That is
what the stack means: the regular pack is applied later, and its author has to
know which bytes it will claim.

### Full ROM hack execution (interpreter-everywhere mode)

Whenever a cartridge pack (or non-retail ROM) is active, ISSD Native
automatically switches to **interpreter-everywhere mode**:

- **Every instruction runs from the substituted cartridge bytes** — precompiled
  retail AOT bounces are disabled, so modified game code, custom routines,
  altered vectors (RESET/NMI/IRQ), and relocated data tables all execute
  faithfully.
- **Expanded ROMs, LoROM/HiROM/ExHiROM and battery SRAM work** up to 8 MB, with
  automatic hardware power-of-two mirroring for 2.5 MB / 3 MB / 6 MB hacks.
- **Retail-PC hooks automatically step aside** (AI tweaks, retail bug fixes,
  running-animation VRAM patches, independent stadium opcode hooks) so they
  never corrupt a hack's registers, stack, or WRAM.
- **Switching back to vanilla** (or regular JSON roster/stadium packs on top of
  the retail ROM) cleanly restores full AOT native speed on **SAVE & RESTART**.

The converter's `REPORT.md` summarizes every modified region (boot/NMI, known
ISSD tables, modified code / relocated / expanded areas, cartridge header, and
free-space overlap with regular JSON packs).

### Saves are scoped to the cartridge image

Every save the current build writes - campaign, quick and the eight numbered
manual slots - is an envelope that carries the effective cartridge identity,
and loading compares it. A save made under a different cartridge refuses to
load with "Save is incompatible with applied gameplay data": a retail
quicksave does not restore under a hack, and the reverse is equally refused.
Switch cartridges and saves made under the old image are out of reach, by
design.

The exception is a legacy raw save from an older build (the old `ISSD`/`RTLS`
format). It carries no image identity at all, so the game asks for the
explicit legacy confirmation before loading it instead of pretending it is
compatible.

The retail password bridge disables itself on a hash mismatch, which is
expected and non-fatal.

---

## 11. What cannot be modded

Being straight about the ceiling saves everyone time.

- **Changing the engine's own code from a JSON-only pack.** Regular JSON packs
  edit tables; to modify game code, relocate tables, or expand the ROM, use a
  **cartridge pack** (section 10a), which runs the full cartridge in
  interpreter-everywhere mode.
- **More than six added teams.** The seventh group has six cells and that
  is what there is. Past 42 the grid itself would have to grow.
- **Keeping an all-star side *and* adding a team in its cell.** A cell is
  one or the other.
- **Arbitrary shirt patterns.** `shirt_pattern` chooses among the designs the
  cartridge already holds; it cannot draw a new one or hoops the cartridge does
  not have. Its colours are settable (`pattern_colour_12`-`15`), except one.
- **The team name in the match HUD.** Select-screen plates can be renamed and
  select/HUD flags replaced; the match name graphic still has its original limit.
- **More than 20 players per squad.**
- **More than two skin tones per team.** Each team has a default and an
  alternate, and a player picks one with `skin_tone`. Hair belongs to the
  tone, so every player on the same tone shares it. The alternate goes in
  the free run at `$89:FA42`, which one of two 43-entry pointer tables
  names, so at most 43 teams can have one (one entry per select token). A
  skin-and-hair write costs 16 bytes of the run's 1470, so one pass over
  all 43 fits in 688 bytes. A hair-only tone costs 4 bytes. Stacked packs
  write fresh records for each re-authored team and can exhaust the RUN
  (about 91 records), even though the entry tables are only 43; a team
  that no longer fits is skipped with a warning.
- **Player names longer than 8 characters**, and no accents or digits. A
  full stop is fine: the cartridge is full of them.
- **New formation labels.** The screen can only print three numbers and the
  sixteen it knows are fixed. The shape itself is free - see section 6.
- **Sprites.** Tile packs replace backgrounds; players, the ball and most UI
  text are objects, and are not covered.
- **More than 32 stadiums.** The free space the tables move into would
  take about 190, but nobody needs that and 32 is tested.
- **More than 42 teams.** Forty-two is what the select screen's seven
  groups of six hold, and the roster pointer table has exactly 43 entries.
  Going past that would mean growing the grid as well as the tables.
- **Audio.** Not wired up.

---

## 12. Sharing a pack

A pack is just files. Zip the `.json`, or the tile folder, and say which
version of ISSD Native you built it against.

Please do not distribute a cartridge image with it. Packs are applied to a
copy of whatever ROM the player supplies, which is the whole reason they
are kept separate. A cartridge pack shares its JSON and IPS patch, never the
hack's image.

Two conventions that make packs stack well:

1. **One job per pack.** Squads, shapes and tiles in separate files.
2. **A stable `name`.** It is the identity in the saved list, so renaming a
   pack silently unticks it for everyone who had it on.
