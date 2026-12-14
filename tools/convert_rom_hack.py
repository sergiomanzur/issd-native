#!/usr/bin/env python3
"""Turn a ROM hack into a cartridge pack, with a compatibility report.

    python tools/convert_rom_hack.py --rom "World Cup 2026.sfc" \
        --name "World Cup 2026" --author "..." --version "1.0.0"

    python tools/convert_rom_hack.py --ips "world_cup_2026.ips" --name "..."
    python tools/convert_rom_hack.py --bps "world_cup_2026.bps" --name "..."
    python tools/convert_rom_hack.py --patch "world_cup_2026.bps" --name "..."

A cartridge pack is a flat `mods/<slug>.json` whose `cartridge` block points at
a patch beside it (`mods/<slug>/<slug>.ips` or `.bps`). The patch is applied to
the user's own verified retail ROM at load time, so no ROM or hack bytes are
ever part of a pack we commit. A full hack image passed with `--rom` is diffed
against the retail base to produce an IPS patch; a 512-byte copier header on
the input is dropped automatically.

Cartridge packs run in **interpreter-everywhere mode** in ISSD Native: modified
code, relocated data tables, expanded ROM banks (up to 8 MB), LoROM / HiROM /
ExHiROM layouts, and battery SRAM all execute directly from the substituted
cartridge bytes instead of precompiled retail C.

`REPORT.md` summarizes everything the hack modifies: known ISSD data tables,
boot/NMI/deny-listed routines, modified code / relocated / expanded regions,
cartridge header fields, and pack free-space overlap.
"""
import argparse
import hashlib
import json
import re
import sys
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]

# The retail cartridge. Patches are always applied to this verified base.
RETAIL_NAME = "International Superstar Soccer Deluxe (USA).sfc"
RETAIL_SIZE = 2_097_152
RETAIL_SHA256 = "d2fe66c1ce66c65ce14e478c94be2e616f9e2cad374b5783a6a64d3c1a99cfa9"
HEADER_SIZE = 512
IMAGE_SIZE = RETAIL_SIZE

MIN_CARTRIDGE_SIZE = 32_768
MAX_CARTRIDGE_SIZE = 8 * 1024 * 1024

# Boot/NMI live in the first page of bank $80 in retail LoROM layout.
BOOT_AREA = (0x0000, 0x0200)

DENY_LIST = REPO / "recomp" / "aot_boot_deny.txt"

# Changed runs closer than this are reported and encoded as one region.
MERGE_GAP = 16
# A run at least this long is cheaper as IPS RLE (8 bytes) than literal (5 + n).
RLE_MIN = 16

MAX_RECORD = 0xFFFF
IPS_EOF_OFFSET = 0x454F46  # b"EOF" as a 24-bit big-endian offset


class ConversionError(Exception):
    """A hack the loader would refuse, or a base that is not the retail ROM."""


class Region:
    __slots__ = ("name", "start", "end", "citation", "free")

    def __init__(self, name, start, end, citation, free=False):
        self.name = name
        self.start = start
        self.end = end
        self.citation = citation
        self.free = free


