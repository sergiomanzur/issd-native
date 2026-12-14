"""End-to-end runtime verification for cartridge mods & interpreter-everywhere mode.

Exercises the built ISSDNative executable against synthetic ROM hacks created in
tmp_path (never committed to the repo):
  1. An expanded 3 MB LoROM + battery SRAM hack of ISS Deluxe with custom code
     in expanded bank $C0 (past 2 MB) reached via a modified NMI vector,
     distributed as an IPS cartridge pack via tools/convert_rom_hack.py.
  2. The same modified-code expanded hack packaged as a BPS v1 cartridge pack.
  3. A standalone 64 KB HiROM + SRAM (.smc with 512-byte copier header) WAI-loop
     cartridge image pack, proving arbitrary SNES layouts and main loops execute
     cleanly without retail-hook interference.
"""
import hashlib
import json
import subprocess
import sys
import time
import zlib
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
RETAIL_NAME = "International Superstar Soccer Deluxe (USA).sfc"
RETAIL_SIZE = 2_097_152
COPIER_HEADER = 512


def _find_binary():
    for candidate in (REPO / "build" / "ISSDNative.exe",
                      REPO / "build" / "ISSDNative"):
        if candidate.is_file():
            return candidate
    return None


def _normalized_retail(rom_path):
    data = rom_path.read_bytes()
    if len(data) == RETAIL_SIZE + COPIER_HEADER:
        data = data[COPIER_HEADER:]
    if len(data) != RETAIL_SIZE:
        pytest.skip("retail ROM size mismatch")
    return data


def _build_expanded_issd_code_hack(retail):
    """Expand retail ISSD 2 MB -> 3 MB with SRAM + custom bank-$C0 NMI hook.

    The custom code at $C0:8000 (file 0x200000, beyond retail 2 MB):
      - writes 'HACK' to $7F:FFF0..$7F:FFF3
      - writes 0x5A to LoROM SRAM $70:0000 and reads it back
      - increments a 16-bit counter at $7F:FFF6
      - stores 0xCAFE at $7F:FFF4 if SRAM readback succeeded
      - chains via JML $8080E0 into retail ISSD NMI
    """
    hack = bytearray(retail) + bytearray(0x100000)  # 3 MB
    hack[0x7FD6] = 0x02  # ROM + RAM + Battery (SRAM)
    hack[0x7FD8] = 0x03  # 8 KB SRAM (0x400 << 3)

    # Assemble 65816 routine at file 0x200000 (LoROM $40:8000 / $C0:8000):
    #   PHP                  ; 08
    #   PHA                  ; 48  (save A width-safe via SEP/REP after)
    #   SEP #$30             ; E2 30 (8-bit A/X/Y)
    #   LDA #'H' ; STA $7FFFF0
    #   LDA #'A' ; STA $7FFFF1
    #   LDA #'C' ; STA $7FFFF2
    #   LDA #'K' ; STA $7FFFF3
    #   LDA #$5A ; STA $700000  (LoROM SRAM write)
    #   LDA #$00
    #   LDA $700000             (LoROM SRAM readback)
    #   CMP #$5A ; BNE skip
    #   LDA #$FE ; STA $7FFFF4
    #   LDA #$CA ; STA $7FFFF5
    # skip:
    #   LDA $7FFFF6 ; INC A ; STA $7FFFF6
    #   PLP                  ; 28  (restore M/X before PLA? Better: REP #$30; PHA; ...; REP #$30; PLA; PLP)
    code = bytearray([
        0x08,                    # PHP
        0xC2, 0x30,              # REP #$30 (16-bit A/X/Y so PHA saves full 16-bit A)
        0x48,                    # PHA
        0xE2, 0x20,              # SEP #$20 (8-bit A)
        0xA9, ord('H'), 0x8F, 0xF0, 0xFF, 0x7F,  # STA $7FFFF0
        0xA9, ord('A'), 0x8F, 0xF1, 0xFF, 0x7F,  # STA $7FFFF1
        0xA9, ord('C'), 0x8F, 0xF2, 0xFF, 0x7F,  # STA $7FFFF2
        0xA9, ord('K'), 0x8F, 0xF3, 0xFF, 0x7F,  # STA $7FFFF3
        0xA9, 0x5A,     0x8F, 0x00, 0x00, 0x70,  # STA $700000 (LoROM SRAM)
        0xA9, 0x00,                              # LDA #$00
        0xAF, 0x00, 0x00, 0x70,                  # LDA $700000 (readback)
        0xC9, 0x5A,                              # CMP #$5A
        0xD0, 0x0C,                              # BNE +12 (skip 0xCAFE store)
        0xA9, 0xFE,     0x8F, 0xF4, 0xFF, 0x7F,  # STA $7FFFF4
        0xA9, 0xCA,     0x8F, 0xF5, 0xFF, 0x7F,  # STA $7FFFF5
        0xAF, 0xF6, 0xFF, 0x7F,                  # LDA $7FFFF6
        0x1A,                                    # INC A
        0x8F, 0xF6, 0xFF, 0x7F,                  # STA $7FFFF6
        0xC2, 0x30,                              # REP #$30
        0x68,                                    # PLA
        0x28,                                    # PLP
        0x5C, 0xE0, 0x80, 0x80,                  # JML $8080E0 (original NMI)
    ])
    hack[0x200000:0x200000 + len(code)] = code

    # Retail NMI vector $00:FFEA points to $FF9B (`5C E0 80 80`, JML $8080E0).
    # Redirect that 4-byte trampoline to JML $C08000 (`5C 00 80 C0`).
    assert hack[0x7F9B:0x7F9F] == b"\x5C\xE0\x80\x80", (
        "unexpected retail NMI trampoline bytes")
    hack[0x7F9B:0x7F9F] = b"\x5C\x00\x80\xC0"
    return bytes(hack)


