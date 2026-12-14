#!/usr/bin/env python3
"""Build the European Clubs 2026/27 mod pack from the issue #7 dataset.

`tools/data/issd_players_cleaned.csv` holds 19,789 players from 63 leagues.
A roster pack can carry 42 teams of 20 players each, so this pack picks the
seven strongest men's clubs by squad rating from each of the big five leagues
and the seven strongest from the rest of Europe. Thirty-six replace the
cartridge's teams; the last six use the game's added-team slots.

Players keep the dataset's attributes and names. Each squad is the club's best
twenty in a formation it can field: the starting eleven by position, then a
reserve keeper and eight substitutes. Top-flight clubs do not carry shirt
numbers in the CSV, so slots are numbered 1-20. Skin, hair colour and hair
style are run through `tools/fit_looks.py` against the retail cartridge so the
pack carries the two palettes the game can draw.

    python tools/build_european_clubs_mod.py --base "International Superstar
        Soccer Deluxe (USA).sfc"

The `--base` cartridge is only needed to fit the look labels. Pass `--no-fit`
to write the pack with the labels left in place (then run `fit_looks.py`).
"""
from __future__ import annotations

import argparse
import csv
import json
import sys
import unicodedata
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CSV = ROOT / "tools" / "data" / "issd_players_cleaned.csv"
DEFAULT_OUT = ROOT / "mods" / "european_clubs_2026_27.json"
RETAIL_NAME = "International Superstar Soccer Deluxe (USA).sfc"

ATTRIBUTES = ("acceleration", "speed", "shooting", "technique", "balance",
              "intelligence", "dribbling", "jumping", "stamina", "goalkeeping")
POSITIONS = ("GK", "DF", "MF", "FW")
SQUAD_SLOTS = 20