KNOWN_REGIONS = (
    Region("cell table", 0x00DA3F, 0x00DA3F + 42,
           "ISSDNative/issd_mod_rom.c ROM_CELL_TABLE 0xDA3F, 42 doubled "
           "team indices"),
    Region("kit pointer tables", 0x01027A, 0x010326,
           "ISSDNative/issd_mod_rom.c ROM_KIT_PTRS_HOME 0x1027A / "
           "ROM_KIT_PTRS_AWAY 0x102D0, 43 x 2 bytes each"),
    Region("tone pointer tables", 0x01037C, 0x010428,
           "ISSDNative/issd_mod_rom.c ROM_TONE1_SKIN_PTRS 0x1037C / "
           "ROM_TONE1_HAIR_PTRS 0x103D2, 43 x 2 bytes each"),
    Region("head combo index", 0x01795F, 0x01795F + 42 * 2,
           "ISSDNative/issd_mod_rom.c ROM_HEAD_INDEX 0x1795F, two head bytes "
           "per team (DATA_82F95F)"),
    Region("bank $82 free space ($82:FB5D)", 0x017B5D, 0x018000,
           "ISSDNative/issd_mod_rom.c ROM_FREE_BANK82 0x17B5D, 1187 bytes "
           "extended stadiums write into - pack free space", free=True),
    Region("stadium pitches", 0x017AED, 0x017AED + 8 * 2,
           "ISSDNative/issd_mod_rom.c ROM_STADIUM_PITCH_BASE 0x17AED, "
           "8 (length, width) pairs"),
    Region("roster names", 0x03818E, 0x03818E + 36 * 20 * 8,
           "ISSDNative/issd_mod_rom.c ROM_NAME_BASE 229774 (0x3818E); names "
           "run out at 36 squads - 36 x 20 x 8 bytes"),
    Region("roster pointer tables", 0x038138, 0x038138 + 43 * 2,
           "ISSDNative/issd_mod_rom.c ROM_ROSTER_PTRS 0x38138, 43 x 2 bytes"),
    Region("roster pointer table copy", 0x0398AE, 0x0398AE + 43 * 2,
           "ISSDNative/issd_mod_rom.c ROM_ROSTER_PTRS_COPY 0x398AE, "
           "43 x 2 bytes"),
    Region("stadium names", 0x03CA9B, 0x03CA9B + 8 * 7,
           "ISSDNative/issd_mod_rom.c ROM_STADIUM_NAME_BASE 0x3CA9B, "
           "8 x 7 bytes"),
    Region("bank $87 free space ($87:FAC8)", 0x03FAC8, 0x040000,
           "ISSDNative/issd_mod_rom.c ROM_FREE_BANK87 0x3FAC8, 1336 bytes "
           "extended stadium names write into - pack free space", free=True),
    Region("added-roster space ($87:FC40)", 0x03FC40, 0x040000,
           "ISSDNative/issd_mod_rom.c ROM_ADDED_ROSTERS 0x3FC40, six "
           "20-player squads at the tail of bank $87 - pack free space",
           free=True),
    Region("kit records", 0x0483C0, 0x0483C0 + 84 * 34,
           "ISSDNative/issd_mod_rom.c ROM_KIT_BASE 0x483C0, 84 records x "
           "34 bytes (ROM_KIT_STRIDE)"),
    Region("head combo palettes", 0x04DD6A, 0x04DE8A,
           "ISSDNative/issd_mod_rom.c ROM_HEAD_COMBO_SKIN 0x4DD6C, twelve "
           "24-byte records from 0x4DD6A (DATA_89DD6A)"),
    Region("tone-1 free space ($89:FA42)", 0x04FA42, 0x050000,
           "ISSDNative/issd_mod_rom.c ROM_TONE1_FREE_BASE 0x4FA42..0x50000, "
           "alternate skin/hair palettes write here - pack free space",
           free=True),
    Region("roster attributes", 0x050000, 0x050000 + 42 * 20 * 7,
           "ISSDNative/issd_mod_rom.c ROM_ATTR_BASE 327680 (0x50000), "
           "42 teams x 20 players x 7 bytes"),
    Region("formation pointer table", 0x05EF48, 0x05EF48 + 36 * 2,
           "ISSDNative/issd_mod_rom.c ROM_FORMATION_PTRS 0x5EF48, one 16-bit "
           "pointer per team into bank $8B"),
    Region("formation records", 0x05EF9E, 0x05EF9E + 36 * 31,
           "ISSDNative/issd_mod_rom.c note: records packed from $8B:EF9E, "
           "36 x 31 bytes (label, ten positions, ten roles)"),
)

HEADER_FIELDS = (
    ("title", 0x00, 0x15),
    ("mapping", 0x15, 0x16),
    ("cartridge type", 0x16, 0x17),
    ("ROM size", 0x17, 0x18),
    ("SRAM size", 0x18, 0x19),
    ("country", 0x19, 0x1A),
    ("license", 0x1A, 0x1B),
    ("version", 0x1B, 0x1C),
    ("checksum complement", 0x1C, 0x1E),
    ("checksum", 0x1E, 0x20),
    ("vector table", 0x20, 0x40),
)


# --- IPS ------------------------------------------------------------------

def changed_spans(base, hack, gap=MERGE_GAP):
    """Ranges that differ (plus any expanded tail), merged across `gap` bytes."""
    common = min(len(base), len(hack))
    spans = []
    i = _next_diff(base, hack, 0, common)
    while i < common:
        start = last = i
        i = _next_diff(base, hack, i + 1, common)
        while i < common and i - last - 1 <= gap:
            last = i
            i = _next_diff(base, hack, i + 1, common)
        spans.append((start, last + 1))
    if len(hack) > len(base):
        if spans and len(base) - spans[-1][1] <= gap:
            spans[-1] = (spans[-1][0], len(hack))
        else:
            spans.append((len(base), len(hack)))
    return spans


def _next_diff(base, hack, i, n, block=4096):
    while i < n:
        if i + block <= n:
            if base[i:i + block] == hack[i:i + block]:
                i += block
                continue
        if base[i] == hack[i]:
            i += 1
            continue
        return i
    return n


def make_ips(base, hack, gap=MERGE_GAP):
    """A canonical IPS from `base` to `hack` (supports expansion up to 8 MB)."""
    if len(hack) > MAX_CARTRIDGE_SIZE:
        raise ConversionError(
            "hack image is %d bytes; maximum supported size is %d bytes (8 MB)"
            % (len(hack), MAX_CARTRIDGE_SIZE))
    out = bytearray(b"PATCH")
    for start, end in changed_spans(base, hack, gap):
        for kind, a, b in _chunks(hack, start, end):
            if kind == "rle":
                if a == IPS_EOF_OFFSET:
                    # Emit one literal byte at 0x454F45 so the record offset
                    # never collides with the 3-byte b"EOF" sentinel.
                    out += (a - 1).to_bytes(3, "big") + (2).to_bytes(2, "big")
                    out += hack[a - 1:a + 1]
                    a += 1
                    if a >= b:
                        continue
                out += a.to_bytes(3, "big") + b"\x00\x00"
                out += (b - a).to_bytes(2, "big") + bytes((hack[a],))
            else:
                at = a
                while at < b:
                    if at == IPS_EOF_OFFSET:
                        at -= 1
                    size = min(b - at, MAX_RECORD)
                    out += at.to_bytes(3, "big") + size.to_bytes(2, "big")
                    out += hack[at:at + size]
                    at += size
    out += b"EOF"
    if len(hack) < len(base):
        out += len(hack).to_bytes(3, "big")
    return bytes(out)