def _make_simple_bps(src, tgt):
    """Build a valid BPS v1 patch for synthetic test images."""
    def vlq(v):
        out = bytearray()
        while True:
            x = v & 0x7F
            v >>= 7
            if v == 0:
                out.append(x | 0x80)
                return bytes(out)
            out.append(x)
            v -= 1

    # Emit minimal changed ranges using SourceRead + TargetRead.
    body = bytearray(b"BPS1")
    body += vlq(len(src)) + vlq(len(tgt)) + vlq(0)
    common = min(len(src), len(tgt))
    i = 0
    while i < common:
        if src[i] == tgt[i]:
            j = i + 1
            while j < common and src[j] == tgt[j]:
                j += 1
            body += vlq(((j - i - 1) << 2) | 0)  # SourceRead
            i = j
        else:
            j = i + 1
            while j < common and src[j] != tgt[j]:
                j += 1
            body += vlq(((j - i - 1) << 2) | 1)  # TargetRead
            body += tgt[i:j]
            i = j
    if len(tgt) > common:
        tail = tgt[common:]
        # Encode non-zero prefix literally and zero fill via TargetCopy.
        nz_end = len(tail)
        while nz_end > 0 and tail[nz_end - 1] == 0:
            nz_end -= 1
        if nz_end > 0:
            body += vlq(((nz_end - 1) << 2) | 1)
            body += tail[:nz_end]
        zeros = len(tail) - nz_end
        if zeros > 0:
            body += vlq(((1 - 1) << 2) | 1) + b"\x00"
            if zeros > 1:
                # TargetCopy from (common + nz_end)
                body += vlq(((zeros - 2) << 2) | 3)
                body += vlq((common + nz_end) << 1)

    body += (zlib.crc32(src) & 0xFFFFFFFF).to_bytes(4, "little")
    body += (zlib.crc32(tgt) & 0xFFFFFFFF).to_bytes(4, "little")
    body += (zlib.crc32(body) & 0xFFFFFFFF).to_bytes(4, "little")
    return bytes(body)


