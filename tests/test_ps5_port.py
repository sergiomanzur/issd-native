"""Static checks for the native PS5 port and its packaging workflow."""
from pathlib import Path
import json
import re
import struct

ROOT = Path(__file__).resolve().parents[1]
PS5 = ROOT / "ps5"


def test_ps5_title_metadata_and_icon():
    param = json.loads((PS5 / "sce_sys" / "param.json").read_text(encoding="utf-8"))
    assert re.fullmatch(r"PPSA\d{5}", param["titleId"])
    assert param["titleId"] == "PPSA19820"
    assert re.fullmatch(r"\d{5}", param["conceptId"])
    assert re.fullmatch(r"[A-Z]{2}\d{4}-PPSA\d{5}_00-[A-Z0-9]{16}", param["contentId"])
    assert param["titleId"] in param["contentId"]
    assert re.fullmatch(r"\d{2}\.\d{3}\.\d{3}", param["contentVersion"])
    assert re.fullmatch(r"\d{2}\.\d{2}", param["masterVersion"])
    assert param["applicationCategoryType"] == 0
    assert param["contentBadgeType"] == 1
    assert param["downloadDataSize"] > 0
    assert param["kernel"]["flexibleMemorySize"] == 268435456
    assert any(i["intentType"] == "launchActivity"
               for i in param.get("gameIntent", {}).get("permittedIntents", []))
    assert param["localizedParameters"]["en-US"]["titleName"] == "ISSD Native"

    icon = (PS5 / "sce_sys" / "icon0.png").read_bytes()
    assert icon[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack(">II", icon[16:24]) == (512, 512)


def test_ps5_presentation_backgrounds_are_valid_bc7_dds():
    for name in ("pic0.dds", "pic1.dds"):
        data = (PS5 / "sce_sys" / name).read_bytes()
        assert data[:4] == b"DDS "
        header_size = struct.unpack_from("<I", data, 4)[0]
        height, width = struct.unpack_from("<II", data, 12)
        mipmaps = struct.unpack_from("<I", data, 28)[0]
        format_id, dimension = struct.unpack_from("<II", data, 128)
        array_size = struct.unpack_from("<I", data, 140)[0]
        expected = 148 + width // 4 * (height // 4) * 16
        profile = (header_size, width, height, mipmaps, data[84:88],
                   format_id, dimension, array_size, len(data))
        assert profile == (124, 3840, 2160, 1, b"DX10", 98, 3, 1, expected)
    for source in ("background-source.png", "launch-background-source.png"):
        png = (PS5 / "sce_sys" / source).read_bytes()
        assert png[:8] == b"\x89PNG\r\n\x1a\n"
        assert struct.unpack(">II", png[16:24]) == (3840, 2160)
    assert (PS5 / "tools" / "make_presentation_assets.py").is_file()


def test_ps5_glue_is_registered_and_guarded():
    sources = (ROOT / "cmake" / "issd_sources.cmake").read_text(encoding="utf-8")
    assert "${ISSD_ROOT}/ISSDNative/issd_ps5.c" in sources
    header = (ROOT / "ISSDNative" / "issd_ps5.h").read_text(encoding="utf-8")
    assert "#ifdef ISSD_PS5" in header
    assert '"/download0"' in (ROOT / "ISSDNative" / "issd_ps5.c").read_text(encoding="utf-8")
    assert '"/app0/assets/rom/isss_deluxe.sfc"' in (
        ROOT / "ISSDNative" / "issd_ps5.c").read_text(encoding="utf-8")


def test_ps5_build_uses_verified_upstream_tools_and_pkg_validation():
    build = (PS5 / "tools" / "build.sh").read_text(encoding="utf-8")
    assert "setup-native-dependencies.sh" in build
    assert "setup-pacbrew-dependencies.sh" in build
    assert "fetch-ultrapack.sh" in build
    assert "--fpkg-build" in build
    assert "--fpkg-validate" in build
    assert "ISSD_PS5_ALLOW_MISSING_ROM" in build
    assert "sceKeyboardInit" in build

    sdk = (PS5 / "tools" / "setup-native-dependencies.sh").read_text(encoding="utf-8")
    assert "v0.42/ps5-payload-sdk.zip" in sdk
    assert "8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da" in sdk
    pacbrew = (PS5 / "tools" / "setup-pacbrew-dependencies.sh").read_text(encoding="utf-8")
    assert "version=v0.40.2" in pacbrew
    ultra = (PS5 / "tools" / "fetch-ultrapack.sh").read_text(encoding="utf-8")
    assert "version=3.0.0" in ultra
    assert "e5976f2f72555c15845b5579b84bdf370ae04c23401873d783a36b904b72ef57" in ultra


def test_runtime_shim_manifest_and_zip_open_modes():
    manifest = (PS5 / "runtime" / "libc.prx.sha256").read_text(encoding="utf-8")
    assert manifest.strip() == (
        "e6ff45d16adf687855cc3b33b0c8a4132b6504360b221e0a34c7e99fb3ba0036 *libc.prx")
    assert "zip-open-modes.py" in (PS5 / "tools" / "build.sh").read_text(encoding="utf-8")


def test_build_all_exposes_ps5_target():
    script = (ROOT / "build-all.sh").read_text(encoding="utf-8")
    assert "windows linux steamos android ps5" in script
    assert "build_ps5()" in script
    assert "ps5)     build_ps5" in script
    assert (ROOT / "scripts" / "build-ps5.sh").is_file()