def _chunks(hack, start, end):
    """Split one merged span into literal and RLE pieces."""
    pieces = []
    literal = start
    i = start
    while i < end:
        j = i + 1
        while j < end and hack[j] == hack[i]:
            j += 1
        if j - i >= RLE_MIN:
            if literal < i:
                pieces.append(("lit", literal, i))
            at = i
            while at < j:
                upto = min(j, at + MAX_RECORD)
                pieces.append(("rle", at, upto))
                at = upto
            literal = j
        i = j
    if literal < end:
        pieces.append(("lit", literal, end))
    return pieces


def apply_ips(base, patch):
    """Apply IPS to `base`, supporting expansion up to 8 MB and truncation."""
    if not patch.startswith(b"PATCH"):
        raise ConversionError("not an IPS patch: it does not start with PATCH")
    out = bytearray(base)
    pos = 5
    saw_eof = False
    while pos < len(patch):
        if patch[pos:pos + 3] == b"EOF":
            pos += 3
            saw_eof = True
            break
        if pos + 5 > len(patch):
            raise ConversionError("IPS record is truncated at offset %d" % pos)
        offset = int.from_bytes(patch[pos:pos + 3], "big")
        size = int.from_bytes(patch[pos + 3:pos + 5], "big")
        pos += 5
        if size:
            if pos + size > len(patch):
                raise ConversionError(
                    "IPS payload at %d is truncated" % pos)
            end = offset + size
            if end > MAX_CARTRIDGE_SIZE:
                raise ConversionError(
                    "IPS writes to 0x%06X, past the 8 MB cartridge limit"
                    % (end - 1))
            if end > len(out):
                out.extend(b"\x00" * (end - len(out)))
            out[offset:end] = patch[pos:pos + size]
            pos += size
        else:
            if pos + 3 > len(patch):
                raise ConversionError(
                    "IPS RLE record at 0x%06X is truncated" % offset)
            run = int.from_bytes(patch[pos:pos + 2], "big")
            fill = patch[pos + 2]
            pos += 3
            if run == 0:
                raise ConversionError(
                    "IPS RLE record at 0x%06X has a zero run length" % offset)
            end = offset + run
            if end > MAX_CARTRIDGE_SIZE:
                raise ConversionError(
                    "IPS fills to 0x%06X, past the 8 MB cartridge limit"
                    % (end - 1))
            if end > len(out):
                out.extend(b"\x00" * (end - len(out)))
            out[offset:end] = bytes((fill,)) * run
    if not saw_eof:
        raise ConversionError(
            "the IPS ends before its EOF marker (truncated patch); the "
            "loader refuses this, so the converter does too")
    trailing = len(patch) - pos
    if trailing == 3:
        trunc_size = int.from_bytes(patch[pos:pos + 3], "big")
        if not (MIN_CARTRIDGE_SIZE <= trunc_size <= MAX_CARTRIDGE_SIZE):
            raise ConversionError(
                "IPS truncation to %d bytes is outside the supported cartridge "
                "size range" % trunc_size)
        if trunc_size < len(out):
            del out[trunc_size:]
        elif trunc_size > len(out):
            out.extend(b"\x00" * (trunc_size - len(out)))
    elif trailing != 0:
        raise ConversionError(
            "%d byte(s) of data after the IPS EOF marker" % trailing)
    if not (MIN_CARTRIDGE_SIZE <= len(out) <= MAX_CARTRIDGE_SIZE):
        raise ConversionError(
            "the patched image is %d bytes; supported size is %d to %d bytes"
            % (len(out), MIN_CARTRIDGE_SIZE, MAX_CARTRIDGE_SIZE))
    return bytes(out)


# --- BPS v1 ----------------------------------------------------------------

def _bps_read_vlq(patch, pos, end):
    data = 0
    shift = 1
    for _ in range(10):
        if pos >= end:
            raise ConversionError("BPS patch stream is truncated")
        x = patch[pos]
        pos += 1
        data += (x & 0x7F) * shift
        if x & 0x80:
            return data, pos
        shift <<= 7
        data += shift
    raise ConversionError("BPS VLQ integer is malformed")