def _build_hirom_sram_smc():
    """Minimal 64 KB HiROM + SRAM (.smc with 512-byte copier header)."""
    rom = bytearray(65536)
    # HiROM header at 0xFFC0:
    title = b"HIROM SRAM WAI TEST  "
    rom[0xFFC0:0xFFD5] = title
    rom[0xFFD5] = 0x31  # Fast HiROM
    rom[0xFFD6] = 0x02  # ROM + RAM + Battery (SRAM)
    rom[0xFFD7] = 0x06  # 64 KB ROM
    rom[0xFFD8] = 0x03  # 8 KB SRAM
    rom[0xFFD9] = 0x01  # USA
    rom[0xFFDC:0xFFE0] = b"\xFF\xFF\x00\x00"
    # Vectors: RESET=$8000, Native NMI=$8040
    rom[0xFFFC:0xFFFE] = (0x8000).to_bytes(2, "little")
    rom[0xFFEA:0xFFEC] = (0x8040).to_bytes(2, "little")

    # RESET at $00:8000 (file 0x8000 in HiROM):
    #   CLC; XCE; SEI; REP #$10; SEP #$20
    #   LDX #$01FF; TXS
    #   LDA #$A5; STA $306000 (HiROM SRAM write)
    #   LDA #$00; LDA $306000 (readback)
    #   STA $0102
    #   STZ $0100; STZ $0101
    #   LDA #$0F; STA $2100 (screen on, full brightness)
    #   LDA #$80; STA $4200 (enable NMI)
    # loop:
    #   WAI
    #   BRA loop
    reset = bytes([
        0x18, 0xFB, 0x78,                    # CLC; XCE; SEI
        0xC2, 0x10, 0xE2, 0x20,              # REP #$10; SEP #$20
        0xA2, 0xFF, 0x01, 0x9A,              # LDX #$01FF; TXS
        0xA9, 0xA5, 0x8F, 0x00, 0x60, 0x30,  # LDA #$A5; STA $306000
        0xA9, 0x00,                          # LDA #$00
        0xAF, 0x00, 0x60, 0x30,              # LDA $306000
        0x8D, 0x02, 0x01,                    # STA $0102
        0x9C, 0x00, 0x01, 0x9C, 0x01, 0x01,  # STZ $0100; STZ $0101
        0xA9, 0x0F, 0x8D, 0x00, 0x21,        # LDA #$0F; STA $2100
        0xA9, 0x80, 0x8D, 0x00, 0x42,        # LDA #$80; STA $4200
        0xCB,                                # WAI
        0x80, 0xFD,                          # BRA -3 (back to WAI)
    ])
    rom[0x8000:0x8000 + len(reset)] = reset

    # NMI at $00:8040 (file 0x8040 in HiROM):
    #   PHP; SEP #$20; LDA $4210; INC $0100; BNE +3; INC $0101; PLP; RTI
    nmi = bytes([
        0x08,                    # PHP
        0xE2, 0x20,              # SEP #$20
        0xAD, 0x10, 0x42,        # LDA $4210
        0xEE, 0x00, 0x01,        # INC $0100
        0xD0, 0x03,              # BNE +3
        0xEE, 0x01, 0x01,        # INC $0101
        0x28,                    # PLP
        0x40,                    # RTI
    ])
    rom[0x8040:0x8040 + len(nmi)] = nmi
    return b"\x00" * COPIER_HEADER + bytes(rom)


