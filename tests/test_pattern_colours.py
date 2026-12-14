import subprocess
from pathlib import Path

from test_config_persistence import compile_c


def test_pattern_colours_chooses_among_the_cartridges_own_designs(tmp_path):
    repo = Path(__file__).resolve().parents[1]
    exe = tmp_path / "pattern_colours.exe"
    compile_c(exe, repo, [repo / "tests/test_pattern_colours.c",
                         repo / "ISSDNative/issd_mod_rom.c",
                         repo / "ISSDNative/issd_mod.c",
                         repo / "ISSDNative/issd_formation.c"],
              [repo / "ISSDNative"])
    result = subprocess.run([str(exe)], cwd=repo, capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "passed" in result.stdout