def apply_bps(base, patch):
    """Apply a BPS v1 patch to `base` with full CRC-32 verification."""
    if len(patch) < 16 or not patch.startswith(b"BPS1"):
        raise ConversionError("not a BPS v1 patch: missing BPS1 signature")
    expected_patch_crc = int.from_bytes(patch[-4:], "little")
    actual_patch_crc = zlib.crc32(patch[:-4]) & 0xFFFFFFFF
    if actual_patch_crc != expected_patch_crc:
        raise ConversionError("BPS patch CRC-32 mismatch (corrupted patch)")

    expected_src_crc = int.from_bytes(patch[-12:-8], "little")
    expected_tgt_crc = int.from_bytes(patch[-8:-4], "little")
    actual_src_crc = zlib.crc32(base) & 0xFFFFFFFF
    if actual_src_crc != expected_src_crc:
        raise ConversionError(
            "BPS source CRC-32 (%08x) does not match retail base (%08x)"
            % (expected_src_crc, actual_src_crc))

    body_end = len(patch) - 12
    pos = 4
    src_size, pos = _bps_read_vlq(patch, pos, body_end)
    tgt_size, pos = _bps_read_vlq(patch, pos, body_end)
    meta_size, pos = _bps_read_vlq(patch, pos, body_end)
    if src_size != len(base):
        raise ConversionError(
            "BPS expects a %d-byte source ROM; retail is %d bytes"
            % (src_size, len(base)))
    if not (MIN_CARTRIDGE_SIZE <= tgt_size <= MAX_CARTRIDGE_SIZE):
        raise ConversionError(
            "BPS target size %d is outside the supported %d..%d byte range"
            % (tgt_size, MIN_CARTRIDGE_SIZE, MAX_CARTRIDGE_SIZE))
    if pos + meta_size > body_end:
        raise ConversionError("BPS metadata extends past end of patch")
    pos += meta_size

    out = bytearray(tgt_size)
    out_off = 0
    src_rel = 0
    tgt_rel = 0
    while pos < body_end:
        action, pos = _bps_read_vlq(patch, pos, body_end)
        cmd = action & 3
        length = (action >> 2) + 1
        if out_off + length > tgt_size:
            raise ConversionError("BPS action writes past declared target size")
        if cmd == 0:
            if out_off + length > len(base):
                raise ConversionError("BPS SourceRead runs past base ROM")
            out[out_off:out_off + length] = base[out_off:out_off + length]
            out_off += length
        elif cmd == 1:
            if pos + length > body_end:
                raise ConversionError("BPS TargetRead payload is truncated")
            out[out_off:out_off + length] = patch[pos:pos + length]
            pos += length
            out_off += length
        elif cmd == 2:
            d, pos = _bps_read_vlq(patch, pos, body_end)
            src_rel += -(d >> 1) if (d & 1) else (d >> 1)
            if src_rel < 0 or src_rel + length > len(base):
                raise ConversionError("BPS SourceCopy offset is out of bounds")
            out[out_off:out_off + length] = base[src_rel:src_rel + length]
            src_rel += length
            out_off += length
        else:
            d, pos = _bps_read_vlq(patch, pos, body_end)
            tgt_rel += -(d >> 1) if (d & 1) else (d >> 1)
            if tgt_rel < 0 or tgt_rel >= out_off:
                raise ConversionError("BPS TargetCopy offset is out of bounds")
            for _ in range(length):
                out[out_off] = out[tgt_rel]
                out_off += 1
                tgt_rel += 1

    if out_off != tgt_size:
        raise ConversionError(
            "BPS produced %d bytes; header declared %d" % (out_off, tgt_size))
    result = bytes(out)
    actual_tgt_crc = zlib.crc32(result) & 0xFFFFFFFF
    if actual_tgt_crc != expected_tgt_crc:
        raise ConversionError(
            "BPS target CRC-32 mismatch (%08x != %08x)"
            % (actual_tgt_crc, expected_tgt_crc))
    return result


def apply_patch(base, patch):
    """Apply an IPS or BPS patch to `base`; returns (image, format_ext)."""
    if patch.startswith(b"BPS1"):
        return apply_bps(base, patch), ".bps"
    if patch.startswith(b"PATCH"):
        return apply_ips(base, patch), ".ips"
    raise ConversionError(
        "unrecognized patch format: expected PATCH (IPS) or BPS1 (BPS)")


# --- images and the base ---------------------------------------------------

def normalize_image(data, label="image"):
    """Return (headerless image, whether a 512-byte copier header was dropped)."""
    headered = False
    if (len(data) >= MIN_CARTRIDGE_SIZE + HEADER_SIZE
            and len(data) % 1024 == HEADER_SIZE):
        data = data[HEADER_SIZE:]
        headered = True
    if len(data) < MIN_CARTRIDGE_SIZE or len(data) > MAX_CARTRIDGE_SIZE:
        raise ConversionError(
            "%s is %d bytes; supported cartridge size is %d to %d bytes "
            "(32 KB to 8 MB, headerless or with a 512-byte copier header)."
            % (label, len(data), MIN_CARTRIDGE_SIZE, MAX_CARTRIDGE_SIZE))
    return data, headered


