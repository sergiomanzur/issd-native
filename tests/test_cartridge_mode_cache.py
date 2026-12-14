"""The retail/hack execution-mode decision must not rehash the ROM every frame.

IssdRefreshSaveContext() is called once per simulation loop and for every SDL
event. Hashing the 2 MB cartridge there costs >10 ms per call on desktop and
much more on SteamOS/Android, so the mode is cached until the base cartridge
changes.
"""
from pathlib import Path
import subprocess

from test_config_persistence import compile_c
from test_snapshot_transactional import function


def test_execution_mode_caches_cartridge_identity_and_tracks_active_pack(tmp_path):
    repo = Path(__file__).resolve().parents[1]
    main = (repo / "ISSDNative/main.c").read_text(encoding="utf-8")
    source = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "issd_cartridge.h"
static uint8_t rom[1];
static uint8_t *g_base_rom_data = rom;
static size_t g_rom_size = ISSD_RETAIL_SIZE;
static bool g_cartridge_hack_mode = false;
static bool g_base_rom_identity_valid = false;
static bool g_base_rom_is_retail = false;
static int g_cartridge_bounce_mode = -1;
static int bounce_mode = -1;
static unsigned hash_calls;
static bool hash_retail = true;
static bool cartridge_active = false;

bool issd_cartridge_is_active(void) { return cartridge_active; }
bool issd_cartridge_sha256_matches(const uint8_t *data, size_t size,
                                   const char *expected) {
    (void)data; (void)size; (void)expected;
    hash_calls++;
    return hash_retail;
}
void interp_bridge_set_bounce_enabled(bool enabled) {
    bounce_mode = enabled ? 1 : 0;
}
''' + function(main, "static bool IssdIsRetailCartridge(") + \
        function(main, "static void IssdUpdateCartridgeExecutionMode(") + r'''
int main(void) {
    (void)g_base_rom_is_retail;
    /* Repeated per-frame/per-event refreshes must not rehash the 2 MB ROM. */
    for (int i = 0; i < 100; i++) IssdUpdateCartridgeExecutionMode();
    assert(hash_calls == 1);
    assert(!g_cartridge_hack_mode);
    assert(bounce_mode == 1);

    /* Enabling/removing a cartridge pack changes mode without rehashing. */
    cartridge_active = true;
    for (int i = 0; i < 100; i++) IssdUpdateCartridgeExecutionMode();
    assert(hash_calls == 1);
    assert(g_cartridge_hack_mode);
    assert(bounce_mode == 0);
    cartridge_active = false;
    IssdUpdateCartridgeExecutionMode();
    assert(hash_calls == 1);
    assert(!g_cartridge_hack_mode);
    assert(bounce_mode == 1);

    /* A new base image invalidates the cached identity and hashes once. */
    g_base_rom_identity_valid = false;
    hash_retail = false;
    for (int i = 0; i < 100; i++) IssdUpdateCartridgeExecutionMode();
    assert(hash_calls == 2);
    assert(g_cartridge_hack_mode);
    assert(bounce_mode == 0);
    return 0;
}
'''
    path = tmp_path / "mode_cache.c"
    path.write_text(source, encoding="utf-8")
    exe = tmp_path / "mode_cache.exe"
    compile_c(exe, repo, [path], [repo / "ISSDNative"])
    result = subprocess.run([str(exe)], cwd=tmp_path, capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
