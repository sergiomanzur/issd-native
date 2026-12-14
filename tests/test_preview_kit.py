"""tools/preview_kit.py draws a pack's kits and says which colours matter."""
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import preview_kit  # noqa: E402


def test_which_colours_each_pattern_uses():
    assert preview_kit.pattern_numbers(preview_kit.pattern_rows(24)) == [12, 14, 15]
    assert preview_kit.pattern_numbers(preview_kit.pattern_rows(31)) == [15]
    assert preview_kit.pattern_numbers(preview_kit.pattern_rows(36)) == [13]
    assert preview_kit.pattern_rows("stripes") == preview_kit.pattern_rows(31)
    assert preview_kit.pattern_rows("none") is None
    assert preview_kit.pattern_rows(2) is None            # England is plain
    assert preview_kit.pattern_rows(99) is None           # out of range


def test_writes_a_png_per_team(tmp_path):
    pack = tmp_path / "p.json"
    pack.write_text(json.dumps({"name": "P", "teams": [
        {"team_id": 16, "name": "North Macedonia", "shirt": "#D20000",
         "away_shirt": "#FFFFFF", "shirt_pattern": 24,
         "pattern_colour_12": "#FFD800"},
        {"team_id": 5, "name": "Untouched"}]}))
    out = tmp_path / "out"
    r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "preview_kit.py"),
                        str(pack), "--out", str(out)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    png = (out / "North_Macedonia.png").read_bytes()
    assert png.startswith(b"\x89PNG\r\n\x1a\n")
    assert not (out / "Untouched.png").exists()
    assert "pattern_colour_14" in r.stdout and "pattern_colour_15" in r.stdout