def _score_snes_header(image, loc, kind):
    if loc + 0x40 > len(image):
        return None
    mapping = image[loc + 0x15]
    speed = mapping >> 4
    mode = mapping & 0x0F
    cart_type = image[loc + 0x16]
    coproc = cart_type >> 4
    chips = cart_type & 0x0F
    region = image[loc + 0x19]
    comp = image[loc + 0x1C] | (image[loc + 0x1D] << 8)
    csum = image[loc + 0x1E] | (image[loc + 0x1F] << 8)
    reset_vec = image[loc + 0x3C] | (image[loc + 0x3D] << 8)

    if kind == "LoROM":
        if (mode & 1) != 0 or mode == 5:
            return None
    elif kind == "HiROM":
        if mode != 1:
            return None
    else:
        if mode != 5:
            return None
    if speed not in (2, 3):
        return None

    score = 10
    if coproc <= 5 or coproc >= 0xE:
        score += 5
    if chips <= 6 or chips in (9, 0xA):
        score += 5
    if region <= 0x14:
        score += 5
    if ((csum + comp) & 0xFFFF) == 0xFFFF:
        score += 8
    score += 8 if reset_vec >= 0x8000 else -4
    ascii_chars = sum(1 for b in image[loc:loc + 21] if 0x20 <= b < 0x7F)
    if ascii_chars >= 16:
        score += 4
    if kind == "ExHiROM":
        score += 4
    return score


def detect_cartridge_layout(image):
    """Return (layout_name, header_offset) or (None, None) if invalid."""
    best = None
    for kind, loc in (("LoROM", 0x7FC0), ("HiROM", 0xFFC0),
                      ("ExHiROM", 0x40FFC0)):
        score = _score_snes_header(image, loc, kind)
        if score is not None and (best is None or score > best[0]):
            best = (score, kind, loc)
    if best is None:
        return None, None
    return best[1], best[2]


def _cart_type_supported(image, loc, cart_type):
    if cart_type in (0x00, 0x01, 0x02):
        return True
    if cart_type in (0x13, 0x14, 0x15, 0x1A):
        return True
    if cart_type in (0x32, 0x34, 0x35):
        return True
    if cart_type in (0x43, 0x45):
        return True
    if (cart_type >> 4) == 0x0F and loc >= 1 and image[loc - 1] == 0x10:
        return True
    return False


def validate_image(image, label="image"):
    """Structural checks matching ISSDNative/issd_cartridge.c."""
    if not (MIN_CARTRIDGE_SIZE <= len(image) <= MAX_CARTRIDGE_SIZE):
        raise ConversionError(
            "%s is %d bytes; supported cartridge size is %d to %d bytes"
            % (label, len(image), MIN_CARTRIDGE_SIZE, MAX_CARTRIDGE_SIZE))
    if (len(image) >= MIN_CARTRIDGE_SIZE + HEADER_SIZE
            and len(image) % 0x8000 == HEADER_SIZE):
        raise ConversionError(
            "%s appears to still carry a 512-byte copier header" % label)
    layout, loc = detect_cartridge_layout(image)
    if layout is None:
        raise ConversionError(
            "%s has no valid LoROM, HiROM or ExHiROM cartridge header "
            "(0x7FD5=0x%02X)" % (label, image[0x7FD5]))
    cart_type = image[loc + 0x16]
    if not _cart_type_supported(image, loc, cart_type):
        raise ConversionError(
            "%s cartridge type 0x%02X claims an unsupported coprocessor"
            % (label, cart_type))
    return layout, loc


def load_base(path=None):
    """Read and verify the retail cartridge; return (path, 2 MB bytes)."""
    if path is None:
        candidate = Path.cwd() / RETAIL_NAME
        if not candidate.is_file():
            raise ConversionError(
                "no retail cartridge to diff against: expected %r in %s.\n"
                "Pass --base PATH pointing at the headerless 2 MB %s "
                "(sha256 %s)."
                % (RETAIL_NAME, Path.cwd(), RETAIL_NAME, RETAIL_SHA256))
        path = candidate
    else:
        path = Path(path)
        if not path.is_file():
            raise ConversionError(
                "base ROM not found: %s\nPass --base PATH pointing at %r "
                "(sha256 %s)." % (path, RETAIL_NAME, RETAIL_SHA256))
    data = path.read_bytes()
    if len(data) == IMAGE_SIZE + HEADER_SIZE:
        data = data[HEADER_SIZE:]
    if len(data) != IMAGE_SIZE:
        raise ConversionError(
            "base ROM %s is %d bytes; the retail cartridge is %d bytes "
            "(a 512-byte-headered dump is also accepted). Pass --base PATH "
            "pointing at %r."
            % (path, len(data), IMAGE_SIZE, RETAIL_NAME))
    digest = hashlib.sha256(data).hexdigest()
    if digest != RETAIL_SHA256:
        raise ConversionError(
            "base ROM %s is not the retail cartridge: sha256 %s, expected "
            "%s.\nUse --base PATH to point at %r; patches are only applied "
            "to that verified image."
            % (path, digest, RETAIL_SHA256, RETAIL_NAME))
    return path, data


# --- region classifier -----------------------------------------------------

def pc_to_file(pc):
    """LoROM PC -> file offset, including the bank-$80 mirror."""
    return ((pc >> 16) & 0x7F) * 0x8000 + (pc & 0x7FFF)