def test_expanded_modified_code_ips_and_bps_packs_execute(tmp_path):
    exe = _find_binary()
    rom = REPO / RETAIL_NAME
    if not exe or not rom.is_file():
        pytest.skip("requires built ISSDNative binary and retail ROM")

    retail = _normalized_retail(rom)
    hack_bytes = _build_expanded_issd_code_hack(retail)
    hack_sfc = tmp_path / "expanded_code_hack.sfc"
    hack_sfc.write_bytes(hack_bytes)

    # 1) Convert via tools/convert_rom_hack.py into an IPS cartridge pack.
    mods_dir = tmp_path / "mods"
    stem = mods_dir / "expanded_code"
    conv_res = subprocess.run(
        [sys.executable, str(REPO / "tools/convert_rom_hack.py"),
         "--rom", str(hack_sfc), "--name", "Expanded Code Hack",
         "--out", str(stem), "--base", str(rom)],
        cwd=REPO, capture_output=True, text=True,
    )
    assert conv_res.returncode == 0, conv_res.stdout + conv_res.stderr

    cfg = tmp_path / "ips.cfg"
    cfg.write_text(
        "active_mod_packs=Expanded Code Hack\n"
        "aspect_ratio=2\n",
        encoding="utf-8",
    )
    state_prefix = tmp_path / "ips_state"
    t0 = time.perf_counter()
    run = subprocess.run(
        [str(exe), "--headless", "--frames", "120",
         "--rom", str(rom), "--mods-dir", str(mods_dir),
         "--config", str(cfg), "--dump-state", str(state_prefix)],
        cwd=tmp_path, capture_output=True, text=True,
    )
    dt = time.perf_counter() - t0
    assert run.returncode == 0, run.stdout + run.stderr
    assert "Cartridge mod mode (interpreter-everywhere)" in run.stdout, run.stdout
    ram = Path(str(state_prefix) + ".wram").read_bytes()
    assert ram[0x1FFF0:0x1FFF4] == b"HACK", "bank-$C0 modified code did not execute"
    assert ram[0x1FFF4:0x1FFF6] == b"\xFE\xCA", "LoROM SRAM write/readback failed"
    assert ram[0x1FFF6] == 120, f"expected 120 NMI ticks, got {ram[0x1FFF6]}"
    assert dt < 15.0, f"interpreter-everywhere too slow: {dt:.2f}s for 120 frames"

    # 2) Package the same expanded hack as a BPS v1 cartridge pack.
    bps_file = tmp_path / "expanded.bps"
    bps_file.write_bytes(_make_simple_bps(retail, hack_bytes))
    bps_mods = tmp_path / "bps_mods"
    bps_stem = bps_mods / "bps_code"
    bps_conv = subprocess.run(
        [sys.executable, str(REPO / "tools/convert_rom_hack.py"),
         "--bps", str(bps_file), "--name", "BPS Code Hack",
         "--out", str(bps_stem), "--base", str(rom)],
        cwd=REPO, capture_output=True, text=True,
    )
    assert bps_conv.returncode == 0, bps_conv.stdout + bps_conv.stderr

    cfg_bps = tmp_path / "bps.cfg"
    cfg_bps.write_text("active_mod_packs=BPS Code Hack\n", encoding="utf-8")
    state_bps = tmp_path / "bps_state"
    run_bps = subprocess.run(
        [str(exe), "--headless", "--frames", "60",
         "--rom", str(rom), "--mods-dir", str(bps_mods),
         "--config", str(cfg_bps), "--dump-state", str(state_bps)],
        cwd=tmp_path, capture_output=True, text=True,
    )
    assert run_bps.returncode == 0, run_bps.stdout + run_bps.stderr
    ram2 = Path(str(state_bps) + ".wram").read_bytes()
    assert ram2[0x1FFF0:0x1FFF4] == b"HACK"
    assert ram2[0x1FFF4:0x1FFF6] == b"\xFE\xCA"
    assert ram2[0x1FFF6] == 60


