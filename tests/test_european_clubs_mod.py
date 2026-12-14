"""The European Clubs 2026/27 pack is built from the issue #7 dataset.

It fills all 42 team slots (36 replacements plus 6 added teams) with 20-player
squads, and carries the fitted look palettes and home/away kits.
"""
import csv
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "tools"))

import build_european_clubs_mod as builder  # noqa: E402


def load_pack():
    return json.loads((REPO / "mods/european_clubs_2026_27.json")
                      .read_text(encoding="utf-8"))


def test_shipped_dataset_is_the_issue_7_csv():
    path = REPO / "tools/data/issd_players_cleaned.csv"
    with path.open(newline="", encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    assert len(rows) == 19789
    assert "issd_name" in rows[0] and "overall_rating" in rows[0]


def test_pack_fills_all_42_team_slots():
    pack = load_pack()
    assert pack["name"] == "European Clubs 2026/27"
    teams = pack["teams"]
    assert len(teams) == 42
    replacements = [t for t in teams if not t.get("new_team")]
    added = [t for t in teams if t.get("new_team")]
    assert len(replacements) == 36
    assert len(added) == 6
    assert sorted(t["team_id"] for t in replacements) == list(range(36))
    assert all("team_id" not in t for t in added)

    for team in teams:
        assert len(team["players"]) == 20
        assert team["formation"] in builder.FORMATION_ORDER
        assert team["plate_name"] and len(team["plate_name"]) <= 12
        for key in ("shirt", "shorts", "socks",
                    "away_shirt", "away_shorts", "away_socks"):
            assert team[key].startswith("#") and len(team[key]) == 7, (team["name"], key)
        assert 1 <= len(team["skin_tones"]) <= 2
        assert all("skin_tone" in p for p in team["players"])


def test_squads_and_attributes_match_the_dataset():
    generated = builder.build_pack(REPO / "tools/data/issd_players_cleaned.csv")
    shipped = load_pack()
    assert len(generated["teams"]) == len(shipped["teams"]) == 42
    for gen_team, ship_team in zip(generated["teams"], shipped["teams"]):
        assert gen_team["name"] == ship_team["name"]
        assert gen_team["formation"] == ship_team["formation"]
        assert gen_team["tactics"] == ship_team["tactics"]
        for gen_player, ship_player in zip(gen_team["players"],
                                           ship_team["players"]):
            for key in ("shirt_number", "name", "position",
                        "hair_style") + builder.ATTRIBUTES:
                assert gen_player[key] == ship_player[key], (
                    ship_team["name"], ship_player["name"], key)
        assert [p["name"] for p in gen_team["players"]] == \
               [p["name"] for p in ship_team["players"]]


def test_pack_uses_away_kits_and_shirt_patterns():
    pack = load_pack()
    assert all("away_shirt" in team for team in pack["teams"])
    patterned = [team for team in pack["teams"]
                 if team.get("shirt_pattern") == "stripes"]
    assert len(patterned) >= 10
    for team in patterned:
        assert "pattern_colour_15" in team