def load_deny_pcs(path=None):
    """Read the live-routine PCs at run time; never copy the list here."""
    path = Path(path) if path is not None else DENY_LIST
    if not path.is_file():
        return []
    pcs = []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        token = line.strip()
        if re.fullmatch(r"[0-9A-Fa-f]{6}", token):
            pcs.append(int(token, 16))
        else:
            match = re.fullmatch(r"\$([0-9A-Fa-f]{2}):([0-9A-Fa-f]{4})", token)
            if match:
                pcs.append(int(match.group(1), 16) << 16 |
                           int(match.group(2), 16))
    return pcs


def deny_map(pcs):
    mapped = {}
    for pc in pcs:
        mapped.setdefault(pc_to_file(pc), []).append(pc)
    for offsets in mapped.values():
        offsets.sort()
    return mapped


def classify_span(start, end, deny=None, deny_label=None):
    """(category, details) for a file-offset range."""
    deny = deny or {}
    label = deny_label or DENY_LIST.name
    if start >= RETAIL_SIZE:
        return "code_or_expanded", ["expanded cartridge bank past 2 MB (executed via interpreter-everywhere mode)"]
    boot = start < BOOT_AREA[1] and end > BOOT_AREA[0]
    live = [pc for offset, pcs in deny.items() if start <= offset < end
            for pc in pcs]
    if boot or live:
        detail = []
        if boot:
            detail.append("boot/NMI area (file 0x000000..0x0001FF; executes interpreted)")
        if live:
            detail.append("deny-listed PC%s in %s: %s"
                          % ("" if len(live) == 1 else "s", label,
                             ", ".join("$%02X:%04X (0x%06X)"
                                       % (pc >> 16, pc & 0xFFFF, pc)
                                       for pc in sorted(live))))
        return "interpreted", detail

    touched = [region for region in KNOWN_REGIONS
               if start < region.end and end > region.start]
    if touched:
        return "known", ["%s [%s]" % (region.name, region.citation)
                         for region in touched]
    return "code_or_expanded", ["modified code, graphics or relocated data (executed via interpreter-everywhere mode)"]


# --- the report ------------------------------------------------------------

def _display_path(path):
    try:
        return Path(path).resolve().relative_to(REPO).as_posix()
    except ValueError:
        return str(path)


def _hexdump(data):
    return " ".join("%02X" % byte for byte in data)


def _header_changes(base, image, header_loc):
    lines = []
    for name, rel_start, rel_end in HEADER_FIELDS:
        start = header_loc + rel_start
        end = header_loc + rel_end
        new = image[start:end]
        old = base[start:end] if end <= len(base) else b""
        if old == new:
            continue
        lines.append("- 0x%06X..0x%06X %s: %s -> %s"
                     % (start, end - 1, name,
                        _hexdump(old) if old else "(new)", _hexdump(new)))
    return lines


def _span_changed_bytes(start, end, base, image):
    common_end = min(end, len(base), len(image))
    changed = 0
    if start < common_end:
        changed += sum(1 for a, b in zip(base[start:common_end],
                                         image[start:common_end]) if a != b)
    if end > len(base):
        changed += end - max(start, len(base))
    return changed


def _span_line(start, end, base, image, detail):
    changed = _span_changed_bytes(start, end, base, image)
    return "- 0x%06X..0x%06X (%d byte%s changed): %s" % (
        start, end - 1, changed, "" if changed == 1 else "s", "; ".join(detail))


def _cart_type_label(cart_type):
    labels = {
        0x00: "0x00 (ROM-only)",
        0x01: "0x01 (ROM + RAM)",
        0x02: "0x02 (ROM + SRAM + Battery)",
    }
    return labels.get(cart_type, "0x%02X" % cart_type)


