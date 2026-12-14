/* Cartridge packs: a mod supplies either a complete replacement cartridge
 * image (.sfc/.smc, headerless or 512-byte copier-headered) or a patch (.ips
 * or .bps) applied to the user's own verified retail ROM. This header carries
 * the retail identity (one source of truth, also consumed by the launcher) and
 * the pure-C operations main.c needs at boot and in-process restart.
 *
 * Cartridge packs execute in interpreter-everywhere mode so modified code,
 * relocated tables, expanded ROMs (up to 8 MB), LoROM/HiROM/ExHiROM layouts,
 * and battery SRAM all run directly from the substituted cartridge bytes. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* International Superstar Soccer Deluxe (USA), headerless. The launcher has
 * verified this size and hash since before cartridge packs existed; moving
 * them here keeps one definition for the launcher and the patch path. */
#define ISSD_RETAIL_SIZE 2097152
/* A copier header is metadata, not cartridge data. The launcher has always
 * accepted 2,097,664 bytes as 2 MB plus this prefix; main strips the same
 * prefix when it hands a loader buffer to the runner. */
#define ISSD_COPIER_HEADER_SIZE 512u
/* Bounds for substituted SNES cartridge images (32 KB LoROM bank up to 8 MB
 * ExHiROM / expanded LoROM hacks). */
#define ISSD_CARTRIDGE_MIN_SIZE 32768u
#define ISSD_CARTRIDGE_MAX_SIZE (8u * 1024u * 1024u)
#define ISSD_RETAIL_SHA256 \
    "d2fe66c1ce66c65ce14e478c94be2e616f9e2cad374b5783a6a64d3c1a99cfa9"

/* Copies the normalized retail image into memory the module owns and keeps it
 * for later patching. A 512-byte copier header is dropped here; only the
 * headerless 2 MB shape is retained. The caller keeps its own buffer and may
 * keep writing to it - the mod engine patches the image the game plays. The
 * retained copy is immutable: nothing outside this module ever receives that
 * pointer, and the engine is handed a separate work copy (see
 * issd_cartridge_select_base). Every call replaces the previous copy, and a
 * refusal (including a NULL or zero-size buffer) clears it. `why` receives
 * prose on refusal and is untouched on success.
 *
 * This is a boot-time operation: a refused call frees the retained images, so
 * the caller must not have one selected for play at the moment it runs. */
bool issd_cartridge_stash_retail(const uint8_t *rom, size_t size,
                                 char *why, size_t why_cap);

/* The retained retail image and its size, or NULL/0 when nothing is stashed.
 * `size` may be NULL. This is the immutable stash: it is the patch base and
 * the source of the work copy, never the image the engine writes into. */
const uint8_t *issd_cartridge_retail(size_t *size);

/* True when a cartridge mod pack is currently supplying the active image. */
bool issd_cartridge_is_active(void);

/* Frees every image the module owns: the retained retail copy and the pack
 * image currently in play. Called once by the process exit path; safe to call
 * when nothing was stashed. */
void issd_cartridge_release(void);

/* The base image the enabled stack asks for, decided once at boot and again
 * after every in-process restart. `file` is issd_mod_cartridge_resolve's full
 * path, or NULL/empty when no cartridge pack is active; `is_patch` and
 * `sha256` are its other outputs (an empty hash is not checked).
 *
 * Always returns module-owned WRITABLE memory and, in `size_out`, its size:
 * the pack image when one is active, otherwise a work copy of the immutable
 * retail stash. The stash itself is never returned, because the mod engine
 * writes packs into whatever this hands it. Every call that selects retail
 * refreshes the work copy to pristine bytes first, so a restart after a session
 * of pack writes starts clean and a patch base stays verified.
 *
 * Because that refresh discards pack writes that may already be in play,
 * `changed_out` reports true both when the base moved and when a refreshed
 * work copy is the base already playing; the caller must then rebase its live
 * image and re-apply the packs. An image that cannot be opened, fails
 * structural validation, or does not match the pack's hash is refused with
 * prose in `why`; the refreshed retail work copy is returned instead so a
 * broken pack never leaves a half-built image in play. Asking for the same
 * file, mode and hash as the current pack returns that same buffer and reports
 * no change. */
const uint8_t *issd_cartridge_select_base(const char *file, bool is_patch,
                                          const char *sha256, size_t *size_out,
                                          bool *changed_out,
                                          char *why, size_t why_cap);

/* Drops the pack image currently in play and forgets which pack supplied it.
 * Called when the engine goes back to the loader buffer main owns (boot or
 * restart with no cartridge pack active), because that buffer is not the
 * module's: leaving the pack image marked as live would let a later selection
 * return it unchanged while the engine plays something else. */
void issd_cartridge_clear_active(void);

/* Applies an IPS or BPS patch to the stashed retail image and writes the
 * result into the caller's fixed buffer `rom_out[rom_cap]`. The whole patch is
 * validated before a single byte is written, so on refusal `rom_out` is
 * untouched and the caller keeps playing the retail cartridge. The base must
 * hash to ISSD_RETAIL_SHA256, `rom_out` must not overlap the retained retail
 * image, and the patched output must fit within `rom_cap` (pass a larger
 * buffer or use `issd_cartridge_apply_patch_alloc` for expanded ROM hacks up
 * to ISSD_CARTRIDGE_MAX_SIZE). */
bool issd_cartridge_apply_patch(const uint8_t *patch_data, size_t patch_size,
                                uint8_t *rom_out, size_t rom_cap,
                                char *why, size_t why_cap);

/* Applies an IPS (with optional expansion up to 8 MB or valid truncation) or
 * BPS v1 patch to the stashed retail image, allocating the exact output buffer
 * with malloc(). On success `*rom_out` and `*size_out` are populated and the
 * caller owns `*rom_out`; on refusal neither is allocated and `why` explains. */
bool issd_cartridge_apply_patch_alloc(const uint8_t *patch_data,
                                      size_t patch_size,
                                      uint8_t **rom_out, size_t *size_out,
                                      char *why, size_t why_cap);

/* Structural checks for a headerless SNES cartridge image: size between
 * ISSD_CARTRIDGE_MIN_SIZE (32 KB) and ISSD_CARTRIDGE_MAX_SIZE (8 MB), a valid
 * LoROM, HiROM or ExHiROM internal header, and a cartridge hardware type the
 * runtime supports (ROM-only, SRAM, SuperFX, SA-1, S-DD1, or Cx4). The
 * optional pack `sha256` check is the caller's, on top of this. */
bool issd_cartridge_validate_image(const uint8_t *rom, size_t size,
                                   char *why, size_t why_cap);

/* Compares the image against a 64-character hexadecimal SHA-256. Case is
 * accepted either way; a malformed or missing expected value is a miss. */
bool issd_cartridge_sha256_matches(const uint8_t *rom, size_t size,
                                   const char *expected_hex);

#ifdef __cplusplus
}
#endif