def _build_exhirom_6mb_sram():
    """Minimal 6 MB ExHiROM + SRAM image (header at 0x40FFC0, banks $C0 and $40)."""
    rom = bytearray(6 * 1024 * 1024)
    # Place distinct markers in lower 4 MB ($C0:0100 -> file 0x000100)
    # and upper 2 MB ($40:0100 -> file 0x400100).
    rom[0x000100] = 0x33
    rom[0x400100] = 0x77

    # ExHiROM header at 0x40FFC0 ($00:FFC0):
    rom[0x40FFC0:0x40FFD5] = b"EXHIROM 6MB TEST     "
    rom[0x40FFD5] = 0x35  # Fast ExHiROM
    rom[0x40FFD6] = 0x02  # ROM + RAM + Battery (SRAM)
    rom[0x40FFD7] = 0x0D  # 8 MB ceiling (6 MB image padded/mirrored)
    rom[0x40FFD8] = 0x03  # 8 KB SRAM
    rom[0x40FFD9] = 0x01  # USA
    rom[0x40FFDC:0x40FFE0] = b"\xFF\xFF\x00\x00"
    rom[0x40FFFC:0x40FFFE] = (0x8000).to_bytes(2, "little")
    rom[0x40FFEA:0x40FFEC] = (0x8050).to_bytes(2, "little")

    # RESET at $00:8000 (file 0x408000 in ExHiROM):
    reset = bytes([
        0x18, 0xFB, 0x78,                    # CLC; XCE; SEI
        0xC2, 0x10, 0xE2, 0x20,              # REP #$10; SEP #$20
        0xA2, 0xFF, 0x01, 0x9A,              # LDX #$01FF; TXS
        0xAF, 0x00, 0x01, 0xC0,              # LDA $C00100 (file 0x000100 -> 0x33)
        0x8D, 0x10, 0x01,                    # STA $0110
        0xAF, 0x00, 0x01, 0x40,              # LDA $400100 (file 0x400100 -> 0x77)
        0x8D, 0x11, 0x01,                    # STA $0111
        0xA9, 0x9C, 0x8F, 0x00, 0x60, 0x80,  # LDA #$9C; STA $806000 (ExHiROM SRAM)
        0xA9, 0x00,                          # LDA #$00
        0xAF, 0x00, 0x60, 0x80,              # LDA $806000 (readback)
        0x8D, 0x12, 0x01,                    # STA $0112
        0x9C, 0x00, 0x01, 0x9C, 0x01, 0x01,  # STZ $0100; STZ $0101
        0xA9, 0x0F, 0x8D, 0x00, 0x21,        # LDA #$0F; STA $2100
        0xA9, 0x80, 0x8D, 0x00, 0x42,        # LDA #$80; STA $4200
        0xCB,                                # WAI
        0x80, 0xFD,                          # BRA -3
    ])
    rom[0x408000:0x408000 + len(reset)] = reset

    # NMI at $00:8050 (file 0x408050 in ExHiROM):
    nmi = bytes([
        0x08,                    # PHP
        0xE2, 0x20,              # SEP #$20
        0xAD, 0x10, 0x42,        # LDA $4210
        0xEE, 0x00, 0x01,        # INC $0100
        0xD0, 0x03,              # BNE +3
        0xEE, 0x01, 0x01,        # INC $0101
        0x28,                    # PLP
        0x40,                    # RTI
    ])
    rom[0x408050:0x408050 + len(nmi)] = nmi
    return bytes(rom)