def build_report(*, name, input_label, patch_name, patch_format, base_path,
                 base, image, patch, deny_path, deny_pcs, headered,
                 layout, header_loc):
    spans = changed_spans(base, image)
    deny = deny_map(deny_pcs)
    buckets = {"interpreted": [], "known": [], "code_or_expanded": []}
    free_hits = []
    for start, end in spans:
        category, detail = classify_span(start, end, deny,
                                         _display_path(deny_path))
        if category == "known":
            free = [region.name for region in KNOWN_REGIONS
                    if region.free and start < region.end and end > region.start]
            if free:
                detail = list(detail)
                detail.append("occupied: pack free space at risk - regular "
                              "packs that write here now refuse")
                free_hits.append((start, end, free))
        buckets[category].append((start, end, detail))

    changed_bytes = sum(_span_changed_bytes(s, e, base, image) for s, e in spans)
    if len(image) < len(base):
        changed_bytes += len(base) - len(image)

    out = []
    out.append("# %s - cartridge compatibility report" % name)
    out.append("")
    out.append(
        "`tools/convert_rom_hack.py` built this pack from `%s` against the "
        "retail base `%s` (sha256 `%s`)."
        % (input_label, base_path.name, hashlib.sha256(base).hexdigest()))
    out.append("")
    if patch_format == ".ips":
        records = _count_records(patch)
        patch_desc = "`%s` holds %d IPS record%s" % (
            patch_name, records, "" if records == 1 else "s")
    else:
        patch_desc = "`%s` is a %s-byte BPS v1 patch" % (
            patch_name, "{:,}".format(len(patch)))
    cart_type = image[header_loc + 0x16]
    out.append(
        "Result: %s bytes (%s, %s), sha256 `%s`; %s covering %d changed byte%s."
        % ("{:,}".format(len(image)), layout, _cart_type_label(cart_type),
           hashlib.sha256(image).hexdigest(), patch_desc,
           changed_bytes, "" if changed_bytes == 1 else "s"))
    if headered:
        out.append("")
        out.append("The input carried a 512-byte copier header; it was "
                   "dropped, so the pack targets a headerless image.")
    out.append("")
    out.append("Execution mode: **interpreter-everywhere** — ISSD Native runs "
               "cartridge packs directly from cartridge bytes with precompiled "
               "retail AOT bounces disabled, so modified code, relocated "
               "tables, expanded banks (up to 8 MB), LoROM/HiROM/ExHiROM "
               "mappings and battery SRAM all take effect.")
    out.append("")
    if not changed_bytes and len(image) == len(base):
        out.append("This image is byte-identical to the retail cartridge, so "
                   "the pack changes nothing. Check that the hack was saved.")
        out.append("")
    out.append("## Summary")
    out.append("")
    out.append("| Category | Regions | Changed bytes |")
    out.append("|---|---|---|")
    labels = (("interpreted", "Boot / NMI / deny-listed routines (live)"),
              ("known", "Known ISSD data tables (live)"),
              ("code_or_expanded", "Modified code, graphics, relocated or expanded data (live via interpreter)"))
    for key, label in labels:
        rows = buckets[key]
        out.append("| %s | %d | %d |"
                   % (label, len(rows),
                      sum(_span_changed_bytes(s, e, base, image)
                          for s, e, _ in rows)))
    out.append("")

    out.append("## Interpreted - boot, NMI & deny-listed routines (live)")
    out.append("")
    if buckets["interpreted"]:
        out.extend(_span_line(start, end, base, image, detail)
                   for start, end, detail in buckets["interpreted"])
    else:
        out.append("_None._")
    out.append("")

    out.append("## Known data - honored")
    out.append("")
    if buckets["known"]:
        out.extend(_span_line(start, end, base, image, detail)
                   for start, end, detail in buckets["known"])
    else:
        out.append("_None._")
    out.append("")

    out.append("## Modified code, relocated & expanded regions (live via interpreter)")
    out.append("")
    out.append("All code and relocated or expanded data in this cartridge pack "
               "executes through the 65816 interpreter directly from the "
               "patched image rather than precompiled retail C.")
    out.append("")
    if buckets["code_or_expanded"]:
        out.extend(_span_line(start, end, base, image, detail)
                   for start, end, detail in buckets["code_or_expanded"])
    else:
        out.append("_None._")
    out.append("")

    out.append("## Cartridge header")
    out.append("")
    header = _header_changes(base, image, header_loc)
    if header:
        out.append("Header location: 0x%06X (%s, cart type %s)."
                   % (header_loc, layout, _cart_type_label(cart_type)))
        out.append("")
        out.extend(header)
    else:
        out.append("Unchanged: 2 MB, LoROM, ROM-only; title, mapping, "
                   "cartridge type, size and checksum match the retail image.")
    out.append("")

    out.append("## Pack free space")
    out.append("")
    if free_hits:
        out.append("Regular packs write added teams, tone-1 palettes and "
                   "extended stadiums into the runs below. This hack occupies "
                   "part of one, so those writes will refuse rather than "
                   "overwrite hack content.")
        out.append("")
        for start, end, names in free_hits:
            out.append("- 0x%06X..0x%06X: %s - occupied: pack free space at "
                       "risk" % (start, end - 1, "; ".join(names)))
    else:
        out.append("No changed bytes fall in the runs regular packs write "
                   "into.")
    out.append("")

    out.append("## Notes")
    out.append("")
    out.append("- Saves are scoped to the cartridge image. A current-build save "
               "(campaign, quick or manual) made without this hack refuses to "
               "load under it, and the reverse is equally refused.")
    out.append("- The retail password bridge sees a different image hash and "
               "disables itself; that is non-fatal.")
    out.append("- Retail-PC gameplay tweaks, bug fixes and independent stadium "
               "hooks automatically disable while a cartridge pack is active "
               "so they never interfere with modified code.")
    out.append("- A pack carries the patch, not the cartridge: the user's own "
               "verified retail ROM is required and stays theirs.")
    out.append("")
    return "\n".join(out)


def _count_records(patch):
    if not patch.startswith(b"PATCH"):
        return 0
    count = 0
    pos = 5
    while pos + 3 <= len(patch):
        if patch[pos:pos + 3] == b"EOF":
            return count
        if pos + 5 > len(patch):
            return count
        size = int.from_bytes(patch[pos + 3:pos + 5], "big")
        pos += 5
        if size:
            pos += size
        else:
            pos += 3
        count += 1
    return count


# --- writing the pack ------------------------------------------------------

def slugify(name):
    return re.sub(r"[^a-z0-9]+", "_", name.strip().lower()).strip("_")


