/* Cartridge packs, pure C side: retain the retail image, apply IPS or BPS
 * patches (including expanded ROMs up to 8 MB), normalize copier-headered full
 * images, and check that the resulting cartridge is something the SNES runtime
 * can execute.
 *
 * The SHA-256 routine is the runner's reference implementation, the same one
 * the launcher and save code already use. */
#include "issd_cartridge.h"
#include "sha256.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COPIER_HEADER_SIZE ISSD_COPIER_HEADER_SIZE

#define IPS_MAGIC "PATCH"
#define IPS_MAGIC_SIZE 5u
#define BPS_MAGIC "BPS1"
#define BPS_MAGIC_SIZE 4u

/* Bound raw patch files read from disk so a corrupt multi-GB file cannot OOM. */
#define MAX_PATCH_FILE_SIZE (16u * 1024u * 1024u)

/* The immutable retail image, and the work copy the engine may write. They are
 * deliberately different buffers: the mod engine patches whatever image is in
 * play, so handing it the stash would poison the patch base. `retail_work` is
 * refreshed from the stash on every selection that plays retail. */
static uint8_t *retail_base;
static size_t retail_size;
static uint8_t *retail_work;
static bool base_in_play_is_work;

static bool fail(char *why, size_t cap, const char *fmt, ...) {
    if (why && cap) {
        va_list args;
        va_start(args, fmt);
        vsnprintf(why, cap, fmt, args);
        va_end(args);
    }
    return false;
}