def test_exhirom_6mb_and_modified_retail_bank_execute(tmp_path):
    exe = _find_binary()
    rom = REPO / RETAIL_NAME
    if not exe or not rom.is_file():
        pytest.skip("requires built ISSDNative binary and retail ROM")

    # 1) Standalone 6 MB ExHiROM + SRAM cartridge pack
    mods_dir = tmp_path / "exhirom_mods"
    mods_dir.mkdir()
    ex_bytes = _build_exhirom_6mb_sram()
    (mods_dir / "exhirom_demo.sfc").write_bytes(ex_bytes)
    (mods_dir / "exhirom_demo.json").write_text(
        json.dumps({
            "name": "ExHiROM 6MB Demo",
            "cartridge": {
                "image": "exhirom_demo.sfc",
                "sha256": hashlib.sha256(ex_bytes).hexdigest(),
            },
        }),
        encoding="utf-8",
    )
    cfg = tmp_path / "exhirom.cfg"
    cfg.write_text("active_mod_packs=ExHiROM 6MB Demo\n", encoding="utf-8")
    state_ex = tmp_path / "exhirom_state"
    run = subprocess.run(
        [str(exe), "--headless", "--frames", "20",
         "--rom", str(rom), "--mods-dir", str(mods_dir),
         "--config", str(cfg), "--dump-state", str(state_ex)],
        cwd=tmp_path, capture_output=True, text=True,
    )
    assert run.returncode == 0, run.stdout + run.stderr
    assert "cartType: 9" in run.stdout, run.stdout
    ram = Path(str(state_ex) + ".wram").read_bytes()
    assert ram[0x0110] == 0x33, f"ExHiROM lower 4 MB ($C0:0100) mismatch: {ram[0x0110]:#x}"
    assert ram[0x0111] == 0x77, f"ExHiROM upper 2 MB ($40:0100) mismatch: {ram[0x0111]:#x}"
    assert ram[0x0112] == 0x9C, f"ExHiROM SRAM ($80:6000) mismatch: {ram[0x0112]:#x}"
    assert (ram[0x0100] | (ram[0x0101] << 8)) == 20

    # 2) Patch code directly inside precompiled retail bank $80 ($80:80D4)
    #    and verify the patched instructions run instead of retail AOT C.
    retail = _normalized_retail(rom)
    hack = bytearray(_build_expanded_issd_code_hack(retail))
    hack[0x00D4:0x00D4 + 12] = bytes([
        0xE2, 0x20,              # SEP #$20
        0xA9, 0x42,              # LDA #$42
        0x8F, 0xF8, 0xFF, 0x7F,  # STA $7FFFF8
        0xC2, 0x20,              # REP #$20
        0x80, 0xFE,              # BRA -2
    ])
    patched_sfc = tmp_path / "patched_bank80.sfc"
    patched_sfc.write_bytes(bytes(hack))
    state_b80 = tmp_path / "bank80_state"
    run_b80 = subprocess.run(
        [str(exe), "--headless", "--frames", "40",
         "--rom", str(patched_sfc), "--dump-state", str(state_b80)],
        cwd=tmp_path, capture_output=True, text=True,
    )
    assert run_b80.returncode == 0, run_b80.stdout + run_b80.stderr
    assert "Cartridge mod mode (interpreter-everywhere)" in run_b80.stdout, run_b80.stdout
    ram_b80 = Path(str(state_b80) + ".wram").read_bytes()
    assert ram_b80[0x1FFF0:0x1FFF4] == b"HACK"
    assert ram_b80[0x1FFF8] == 0x42, "modified bank-$80 routine did not execute"
    assert ram_b80[0x1FFF6] == 40


def test_hirom_sram_smc_wai_cartridge_pack_executes(tmp_path):
    exe = _find_binary()
    rom = REPO / RETAIL_NAME
    if not exe or not rom.is_file():
        pytest.skip("requires built ISSDNative binary and retail ROM")

    mods_dir = tmp_path / "hirom_mods"
    mods_dir.mkdir()
    smc_bytes = _build_hirom_sram_smc()
    (mods_dir / "hirom_demo.smc").write_bytes(smc_bytes)
    headerless_sha = hashlib.sha256(smc_bytes[COPIER_HEADER:]).hexdigest()
    (mods_dir / "hirom_demo.json").write_text(
        json.dumps({
            "name": "HiROM SRAM Demo",
            "cartridge": {
                "image": "hirom_demo.smc",
                "sha256": headerless_sha,
            },
        }),
        encoding="utf-8",
    )
    cfg = tmp_path / "hirom.cfg"
    cfg.write_text("active_mod_packs=HiROM SRAM Demo\n", encoding="utf-8")
    state_hirom = tmp_path / "hirom_state"
    run = subprocess.run(
        [str(exe), "--headless", "--frames", "30",
         "--rom", str(rom), "--mods-dir", str(mods_dir),
         "--config", str(cfg), "--dump-state", str(state_hirom)],
        cwd=tmp_path, capture_output=True, text=True,
    )
    assert run.returncode == 0, run.stdout + run.stderr
    assert "cartType: 2" in run.stdout, run.stdout
    ram = Path(str(state_hirom) + ".wram").read_bytes()
    nmi_count = ram[0x0100] | (ram[0x0101] << 8)
    assert nmi_count == 30, f"expected 30 HiROM NMI ticks, got {nmi_count}"
    assert ram[0x0102] == 0xA5, f"HiROM SRAM readback failed: got 0x{ram[0x0102]:02X}"