def convert(*, rom=None, ips=None, bps=None, patch=None, name=None,
            author=None, version=None, out=None, base=None):
    """Write `<out>.json`, `<out>/<slug>.ips|.bps` and `<out>/REPORT.md`.

    Returns the pack JSON path. Nothing is written if any check fails.
    """
    sources = [x for x in (rom, ips, bps, patch) if x is not None]
    if len(sources) != 1:
        raise ConversionError(
            "give exactly one of --rom, --ips, --bps, or --patch")
    if not name or not name.strip():
        raise ConversionError("--name is required")
    slug = slugify(name)
    if not slug:
        raise ConversionError(
            "--name %r has no letters or digits to build a file name from"
            % name)

    base_path, base_data = load_base(base)

    patch_bytes = None
    patch_ext = ".ips"
    if rom is not None:
        try:
            raw = Path(rom).read_bytes()
        except OSError as exc:
            raise ConversionError("cannot read %s: %s" % (rom, exc))
        image, headered = normalize_image(raw, str(rom))
        input_label = Path(rom).name
        if headered:
            input_label += " (512-byte copier header dropped)"
    else:
        patch_path = Path(ips or bps or patch)
        try:
            raw = patch_path.read_bytes()
        except OSError as exc:
            raise ConversionError("cannot read %s: %s" % (patch_path, exc))
        if bps is not None:
            image = apply_bps(base_data, raw)
            patch_ext = ".bps"
            patch_bytes = raw
        elif ips is not None and raw.startswith(b"PATCH"):
            image = apply_ips(base_data, raw)
            patch_ext = ".ips"
        else:
            image, patch_ext = apply_patch(base_data, raw)
            if patch_ext == ".bps":
                patch_bytes = raw
        headered = False
        input_label = patch_path.name

    layout, header_loc = validate_image(image, input_label)

    if patch_ext == ".bps" and patch_bytes is not None:
        if apply_bps(base_data, patch_bytes) != image:
            raise ConversionError(
                "internal error: BPS patch did not round-trip; nothing written")
    else:
        patch_ext = ".ips"
        patch_bytes = make_ips(base_data, image)
        if apply_ips(base_data, patch_bytes) != image:
            raise ConversionError(
                "internal error: the IPS produced does not round-trip to the "
                "hack; nothing was written")

    out_dir = Path(out) if out is not None else Path("mods") / slug
    pack_json = out_dir.parent / (out_dir.name + ".json")
    patch_name = out_dir.name + patch_ext

    deny_pcs = load_deny_pcs()
    report = build_report(
        name=name.strip(), input_label=input_label, patch_name=patch_name,
        patch_format=patch_ext, base_path=base_path, base=base_data,
        image=image, patch=patch_bytes, deny_path=DENY_LIST,
        deny_pcs=deny_pcs, headered=headered, layout=layout,
        header_loc=header_loc)

    payload = {
        "name": name.strip(),
        "cartridge": {
            "patch": "%s/%s" % (out_dir.name, patch_name),
            "sha256": hashlib.sha256(image).hexdigest(),
        },
    }
    if author:
        payload["author"] = author
    if version:
        payload["version"] = version

    try:
        out_dir.mkdir(parents=True, exist_ok=True)
        pack_json.parent.mkdir(parents=True, exist_ok=True)
        (out_dir / patch_name).write_bytes(patch_bytes)
        (out_dir / "REPORT.md").write_text(report, encoding="utf-8")
        pack_json.write_text(
            json.dumps(payload, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8")
    except OSError as exc:
        raise ConversionError("cannot write the pack: %s" % exc)
    return pack_json


def build_parser():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--rom", metavar="HACK",
                        help="a complete hack image (.sfc/.smc, 32 KB..8 MB; "
                             "a 512-byte copier header is dropped)")
    parser.add_argument("--ips", metavar="PATCH",
                        help="an IPS patch (including expanded ROMs up to 8 MB)")
    parser.add_argument("--bps", metavar="PATCH",
                        help="a BPS v1 patch to apply to the retail base")
    parser.add_argument("--patch", metavar="PATCH",
                        help="an IPS or BPS patch (auto-detected by header)")
    parser.add_argument("--name", required=True,
                        help="pack name shown in the menu")
    parser.add_argument("--author", help="pack author")
    parser.add_argument("--version", help="pack version")
    parser.add_argument("--out", metavar="DIR",
                        help="pack stem (default: mods/<slug>); writes "
                             "DIR.json, DIR/<name>.ips|.bps and DIR/REPORT.md")
    parser.add_argument("--base", metavar="ROM",
                        help="retail cartridge to diff against (default: "
                             "%r in the current directory)" % RETAIL_NAME)
    return parser


def main(argv=None):
    args = build_parser().parse_args(argv)
    try:
        pack_json = convert(
            rom=args.rom, ips=args.ips, bps=args.bps, patch=args.patch,
            name=args.name, author=args.author, version=args.version,
            out=args.out, base=args.base)
    except ConversionError as exc:
        print("error: %s" % exc, file=sys.stderr)
        return 1
    print("wrote %s" % pack_json)
    print("      %s" % Path(pack_json).with_suffix(""))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