static uint32_t read_be16(const uint8_t *p) {
    return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t read_be24(const uint8_t *p) {
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Standard IEEE 802.3 CRC-32 (used by BPS v1 source/target/patch checks). */
static uint32_t crc32_compute(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

bool issd_cartridge_stash_retail(const uint8_t *rom, size_t size,
                                 char *why, size_t why_cap) {
    /* A boot-time operation: dropping the previous images invalidates whatever
     * the caller last selected, so it must run before anything is in play. */
    free(retail_base);
    retail_base = NULL;
    retail_size = 0;
    free(retail_work);
    retail_work = NULL;
    base_in_play_is_work = false;

    if (!rom || size == 0)
        return fail(why, why_cap, "No cartridge image to retain.");

    const uint8_t *source;
    if (size == (size_t)ISSD_RETAIL_SIZE + COPIER_HEADER_SIZE) {
        /* The 512-byte prefix is copier metadata, not cartridge data. */
        source = rom + COPIER_HEADER_SIZE;
    } else if (size == (size_t)ISSD_RETAIL_SIZE) {
        source = rom;
    } else {
        return fail(why, why_cap,
                    "Unsupported cartridge size %zu bytes; expected 2,097,152 "
                    "bytes, or 2,097,664 with a copier header.", size);
    }

    uint8_t *copy = (uint8_t *)malloc(ISSD_RETAIL_SIZE);
    if (!copy)
        return fail(why, why_cap,
                    "No memory to retain the retail cartridge image.");
    memcpy(copy, source, ISSD_RETAIL_SIZE);
    /* The engine's writable image is allocated once here, so selecting retail
     * later can never fail for want of memory after dropping a live pack. */
    uint8_t *work = (uint8_t *)malloc(ISSD_RETAIL_SIZE);
    if (!work) {
        free(copy);
        return fail(why, why_cap,
                    "No memory to prepare the retail cartridge work image.");
    }
    retail_base = copy;
    retail_size = ISSD_RETAIL_SIZE;
    retail_work = work;
    return true;
}

const uint8_t *issd_cartridge_retail(size_t *size) {
    if (size) *size = retail_size;
    return retail_base;
}

bool issd_cartridge_sha256_matches(const uint8_t *rom, size_t size,
                                   const char *expected_hex) {
    if (!rom || !expected_hex || strlen(expected_hex) != 64) return false;

    uint8_t digest[32];
    char hex[65];
    sha256_compute(rom, size, digest);
    for (int i = 0; i < 32; i++)
        snprintf(hex + i * 2, 3, "%02x", digest[i]);

    for (int i = 0; i < 64; i++) {
        char c = expected_hex[i];
        if (c >= 'A' && c <= 'F') c = (char)(c - 'A' + 'a');
        if (c != hex[i]) return false;
    }
    return true;
}

/* --- SNES header detection & validation --------------------------------- */

typedef enum {
    MAP_LOROM = 0,
    MAP_HIROM = 1,
    MAP_EXHIROM = 2
} SnesMapKind;

/* Scores a candidate internal SNES header (at 0x7FC0, 0xFFC0, or 0x40FFC0).
 * Returns false if the mapping byte outright contradicts this slot so a
 * corrupt/zeroed slot cannot impersonate a valid header. */
static bool score_snes_header(const uint8_t *rom, size_t size, size_t loc,
                              SnesMapKind kind, int *score_out) {
    if (loc + 0x40u > size) return false;
    const uint8_t map = rom[loc + 0x15u];
    const uint8_t speed = map >> 4;
    const uint8_t mode = map & 0x0Fu;
    const uint8_t cart_type = rom[loc + 0x16u];
    const uint8_t coproc = cart_type >> 4;
    const uint8_t chips = cart_type & 0x0Fu;
    const uint8_t region = rom[loc + 0x19u];
    const uint16_t comp = (uint16_t)(rom[loc + 0x1Cu] | (rom[loc + 0x1Du] << 8));
    const uint16_t csum = (uint16_t)(rom[loc + 0x1Eu] | (rom[loc + 0x1Fu] << 8));
    const uint16_t reset_vec = (uint16_t)(rom[loc + 0x3Cu] | (rom[loc + 0x3Du] << 8));

    if (kind == MAP_LOROM) {
        if ((mode & 1u) != 0 || mode == 5u) return false;
    } else if (kind == MAP_HIROM) {
        if (mode != 1u) return false;
    } else {
        if (mode != 5u) return false;
    }
    if (speed != 2u && speed != 3u) return false;

    int score = 10;
    if (coproc <= 5u || coproc >= 0xEu) score += 5;
    if (chips <= 6u || chips == 9u || chips == 0xAu) score += 5;
    if (region <= 0x14u) score += 5;
    if ((uint16_t)(csum + comp) == 0xFFFFu) score += 8;
    if (reset_vec >= 0x8000u) score += 8;
    else score -= 4;

    /* Count printable ASCII characters in the 21-byte internal title. */
    int ascii = 0;
    for (size_t i = 0; i < 21u; i++) {
        uint8_t ch = rom[loc + i];
        if (ch >= 0x20u && ch < 0x7Fu) ascii++;
    }
    if (ascii >= 16) score += 4;
    if (kind == MAP_EXHIROM) score += 4; /* specific 6-8 MB header slot */

    *score_out = score;
    return true;
}

static bool cart_type_supported(const uint8_t *rom, size_t loc,
                                uint8_t cart_type) {
    /* ROM only, ROM+RAM, ROM+RAM+Battery */
    if (cart_type == 0x00u || cart_type == 0x01u || cart_type == 0x02u)
        return true;
    /* SuperFX / GSU */
    if (cart_type == 0x13u || cart_type == 0x14u ||
        cart_type == 0x15u || cart_type == 0x1Au)
        return true;
    /* SA-1 */
    if (cart_type == 0x32u || cart_type == 0x34u || cart_type == 0x35u)
        return true;
    /* S-DD1 */
    if (cart_type == 0x43u || cart_type == 0x45u)
        return true;
    /* Cx4 (coprocessor 0xF with sub-type 0x10 at header - 1) */
    if ((cart_type >> 4) == 0x0Fu && loc >= 1u && rom[loc - 1u] == 0x10u)
        return true;
    return false;
}

bool issd_cartridge_validate_image(const uint8_t *rom, size_t size,
                                   char *why, size_t why_cap) {
    if (!rom)
        return fail(why, why_cap, "No cartridge image to validate.");
    if (size < ISSD_CARTRIDGE_MIN_SIZE || size > ISSD_CARTRIDGE_MAX_SIZE)
        return fail(why, why_cap,
                    "Cartridge image is %zu bytes; supported size is %u to %u "
                    "bytes (32 KB to 8 MB, headerless).",
                    size, (unsigned)ISSD_CARTRIDGE_MIN_SIZE,
                    (unsigned)ISSD_CARTRIDGE_MAX_SIZE);

    /* Reject an obvious unstripped 512-byte copier header on standard ROM
     * multiples (e.g. 2 MB + 512). Full-image loading strips copier headers
     * before calling validate_image; direct callers must pass headerless data. */
    if (size >= ISSD_CARTRIDGE_MIN_SIZE + COPIER_HEADER_SIZE &&
        (size % 0x8000u) == COPIER_HEADER_SIZE)
        return fail(why, why_cap,
                    "Cartridge image is %zu bytes (appears to include a "
                    "512-byte copier header); headerless data is required.",
                    size);

    size_t best_loc = 0;
    int best_score = -1000;
    bool found = false;
    int s = 0;
    if (score_snes_header(rom, size, 0x7FC0u, MAP_LOROM, &s) && s > best_score) {
        best_loc = 0x7FC0u; best_score = s; found = true;
    }
    if (score_snes_header(rom, size, 0xFFC0u, MAP_HIROM, &s) && s > best_score) {
        best_loc = 0xFFC0u; best_score = s; found = true;
    }
    if (score_snes_header(rom, size, 0x40FFC0u, MAP_EXHIROM, &s) && s > best_score) {
        best_loc = 0x40FFC0u; best_score = s; found = true;
    }

    if (!found)
        return fail(why, why_cap,
                    "No valid LoROM, HiROM or ExHiROM cartridge header found "
                    "(0x7FD5=0x%02X).", rom[0x7FD5u]);

    const uint8_t cart_type = rom[best_loc + 0x16u];
    if (!cart_type_supported(rom, best_loc, cart_type))
        return fail(why, why_cap,
                    "Cartridge type 0x%02X claims an unsupported coprocessor.",
                    cart_type);

    if (why && why_cap) why[0] = 0;
    return true;
}

/* --- IPS patch codec ---------------------------------------------------- */

/* Walks the IPS records. With `rom_out` NULL this validates structure and
 * computes `*out_size` (supporting expansion up to `max_size` and optional
 * 3-byte truncation after EOF); a second walk with `rom_out` non-NULL applies
 * the records that the validation pass accepted. */
static bool walk_ips(const uint8_t *patch, size_t patch_size,
                     size_t base_size, size_t max_size,
                     uint8_t *rom_out, size_t *out_size,
                     char *why, size_t why_cap) {
    size_t at = IPS_MAGIC_SIZE;
    size_t final_size = base_size;
    bool eof = false;
    while (at + 3u <= patch_size) {
        if (memcmp(patch + at, "EOF", 3) == 0) {
            at += 3u;
            eof = true;
            break;
        }
        if (at + 5u > patch_size)
            return fail(why, why_cap, "IPS patch is truncated: a record "
                                      "header stops early.");
        size_t offset = read_be24(patch + at);
        uint32_t length = read_be16(patch + at + 3u);
        at += 5u;

        if (length == 0) {
            /* RLE: two bytes of run length and one fill byte. */
            if (at + 3u > patch_size)
                return fail(why, why_cap,
                            "IPS patch is truncated: an RLE run at offset "
                            "%zu has no fill byte.", offset);
            size_t run = read_be16(patch + at);
            uint8_t fill = patch[at + 2u];
            at += 3u;
            if (run == 0)
                return fail(why, why_cap,
                            "IPS RLE record at offset %zu has zero length.",
                            offset);
            if (offset > max_size || run > max_size - offset)
                return fail(why, why_cap,
                            "IPS run at offset %zu ends outside the %zu-byte "
                            "limit.", offset, max_size);
            if (offset + run > final_size) final_size = offset + run;
            if (rom_out) memset(rom_out + offset, fill, run);
        } else {
            if (at + length > patch_size)
                return fail(why, why_cap,
                            "IPS patch is truncated: the record at offset "
                            "%zu claims %u bytes but the file ends early.",
                            offset, (unsigned)length);
            if (offset > max_size || (size_t)length > max_size - offset)
                return fail(why, why_cap,
                            "IPS record at offset %zu ends outside the "
                            "%zu-byte limit.", offset, max_size);
            if (offset + length > final_size) final_size = offset + length;
            if (rom_out) memcpy(rom_out + offset, patch + at, length);
            at += length;
        }
    }

    if (!eof)
        return fail(why, why_cap,
                    "IPS patch has no EOF marker; a complete patch ends "
                    "with EOF.");

    size_t trailing = patch_size - at;
    if (trailing == 3u) {
        size_t trunc_size = read_be24(patch + at);
        if (trunc_size < ISSD_CARTRIDGE_MIN_SIZE || trunc_size > max_size)
            return fail(why, why_cap,
                        "IPS truncation to %zu bytes is outside the supported "
                        "cartridge size range.", trunc_size);
        final_size = trunc_size;
    } else if (trailing != 0) {
        return fail(why, why_cap,
                    "Unexpected trailing data after the IPS EOF marker.");
    }

    if (out_size) *out_size = final_size;
    return true;
}

/* --- BPS v1 patch codec ------------------------------------------------- */

static bool bps_read_vlq(const uint8_t *patch, size_t *pos, size_t end,
                         uint64_t *val_out) {
    uint64_t data = 0;
    uint64_t shift = 1;
    for (int i = 0; i < 10; i++) {
        if (*pos >= end) return false;
        uint8_t x = patch[(*pos)++];
        uint64_t term = (uint64_t)(x & 0x7Fu);
        if (shift > 0 && term > (UINT64_MAX - data) / shift) return false;
        data += term * shift;
        if (x & 0x80u) {
            *val_out = data;
            return true;
        }
        if (shift > (UINT64_MAX >> 7)) return false;
        shift <<= 7;
        if (data > UINT64_MAX - shift) return false;
        data += shift;
    }
    return false;
}

/* Validates and (when `rom_out` is non-NULL) applies a BPS v1 patch.
 * When `rom_out` is NULL, checks magic, CRCs, source size, target size bounds,
 * and every command stream entry without touching any output buffer. */
static bool walk_bps(const uint8_t *patch, size_t patch_size,
                     const uint8_t *source, size_t source_size,
                     size_t max_size,
                     uint8_t *rom_out, size_t *out_size,
                     char *why, size_t why_cap) {
    if (patch_size < BPS_MAGIC_SIZE + 12u)
        return fail(why, why_cap,
                    "BPS patch is truncated: missing footer checksums.");

    const uint32_t expected_patch_crc = read_le32(patch + patch_size - 4u);
    const uint32_t actual_patch_crc = crc32_compute(patch, patch_size - 4u);
    if (actual_patch_crc != expected_patch_crc)
        return fail(why, why_cap,
                    "BPS patch checksum mismatch (corrupted patch file).");

    const uint32_t expected_src_crc = read_le32(patch + patch_size - 12u);
    const uint32_t expected_tgt_crc = read_le32(patch + patch_size - 8u);
    const uint32_t actual_src_crc = crc32_compute(source, source_size);
    if (actual_src_crc != expected_src_crc)
        return fail(why, why_cap,
                    "BPS source CRC-32 does not match the retail cartridge.");

    const size_t body_end = patch_size - 12u;
    size_t pos = BPS_MAGIC_SIZE;
    uint64_t bps_src_size = 0, bps_tgt_size = 0, meta_size = 0;
    if (!bps_read_vlq(patch, &pos, body_end, &bps_src_size) ||
        !bps_read_vlq(patch, &pos, body_end, &bps_tgt_size) ||
        !bps_read_vlq(patch, &pos, body_end, &meta_size))
        return fail(why, why_cap, "BPS header is truncated or malformed.");

    if (bps_src_size != (uint64_t)source_size)
        return fail(why, why_cap,
                    "BPS expects a %llu-byte source ROM; retail is %zu bytes.",
                    (unsigned long long)bps_src_size, source_size);
    if (bps_tgt_size < (uint64_t)ISSD_CARTRIDGE_MIN_SIZE ||
        bps_tgt_size > (uint64_t)max_size)
        return fail(why, why_cap,
                    "BPS target size %llu is outside the %zu-byte limit.",
                    (unsigned long long)bps_tgt_size, max_size);
    if (meta_size > (uint64_t)(body_end - pos))
        return fail(why, why_cap, "BPS metadata runs past the end of the patch.");
    pos += (size_t)meta_size;

    const size_t target_size = (size_t)bps_tgt_size;
    size_t out_offset = 0;
    int64_t src_rel = 0;
    int64_t tgt_rel = 0;

    while (pos < body_end) {
        uint64_t action = 0;
        if (!bps_read_vlq(patch, &pos, body_end, &action))
            return fail(why, why_cap, "BPS action stream is truncated.");
        uint32_t cmd = (uint32_t)(action & 3u);
        uint64_t len64 = (action >> 2) + 1u;
        if (len64 > (uint64_t)(target_size - out_offset))
            return fail(why, why_cap,
                        "BPS action writes past the declared target size.");
        size_t len = (size_t)len64;

        if (cmd == 0u) {
            /* SourceRead */
            if (out_offset > source_size || len > source_size - out_offset)
                return fail(why, why_cap,
                            "BPS SourceRead runs past the retail ROM.");
            if (rom_out) memcpy(rom_out + out_offset, source + out_offset, len);
            out_offset += len;
        } else if (cmd == 1u) {
            /* TargetRead */
            if (len > body_end - pos)
                return fail(why, why_cap,
                            "BPS TargetRead payload is truncated.");
            if (rom_out) memcpy(rom_out + out_offset, patch + pos, len);
            pos += len;
            out_offset += len;
        } else if (cmd == 2u) {
            /* SourceCopy */
            uint64_t d = 0;
            if (!bps_read_vlq(patch, &pos, body_end, &d))
                return fail(why, why_cap,
                            "BPS SourceCopy offset is truncated.");
            int64_t delta = (d & 1u) ? -(int64_t)(d >> 1) : (int64_t)(d >> 1);
            src_rel += delta;
            if (src_rel < 0 || (uint64_t)src_rel > (uint64_t)source_size ||
                (uint64_t)len > (uint64_t)source_size - (uint64_t)src_rel)
                return fail(why, why_cap,
                            "BPS SourceCopy offset is out of bounds.");
            if (rom_out) memcpy(rom_out + out_offset,
                                source + (size_t)src_rel, len);
            src_rel += (int64_t)len;
            out_offset += len;
        } else {
            /* TargetCopy (may overlap for RLE-style self-copy) */
            uint64_t d = 0;
            if (!bps_read_vlq(patch, &pos, body_end, &d))
                return fail(why, why_cap,
                            "BPS TargetCopy offset is truncated.");
            int64_t delta = (d & 1u) ? -(int64_t)(d >> 1) : (int64_t)(d >> 1);
            tgt_rel += delta;
            if (tgt_rel < 0 || (uint64_t)tgt_rel >= (uint64_t)out_offset)
                return fail(why, why_cap,
                            "BPS TargetCopy offset is out of bounds.");
            for (size_t i = 0; i < len; i++) {
                if (rom_out) rom_out[out_offset] = rom_out[(size_t)tgt_rel];
                out_offset++;
                tgt_rel++;
            }
        }
    }

    if (out_offset != target_size)
        return fail(why, why_cap,
                    "BPS output ended at %zu bytes; header declared %zu bytes.",
                    out_offset, target_size);

    if (rom_out) {
        const uint32_t actual_tgt_crc = crc32_compute(rom_out, target_size);
        if (actual_tgt_crc != expected_tgt_crc)
            return fail(why, why_cap,
                        "BPS target CRC-32 mismatch after patching.");
    }
    if (out_size) *out_size = target_size;
    return true;
}

static bool verify_retail_patch_base(char *why, size_t why_cap) {
    if (!retail_base || retail_size != (size_t)ISSD_RETAIL_SIZE)
        return fail(why, why_cap,
                    "No retail cartridge is stashed; a patch has no base to "
                    "apply to.");
    if (!issd_cartridge_sha256_matches(retail_base, retail_size,
                                       ISSD_RETAIL_SHA256))
        return fail(why, why_cap,
                    "The stashed image is not the original USA ROM; patches "
                    "apply to the retail cartridge only.");
    return true;
}

static int detect_patch_format(const uint8_t *patch_data, size_t patch_size,
                               char *why, size_t why_cap) {
    if (!patch_data) {
        fail(why, why_cap, "No patch data.");
        return 0;
    }
    if (patch_size >= BPS_MAGIC_SIZE &&
        memcmp(patch_data, BPS_MAGIC, BPS_MAGIC_SIZE) == 0)
        return 2; /* BPS */
    if (patch_size >= IPS_MAGIC_SIZE &&
        memcmp(patch_data, IPS_MAGIC, IPS_MAGIC_SIZE) == 0) {
        if (patch_size < IPS_MAGIC_SIZE + 3u) {
            fail(why, why_cap,
                 "IPS patch is only %zu bytes; a complete patch needs an EOF "
                 "marker after the header.", patch_size);
            return 0;
        }
        return 1; /* IPS */
    }
    fail(why, why_cap,
         "Not a recognized patch: missing PATCH (IPS) or BPS1 (BPS) signature.");
    return 0;
}

bool issd_cartridge_apply_patch(const uint8_t *patch_data, size_t patch_size,
                                uint8_t *rom_out, size_t rom_cap,
                                char *why, size_t why_cap) {
    if (!verify_retail_patch_base(why, why_cap)) return false;
    if (!rom_out || rom_cap < (size_t)ISSD_RETAIL_SIZE)
        return fail(why, why_cap,
                    "The output buffer must hold at least 2,097,152 bytes of "
                    "cartridge image.");

    /* Writing into or across the retained base would destroy the very image a
     * refusal is meant to preserve. */
    {
        uintptr_t out_start = (uintptr_t)rom_out;
        uintptr_t base_start = (uintptr_t)retail_base;
        if (out_start < base_start + retail_size &&
            base_start < out_start + rom_cap)
            return fail(why, why_cap,
                        "The output buffer overlaps the retained retail "
                        "image; apply into a separate buffer so a refused "
                        "patch cannot corrupt the base.");
    }

    const int fmt = detect_patch_format(patch_data, patch_size, why, why_cap);
    if (!fmt) return false;

    size_t target_size = 0;
    if (fmt == 1) {
        if (!walk_ips(patch_data, patch_size, retail_size, rom_cap,
                      NULL, &target_size, why, why_cap))
            return false;
        if (target_size > rom_cap)
            return fail(why, why_cap,
                        "IPS output size %zu exceeds the %zu-byte buffer.",
                        target_size, rom_cap);
        size_t copy_len = retail_size < target_size ? retail_size : target_size;
        memmove(rom_out, retail_base, copy_len);
        if (target_size > copy_len)
            memset(rom_out + copy_len, 0, target_size - copy_len);
        walk_ips(patch_data, patch_size, retail_size, rom_cap,
                 rom_out, NULL, why, why_cap);
    } else {
        if (!walk_bps(patch_data, patch_size, retail_base, retail_size,
                      rom_cap, NULL, &target_size, why, why_cap))
            return false;
        uint8_t *staged = (uint8_t *)malloc(target_size);
        if (!staged)
            return fail(why, why_cap, "No memory to stage BPS output.");
        const bool ok = walk_bps(patch_data, patch_size, retail_base,
                                 retail_size, target_size, staged, NULL,
                                 why, why_cap);
        if (!ok) {
            free(staged);
            return false;
        }
        memcpy(rom_out, staged, target_size);
        free(staged);
    }

    if (why && why_cap) why[0] = 0;
    return true;
}

bool issd_cartridge_apply_patch_alloc(const uint8_t *patch_data,
                                      size_t patch_size,
                                      uint8_t **rom_out, size_t *size_out,
                                      char *why, size_t why_cap) {
    if (rom_out) *rom_out = NULL;
    if (size_out) *size_out = 0;
    if (!rom_out || !size_out)
        return fail(why, why_cap, "Invalid patch output pointers.");
    if (!verify_retail_patch_base(why, why_cap)) return false;

    const int fmt = detect_patch_format(patch_data, patch_size, why, why_cap);
    if (!fmt) return false;

    size_t target_size = 0;
    if (fmt == 1) {
        if (!walk_ips(patch_data, patch_size, retail_size,
                      ISSD_CARTRIDGE_MAX_SIZE, NULL, &target_size,
                      why, why_cap))
            return false;
        uint8_t *out = (uint8_t *)calloc(1, target_size);
        if (!out)
            return fail(why, why_cap, "No memory for the patched cartridge.");
        size_t copy_len = retail_size < target_size ? retail_size : target_size;
        memcpy(out, retail_base, copy_len);
        walk_ips(patch_data, patch_size, retail_size, target_size,
                 out, NULL, why, why_cap);
        *rom_out = out;
        *size_out = target_size;
    } else {
        if (!walk_bps(patch_data, patch_size, retail_base, retail_size,
                      ISSD_CARTRIDGE_MAX_SIZE, NULL, &target_size,
                      why, why_cap))
            return false;
        uint8_t *out = (uint8_t *)malloc(target_size);
        if (!out)
            return fail(why, why_cap, "No memory for the patched cartridge.");
        if (!walk_bps(patch_data, patch_size, retail_base, retail_size,
                      target_size, out, NULL, why, why_cap)) {
            free(out);
            return false;
        }
        *rom_out = out;
        *size_out = target_size;
    }

    if (why && why_cap) why[0] = 0;
    return true;
}

/* --- the base image in play --------------------------------------------- */

#define ACTIVE_PATH_SIZE 512u
#define ACTIVE_SHA_SIZE  73u
static uint8_t *active_image;
static size_t   active_size;
static char     active_path[ACTIVE_PATH_SIZE];
static char     active_sha[ACTIVE_SHA_SIZE];
static bool     active_is_patch;

bool issd_cartridge_is_active(void) {
    return active_image != NULL;
}

/* Reads a whole file into a fresh buffer, bounded by `max_len`. */
static bool read_cartridge_file(const char *path, size_t max_len,
                                uint8_t **out, size_t *size,
                                char *why, size_t why_cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return fail(why, why_cap, "Cannot open '%s'.", path);
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return fail(why, why_cap, "Cannot measure '%s'.", path);
    }
    const long length = ftell(f);
    if (fseek(f, 0, SEEK_SET) != 0 || length <= 0) {
        fclose(f);
        return fail(why, why_cap, "'%s' is empty or unreadable.", path);
    }
    if (max_len && (size_t)length > max_len) {
        fclose(f);
        return fail(why, why_cap,
                    "'%s' is %ld bytes; maximum supported size is %zu bytes.",
                    path, length, max_len);
    }
    uint8_t *buffer = (uint8_t *)malloc((size_t)length);
    if (!buffer) {
        fclose(f);
        return fail(why, why_cap, "No memory to load '%s'.", path);
    }
    const bool complete = fread(buffer, 1, (size_t)length, f) == (size_t)length;
    fclose(f);
    if (!complete) {
        free(buffer);
        return fail(why, why_cap, "Could not read all of '%s'.", path);
    }
    *out = buffer;
    *size = (size_t)length;
    return true;
}

/* The pack's optional hash, checked when it carries one. */
static bool check_expected_hash(const uint8_t *image, size_t size,
                                const char *sha256, char *why, size_t why_cap) {
    if (!sha256 || !sha256[0]) return true;
    if (issd_cartridge_sha256_matches(image, size, sha256)) return true;
    return fail(why, why_cap,
                "The image does not match the pack's sha256.");
}

/* Builds the cartridge image a pack names: a full image (.sfc/.smc, stripping
 * a 512-byte copier header when present) or an IPS/BPS patch applied to the
 * retained retail image. Everything is validated before the caller sees it, so
 * a refusal leaves nothing behind. */
static bool prepare_cartridge(const char *file, bool is_patch,
                              const char *sha256, uint8_t **image_out,
                              size_t *size_out, char *why, size_t why_cap) {
    *image_out = NULL;
    *size_out = 0;

    if (is_patch) {
        uint8_t *patch = NULL;
        size_t patch_size = 0;
        if (!read_cartridge_file(file, MAX_PATCH_FILE_SIZE, &patch, &patch_size,
                                 why, why_cap))
            return false;
        uint8_t *out = NULL;
        size_t out_size = 0;
        const bool applied = issd_cartridge_apply_patch_alloc(
            patch, patch_size, &out, &out_size, why, why_cap);
        free(patch);
        if (!applied) return false;

        if (!issd_cartridge_validate_image(out, out_size, why, why_cap) ||
            !check_expected_hash(out, out_size, sha256, why, why_cap)) {
            free(out);
            return false;
        }
        *image_out = out;
        *size_out = out_size;
        return true;
    }

    uint8_t *out = NULL;
    size_t out_size = 0;
    if (!read_cartridge_file(file, ISSD_CARTRIDGE_MAX_SIZE + COPIER_HEADER_SIZE,
                             &out, &out_size, why, why_cap))
        return false;

    /* Auto-strip a 512-byte copier header (.smc / headered .sfc). */
    if (out_size >= ISSD_CARTRIDGE_MIN_SIZE + COPIER_HEADER_SIZE &&
        (out_size % 1024u) == COPIER_HEADER_SIZE) {
        out_size -= COPIER_HEADER_SIZE;
        memmove(out, out + COPIER_HEADER_SIZE, out_size);
    }

    if (!issd_cartridge_validate_image(out, out_size, why, why_cap) ||
        !check_expected_hash(out, out_size, sha256, why, why_cap)) {
        free(out);
        return false;
    }
    *image_out = out;
    *size_out = out_size;
    return true;
}

static uint8_t *retail_work_refresh(void) {
    if (!retail_base || !retail_work) return NULL;
    memcpy(retail_work, retail_base, ISSD_RETAIL_SIZE);
    base_in_play_is_work = true;
    return retail_work;
}

void issd_cartridge_clear_active(void) {
    free(active_image);
    active_image = NULL;
    active_size = 0;
    active_path[0] = 0;
    active_sha[0] = 0;
    active_is_patch = false;
    base_in_play_is_work = false;
}

const uint8_t *issd_cartridge_select_base(const char *file, bool is_patch,
                                          const char *sha256, size_t *size_out,
                                          bool *changed_out,
                                          char *why, size_t why_cap) {
    if (size_out) *size_out = 0;
    if (changed_out) *changed_out = false;
    if (why && why_cap) why[0] = 0;

    if (!file || !*file) {
        const bool was_playing_hack = active_image != NULL;
        const bool work_was_live = base_in_play_is_work;
        issd_cartridge_clear_active();
        uint8_t *work = retail_work_refresh();
        if (!work) {
            fail(why, why_cap, "No retail cartridge is stashed.");
            return NULL;
        }
        if (size_out) *size_out = ISSD_RETAIL_SIZE;
        if (changed_out) *changed_out = was_playing_hack || work_was_live;
        return work;
    }

    /* Same cartridge as the one already in play: keep the buffer, say so. */
    if (active_image && active_is_patch == is_patch &&
        strcmp(active_path, file) == 0 &&
        strcmp(active_sha, sha256 ? sha256 : "") == 0) {
        if (size_out) *size_out = active_size;
        return active_image;
    }

    uint8_t *image = NULL;
    size_t image_size = 0;
    if (!prepare_cartridge(file, is_patch, sha256, &image, &image_size,
                           why, why_cap)) {
        const bool was_playing_hack = active_image != NULL;
        const bool work_was_live = base_in_play_is_work;
        issd_cartridge_clear_active();
        uint8_t *work = retail_work_refresh();
        if (size_out) *size_out = work ? ISSD_RETAIL_SIZE : 0;
        if (changed_out) *changed_out = was_playing_hack || work_was_live;
        return work;
    }

    free(active_image);
    active_image = image;
    active_size = image_size;
    base_in_play_is_work = false;
    snprintf(active_path, sizeof active_path, "%s", file);
    snprintf(active_sha, sizeof active_sha, "%s", sha256 ? sha256 : "");
    active_is_patch = is_patch;
    if (changed_out) *changed_out = true;
    if (size_out) *size_out = image_size;
    return active_image;
}

void issd_cartridge_release(void) {
    free(retail_base);
    retail_base = NULL;
    retail_size = 0;
    free(retail_work);
    retail_work = NULL;
    base_in_play_is_work = false;
    free(active_image);
    active_image = NULL;
    active_size = 0;
    active_path[0] = 0;
    active_sha[0] = 0;
    active_is_patch = false;
}