# (league, dataset club, display name, plate name,
#  home shirt/shorts/socks, away shirt/shorts/socks,
#  shirt_pattern, pattern_colour_15)
#
# The shirt patterns come from the cartridge's own library (see MODDING.md
# section 6c): "stripes" is both the classic thin-stripe pattern and the only
# shape these kits use. Pattern colour 15 is its stripe colour.
CLUBS = [
    # Premier League
    ("Premier League", "Arsenal", "Arsenal", "ARSENAL",
     "#EF0107", "#FFFFFF", "#FFFFFF", "#F2E8C9", "#1B2A5E", "#F2E8C9", None, None),
    ("Premier League", "Manchester City", "Manchester City", "MAN CITY",
     "#6CABDD", "#FFFFFF", "#6CABDD", "#1C2C5B", "#FFFFFF", "#1C2C5B", None, None),
    ("Premier League", "Liverpool", "Liverpool", "LIVERPOOL",
     "#C8102E", "#FFFFFF", "#C8102E", "#E8E2D0", "#111111", "#E8E2D0", None, None),
    ("Premier League", "Man Utd", "Manchester United", "MAN UTD",
     "#DA291C", "#FFFFFF", "#000000", "#F5E9D6", "#DA291C", "#F5E9D6", None, None),
    ("Premier League", "Chelsea", "Chelsea", "CHELSEA",
     "#034694", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FF6A00", "#FFFFFF", None, None),
    ("Premier League", "Spurs", "Tottenham Hotspur", "SPURS",
     "#FFFFFF", "#132257", "#132257", "#132257", "#FFFFFF", "#FFFFFF", None, None),
    ("Premier League", "Aston Villa", "Aston Villa", "ASTON VILLA",
     "#670E36", "#95BFE5", "#FFFFFF", "#D6E8F5", "#670E36", "#D6E8F5", None, None),

    # La Liga
    ("LALIGA", "Real Madrid", "Real Madrid", "REAL MADRID",
     "#FFFFFF", "#FFFFFF", "#FFFFFF", "#111111", "#FFFFFF", "#111111", None, None),
    ("LALIGA", "FC Barcelona", "FC Barcelona", "BARCELONA",
     "#A50044", "#004D98", "#A50044", "#F2E8C9", "#A50044", "#004D98",
     "stripes", "#004D98"),
    ("LALIGA", "Atletico de Madrid", "Atletico Madrid", "ATLETICO",
     "#CE3524", "#1B3A6B", "#CE3524", "#1B3A6B", "#CE3524", "#CE3524",
     "stripes", "#FFFFFF"),
    ("LALIGA", "Athletic Club", "Athletic Club", "ATHLETIC",
     "#EE2523", "#FFFFFF", "#000000", "#1F2A44", "#EE2523", "#1F2A44",
     "stripes", "#FFFFFF"),
    ("LALIGA", "Real Betis", "Real Betis", "REAL BETIS",
     "#0BB363", "#FFFFFF", "#0BB363", "#F4E9D0", "#0BB363", "#F4E9D0",
     "stripes", "#FFFFFF"),
    ("LALIGA", "Villarreal CF", "Villarreal CF", "VILLARREAL",
     "#FFE667", "#004B8D", "#FFE667", "#004B8D", "#FFE667", "#004B8D", None, None),
    ("LALIGA", "Real Sociedad", "Real Sociedad", "R.SOCIEDAD",
     "#0067B1", "#FFFFFF", "#0067B1", "#F2E6D8", "#0067B1", "#0067B1", None, None),

    # Serie A
    ("Serie A Enilive", "Lombardia FC", "Inter Milan", "INTER MILAN",
     "#101010", "#101010", "#0068A8", "#FFFFFF", "#0068A8", "#FFFFFF",
     "stripes", "#0068A8"),
    ("Serie A Enilive", "Milano FC", "AC Milan", "AC MILAN",
     "#FB090B", "#000000", "#000000", "#FFFFFF", "#FB090B", "#FFFFFF",
     "stripes", "#000000"),
    ("Serie A Enilive", "Juventus", "Juventus", "JUVENTUS",
     "#000000", "#FFFFFF", "#000000", "#F4F1E8", "#000000", "#F4F1E8",
     "stripes", "#FFFFFF"),
    ("Serie A Enilive", "SSC Napoli", "Napoli", "NAPOLI",
     "#12A0D7", "#FFFFFF", "#12A0D7", "#1B3A6B", "#12A0D7", "#1B3A6B", None, None),
    ("Serie A Enilive", "AS Roma", "AS Roma", "AS ROMA",
     "#8E1F2F", "#F0BC42", "#8E1F2F", "#F5EBD8", "#8E1F2F", "#8E1F2F", None, None),
    ("Serie A Enilive", "Bergamo Calcio", "Atalanta", "ATALANTA",
     "#1F4E9C", "#000000", "#1F4E9C", "#FFFFFF", "#1F4E9C", "#FFFFFF",
     "stripes", "#000000"),
    ("Serie A Enilive", "Como", "Como", "COMO",
     "#004A99", "#FFFFFF", "#004A99", "#F5E9D0", "#004A99", "#004A99", None, None),

    # Bundesliga
    ("Bundesliga", "FC Bayern Munchen", "Bayern Munich", "BAYERN",
     "#DC052D", "#FFFFFF", "#DC052D", "#1A1A1A", "#DC052D", "#1A1A1A", None, None),
    ("Bundesliga", "Borussia Dortmund", "Borussia Dortmund", "DORTMUND",
     "#FDE100", "#000000", "#FDE100", "#000000", "#FDE100", "#000000", None, None),
    ("Bundesliga", "Leverkusen", "Bayer Leverkusen", "LEVERKUSEN",
     "#E32221", "#000000", "#E32221", "#FFFFFF", "#E32221", "#FFFFFF", None, None),
    ("Bundesliga", "RB Leipzig", "RB Leipzig", "RB LEIPZIG",
     "#DD0741", "#FFFFFF", "#DD0741", "#1B2A5E", "#DD0741", "#1B2A5E", None, None),
    ("Bundesliga", "VfB Stuttgart", "VfB Stuttgart", "STUTTGART",
     "#FFFFFF", "#E32219", "#FFFFFF", "#E32219", "#FFFFFF", "#E32219", None, None),
    ("Bundesliga", "TSG Hoffenheim", "TSG Hoffenheim", "HOFFENHEIM",
     "#1C63B7", "#FFFFFF", "#1C63B7", "#FFFFFF", "#1C63B7", "#FFFFFF", None, None),
    ("Bundesliga", "Frankfurt", "Eintracht Frankfurt", "FRANKFURT",
     "#E1000F", "#000000", "#E1000F", "#FFFFFF", "#000000", "#FFFFFF", None, None),

    # Ligue 1
    ("Ligue 1 McDonald's", "Paris SG", "Paris Saint-Germain", "PARIS SG",
     "#004170", "#FFFFFF", "#004170", "#F0E6D2", "#004170", "#004170", None, None),
    ("Ligue 1 McDonald's", "Stade Rennais FC", "Stade Rennais", "RENNES",
     "#E2001A", "#000000", "#E2001A", "#FFFFFF", "#E2001A", "#FFFFFF", None, None),
    ("Ligue 1 McDonald's", "OL", "Olympique Lyonnais", "LYON",
     "#FFFFFF", "#1B3A6B", "#E2001A", "#1B3A6B", "#FFFFFF", "#1B3A6B", None, None),
    ("Ligue 1 McDonald's", "AS Monaco", "AS Monaco", "MONACO",
     "#E51B22", "#FFFFFF", "#E51B22", "#FFFFFF", "#E51B22", "#FFFFFF", None, None),
    ("Ligue 1 McDonald's", "LOSC Lille", "Lille", "LILLE",
     "#E01E28", "#1B2A5E", "#E01E28", "#FFFFFF", "#E01E28", "#FFFFFF", None, None),
    ("Ligue 1 McDonald's", "OM", "Marseille", "MARSEILLE",
     "#FFFFFF", "#2FAEE0", "#2FAEE0", "#2FAEE0", "#FFFFFF", "#2FAEE0", None, None),
    ("Ligue 1 McDonald's", "RC Lens", "RC Lens", "LENS",
     "#FFD700", "#D71920", "#FFD700", "#D71920", "#FFD700", "#D71920", None, None),

    # Rest of Europe: Fenerbahce takes the 36th team_id; the remaining six
    # are added through the new_team slots.
    ("Trendyol Super Lig", "Fenerbahce", "Fenerbahce", "FENERBAHCE",
     "#FFED00", "#0A1F5C", "#FFED00", "#0A1F5C", "#FFED00", "#0A1F5C",
     "stripes", "#0A1F5C"),
    ("Liga Portugal", "FC Porto", "FC Porto", "PORTO",
     "#0033A0", "#FFFFFF", "#0033A0", "#FFFFFF", "#0033A0", "#FFFFFF",
     "stripes", "#FFFFFF"),
    ("Liga Portugal", "SL Benfica", "SL Benfica", "BENFICA",
     "#DA291C", "#FFFFFF", "#DA291C", "#FFFFFF", "#DA291C", "#FFFFFF", None, None),
    ("Trendyol Super Lig", "Galatasaray", "Galatasaray", "GALATASARAY",
     "#FDB912", "#A32638", "#FDB912", "#A32638", "#FDB912", "#A32638",
     "stripes", "#A32638"),
    ("Eredivisie", "PSV", "PSV Eindhoven", "PSV",
     "#EE2523", "#FFFFFF", "#EE2523", "#1B2A5E", "#EE2523", "#1B2A5E",
     "stripes", "#FFFFFF"),
    ("Liga Portugal", "Sporting CP", "Sporting CP", "SPORTING",
     "#008057", "#FFFFFF", "#008057", "#FFFFFF", "#008057", "#FFFFFF", None, None),
    ("Hellas Liga", "Olympiacos FC", "Olympiacos", "OLYMPIACOS",
     "#DA291C", "#FFFFFF", "#DA291C", "#FFFFFF", "#DA291C", "#FFFFFF", None, None),
]

ADDED = {"FC Porto", "SL Benfica", "Galatasaray", "PSV", "Sporting CP",
         "Olympiacos FC"}

# The game's formation shapes, with the outfield bands each lines up.
# Keep in sync with ISSDNative/issd_formation.c; tests check the names.
FORMATION_ORDER = (
    "4-3-3", "4-2-3-1", "4-4-2", "3-5-2", "4-1-4-1",
    "4-4-2 diamond", "3-4-3", "3-4-2-1", "4-5-1", "5-3-2", "5-4-1",
)
FORMATION_SHAPES = {
    "4-4-2": (4, 4, 2),
    "4-4-2 diamond": (4, 4, 2),
    "4-3-3": (4, 3, 3),
    "4-2-3-1": (4, 5, 1),
    "4-1-4-1": (4, 5, 1),
    "4-5-1": (4, 5, 1),
    "3-5-2": (3, 5, 2),
    "3-4-3": (3, 4, 3),
    "3-4-2-1": (3, 4, 3),
    "5-3-2": (5, 3, 2),
    "5-4-1": (5, 4, 1),
    "4-2-4": (4, 2, 4),
    "3-3-4": (3, 3, 4),
    "2-3-5": (2, 3, 5),
}


def norm(text: str) -> str:
    """Fold accents and case so dataset spelling never breaks a lookup."""
    ascii_text = (unicodedata.normalize("NFKD", str(text))
                  .encode("ascii", "ignore").decode("ascii"))
    return " ".join(ascii_text.casefold().split())


def load_dataset(path: Path):
    with path.open(newline="", encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError("dataset %s has no rows" % path)
    by_club = defaultdict(list)
    for row in rows:
        if "men" not in norm(row.get("gender", "")):
            continue
        by_club[(norm(row["league"]), norm(row["club"]))].append(row)
    return rows, by_club


def rank_key(row):
    return (-int(row["overall_rating"]),
            -sum(int(row[a]) for a in ATTRIBUTES),
            int(row["player_id"]))


def make_player(row, slot):
    position = row["position"].strip()
    if position not in POSITIONS:
        raise ValueError("unknown position %r for %s" % (position, row))
    player = {
        "shirt_number": slot + 1,
        "name": row["issd_name"].strip(),
        "position": position,
    }
    skin = row.get("skin", "").strip().casefold()
    hair_color = row.get("hair_color", "").strip().casefold()
    if skin:
        player["skin"] = skin
    if hair_color:
        player["hair_color"] = hair_color
    hair_style = row.get("hair_style", "").strip()
    player["hair_style"] = 0 if position == "GK" else int(hair_style or 0)
    for attr in ATTRIBUTES:
        player[attr] = int(row[attr])
    return player


def rating_step(value):
    """Mirror validate_mod.rating_to_step: 0-99 scale to the 2..9 nibble band."""
    value = max(0, min(99, int(value)))
    return min(9, 2 + (value * 7 + 49) // 99)


def deficient_attributes(players):
    """Non-goalkeeping attributes that use only two stored steps in a squad."""
    bad = []
    for attr in ATTRIBUTES:
        if attr == "goalkeeping":
            continue
        if len({rating_step(p[attr]) for p in players}) <= 2:
            bad.append(attr)
    return bad


def pick_squad(rows):
    """Choose a formation and the best twenty players who fit it."""
    by_pos = {pos: sorted((r for r in rows if r["position"].strip() == pos),
                          key=rank_key)
              for pos in POSITIONS}
    if len(by_pos["GK"]) < 2:
        raise ValueError("club has fewer than two goalkeepers")

    best = None
    for order, formation in enumerate(FORMATION_ORDER):
        need_df, need_mf, need_fw = FORMATION_SHAPES[formation]
        if (len(by_pos["DF"]) < need_df or len(by_pos["MF"]) < need_mf or
                len(by_pos["FW"]) < need_fw):
            continue
        outfield = (by_pos["DF"][:need_df] + by_pos["MF"][:need_mf] +
                    by_pos["FW"][:need_fw])
        score = sum(int(r["overall_rating"]) for r in outfield)
        candidate = (-score, order, formation, outfield)
        if best is None or candidate < best:
            best = candidate
    if best is None:
        raise ValueError("club has no supported formation")

    _, _, formation, outfield = best
    starter_gk = by_pos["GK"][0]
    reserve_gk = by_pos["GK"][1]
    starters = [starter_gk] + outfield

    chosen_ids = {id(r) for r in starters + [reserve_gk]}
    remaining = sorted(
        (r for pos in ("DF", "MF", "FW") for r in by_pos[pos]
         if id(r) not in chosen_ids),
        key=rank_key,
    )
    if len(remaining) < SQUAD_SLOTS - 12:
        raise ValueError("club has fewer than twenty available players")
    subs = list(remaining[:SQUAD_SLOTS - 12])
    pool = remaining[SQUAD_SLOTS - 12:]

    # The validator warns when an attribute uses only two stored steps.
    # Starting elevens are mostly top-rated players whose attributes sit in
    # one band, so a lower-band substitute or two may be swapped in for
    # spread while keeping the squad as strong as possible.
    while True:
        squad_players = [make_player(r, i)
                         for i, r in enumerate(starters + [reserve_gk] + subs)]
        bad = deficient_attributes(squad_players)
        if not bad:
            break
        before = len(bad)
        best_swap = None
        for out_i, out_row in enumerate(subs):
            for in_i, in_row in enumerate(pool):
                trial = ([make_player(r, i) for i, r in enumerate(
                            starters + [reserve_gk] +
                            subs[:out_i] + [in_row] + subs[out_i + 1:])])
                after = len(deficient_attributes(trial))
                if after >= before:
                    continue
                loss = (sum(int(r["overall_rating"]) for r in subs)
                        - sum(int(r["overall_rating"])
                              for r in subs[:out_i] + [in_row] + subs[out_i + 1:]))
                key = (after, loss, out_i, in_i)
                if best_swap is None or key < best_swap:
                    best_swap = key
        if best_swap is None:
            break
        _, _, out_i, in_i = best_swap
        subs[out_i], pool[in_i] = pool[in_i], subs[out_i]

    squad_rows = starters + [reserve_gk] + subs
    assert len(squad_rows) == SQUAD_SLOTS
    average = sum(int(r["overall_rating"]) for r in starters) / 11.0
    players = [make_player(r, slot) for slot, r in enumerate(squad_rows)]
    return formation, players, average


def build_pack(dataset_path: Path):
    all_rows, by_club = load_dataset(dataset_path)
    teams = []
    next_id = 0
    for entry in CLUBS:
        (league, dataset_club, name, plate, shirt, shorts, socks,
         away_shirt, away_shorts, away_socks, pattern, pattern15) = entry
        rows = by_club.get((norm(league), norm(dataset_club)), [])
        if not rows:
            raise ValueError("no men's players for %s / %s" % (league, dataset_club))
        formation, players, average = pick_squad(rows)
        team = {}
        if dataset_club in ADDED:
            team["new_team"] = True
        else:
            team["team_id"] = next_id
            next_id += 1
        team["name"] = name
        team["plate_name"] = plate
        team["formation"] = formation
        team["tactics"] = "attacking" if average >= 81 else "balanced"
        team["shirt"] = shirt
        team["shorts"] = shorts
        team["socks"] = socks
        team["away_shirt"] = away_shirt
        team["away_shorts"] = away_shorts
        team["away_socks"] = away_socks
        if pattern:
            team["shirt_pattern"] = pattern
            team["pattern_colour_15"] = pattern15
        team["players"] = players
        teams.append(team)

    if next_id != 36 or len(CLUBS) - next_id != 6:
        raise AssertionError("expected 36 replacements and 6 added teams, got %d/%d"
                             % (next_id, len(CLUBS) - next_id))
    return {
        "name": "European Clubs 2026/27",
        "author": "ISSD Native (dataset by Poligraf)",
        "version": "1.0.0",
        "description": ("42 leading European clubs from the 26/27 dataset: "
                        "36 replace cartridge teams and six are added. "
                        "Squads, attributes, formations, look palettes, "
                        "home/away kits and striped shirt patterns included."),
        "teams": teams,
    }


def fit(pack, base_path):
    sys.path.insert(0, str(ROOT / "tools"))
    from convert_rom_hack import load_base
    from fit_looks import fit_pack
    from looks import Palettes

    _, rom = load_base(base_path)
    palettes = Palettes(rom)
    fit_pack(pack, palettes,
             report=lambda message: print("  " + message, file=sys.stderr))


TEAM_KEY_ORDER = (
    "new_team", "team_id", "name", "plate_name", "formation", "tactics",
    "shirt", "shorts", "socks", "away_shirt", "away_shorts", "away_socks",
    "shirt_pattern", "pattern_colour_12", "pattern_colour_13",
    "pattern_colour_14", "pattern_colour_15", "skin_tones", "players",
)
PLAYER_KEY_ORDER = (
    "shirt_number", "name", "position", "skin_tone", "hair_style",
) + ATTRIBUTES


def canonical_order(pack):
    """Write keys in the same order as the hand-authored packs."""
    for team in pack["teams"]:
        ordered = {key: team[key] for key in TEAM_KEY_ORDER if key in team}
        ordered.update({key: value for key, value in team.items()
                        if key not in ordered})
        team.clear()
        team.update(ordered)
        for player in team.get("players", []):
            ordered_player = {key: player[key] for key in PLAYER_KEY_ORDER
                              if key in player}
            ordered_player.update({key: value for key, value in player.items()
                                   if key not in ordered_player})
            player.clear()
            player.update(ordered_player)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--csv", default=str(DEFAULT_CSV),
                        help="the issue #7 CSV (default: tools/data/issd_players_cleaned.csv)")
    parser.add_argument("--out", default=str(DEFAULT_OUT),
                        help="output pack JSON")
    parser.add_argument("--base", help="retail cartridge used by fit_looks")
    parser.add_argument("--no-fit", action="store_true",
                        help="keep skin/hair_color labels instead of fitting")
    args = parser.parse_args(argv)

    pack = build_pack(Path(args.csv))
    if not args.no_fit:
        base = args.base
        if base is None:
            candidate = ROOT / RETAIL_NAME
            base = candidate if candidate.is_file() else None
        if base is None:
            print("error: retail cartridge not found; pass --base or --no-fit",
                  file=sys.stderr)
            return 1
        print("Fitting appearance against %s" % base, file=sys.stderr)
        fit(pack, base)
    canonical_order(pack)

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(pack, indent=2, ensure_ascii=False) + "\n",
                   encoding="utf-8", newline="\n")
    print("Wrote %s (%d teams, %d players)"
          % (out, len(pack["teams"]),
             sum(len(t["players"]) for t in pack["teams"])), file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
