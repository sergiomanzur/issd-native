# ISSD Native — native PlayStation 5 port

This directory builds **International Superstar Soccer Deluxe** as a
native PS5 homebrew title (`PPSA19820`, **ISSD Native**) with the public
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk), PacBrew's PS5 SDL2
port, and the clean-room native-title runtime shim from
[ps5-native-app-boilerplate](https://github.com/drakmor/ps5-native-app-boilerplate).

The game code, generated recompilation sources and runner are shared with the
desktop/Android builds through `cmake/issd_sources.cmake`,
`recomp/generated/` and `deps/snesrecomp/runner/runner.cmake`.

## Outputs

A successful build produces:

| File | Purpose |
| --- | --- |
| `ps5/dist/PPSA19820/` | Complete ShadowMountPlus title folder |
| `ps5/dist/PPSA19820.zip` | The same folder as a ZIP, every entry stored `0777` |
| `ps5/dist/ISSDNative-PS5.pkg` | Installable PS5 debug fake package (fPKG), validated by UltraPack |

When run through `./build-all.sh --only ps5`, the same artifacts are staged in
`dist/ps5/` together with `SHA256SUMS`.

The folder contains:

```text
PPSA19820/
  eboot.bin              signed native PS5 ELF (development FSELF)
  sce_module/libc.prx    clean-room runtime loader shim
  sce_sys/param.json     title identity, memory size and metadata
  sce_sys/icon0.png      512x512 home-screen icon
  sce_sys/pic0.dds       3840x2160 BC7 selection background
  sce_sys/pic1.dds       3840x2160 BC7 launch background
  aot_boot_deny.txt      SNESRecomp boot deny list
  assets/rom/isss_deluxe.sfc   personal-use retail dump (when embedded)
  assets/mods/...        shipped mod packs
```

## Installing on a PS5

Homebrew must already be enabled with a compatible loader.

### ShadowMountPlus (folder or ZIP)

1. Copy the `PPSA19820` folder to `/data/homebrew/PPSA19820/` over FTP or USB
   (or unzip `PPSA19820.zip` directly into `/data/homebrew/`).
2. Let ShadowMountPlus rescan `/data/homebrew`.
3. Start **ISSD Native** from the home screen.

### Installable PKG

1. Copy `ISSDNative-PS5.pkg` to the console (USB or internal storage).
2. Install it with a fPKG/package installer or ShadowMountPlus on a jailbroken
   console with fPKG launch support (for example kstuff-lite on firmware 11.60,
   which UltraPack 3.0.0 was tested with).
3. Start **ISSD Native** from the home screen.

The PKG embeds the same title folder and has passed UltraPack's 36-point fPKG
validation (`0 warned, 0 failed`). Firmware support for fPKG launching depends
on the jailbreak, not the package builder. The directory-style title uses the
native-title baseline validated upstream on firmware 6.02 and 12.70.

## What is PS5-specific

- **Video:** PacBrew's PS5 SDL2 exposes a framebuffer window surface and a
  software renderer, not GPU `SDL_Renderer` drivers. `ISSDNative/issd_ps5.c`
  creates a software renderer over the window surface and presents each frame
  with `SDL_UpdateWindowSurface()`. All game, launcher, menu and overlay draw
  calls are unchanged.
- **Storage:** `/app0` is the read-only package. The default cartridge, mod
  packs and boot-deny list live under `/app0`; configuration and saves are
  written to `/download0/issd_native.cfg` and `/download0/saves/`.
- **Input/audio:** DualSense (and other controllers exposed by SDL) uses the
  existing SDL GameController path. PS5 keyboard initialization is wrapped out
  in `ps5/src/ps5_compat.cpp`; the game is controller-only on PS5. Audio uses
  SDL's PS5 audio backend at 48 kHz.
- **Memory:** the native title heap is small, so allocations of 256 KiB or more
  are served from anonymous `mmap()` regions and released with `munmap()`,
  matching the hardware-tested boilerplate pattern. `param.json` requests
  256 MiB of flexible memory.
- **Restart:** save-and-restart uses the existing in-process soft reset instead
  of `execv("/proc/self/exe")`.

## Presentation art

`sce_sys/icon0.png` is the 512x512 home-screen icon. `sce_sys/pic0.dds`
(selection background) and `sce_sys/pic1.dds` (launch background) are original
3840x2160 BC7_UNORM DX10 artwork drawn from code by
`tools/make_presentation_assets.py`; the editable PNG sources are
`sce_sys/background-source.png` and `sce_sys/launch-background-source.png`.
UltraPack also derives `icon0.dds`, `pic0.png` and `pic1.png` inside the fPKG.

To regenerate the PNG sources:

```bash
python3 ps5/tools/make_presentation_assets.py
```

Convert each source PNG to the console's single-surface BC7 DDS profile with
DirectXTex `texconv` (`-f BC7_UNORM -m 1 -dx10 -srgbi -ft dds`), then store the
results as `sce_sys/pic0.dds` and `sce_sys/pic1.dds`.

## Building

Builds run in WSL Ubuntu 24.04 (or Linux) with Clang 18, lld 18, Ninja, Python
3, `wget`, `unzip`, `tar`, `pkg-config`, `ccache` and GNU Make. On Ubuntu/WSL:

```bash
sudo apt-get install clang-18 lld-18 llvm-18 make ninja-build pkg-config \
  python3 wget unzip tar ccache
```

From the repository root (Git Bash on Windows or WSL):

```bash
./build-all.sh --only ps5
```

Or run the Linux-side build script directly in WSL:

```bash
bash scripts/build-ps5.sh
```

`ps5/tools/build.sh [Folder|Pkg|All]` can be called directly from WSL for a
folder-only or package-only build. The build verifies every downloaded tool
against its pinned SHA-256 and caches it under `ps5/.deps/`:

| Tool | Version | Verified SHA-256 |
| --- | --- | --- |
| PS5 payload SDK | v0.42 | `8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da` |
| zlib source | 1.3.2 | `bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16` |
| PacBrew ports sysroot | v0.40.2 | `a85f65de418a8e6a898c6c3e3c870d50fff7618a200e4dd59ea9692af6ecec4d` |
| PS5 UltraPack (Linux x64) | 3.0.0 | `e5976f2f72555c15845b5579b84bdf370ae04c23401873d783a36b904b72ef57` |

### Cartridge ROM

The PS5 build defaults to embedding the supported 2 MB headerless USA retail
dump so the installed title is ready to launch offline with no external file
route. The ROM is never tracked by git; it is copied into the built package
from the local file:

```text
International Superstar Soccer Deluxe (USA).sfc
```

in the repository root, or from `ISSD_ROM=/path/to/rom.sfc`. The build checks
its exact size and SHA-256. This self-contained package is for personal use
with a cartridge dump you own. To build a launcher-only title without a ROM
(for example when distributing source-built binaries publicly), set
`ISSD_PS5_ALLOW_MISSING_ROM=1`.

## Limitations / validation scope

- The native PS5 binary, signed `eboot.bin`, runtime shim, ZIP permissions and
  fPKG were built and statically validated (ELF/FSELF inspection, UltraPack
  36/36 checks). A physical PS5 was not available in this build environment;
  on-device playtesting and performance measurement remain necessary.
- Rendering is CPU software rendering (PacBrew SDL2 limitation), capped by the
  console's display mode reported through SDL.
- Only controller input is available on PS5; PC keyboard binding screens remain
  present in the UI but receive no keyboard events.

## Credits and licenses

The native-title build tooling and clean-room runtime shim come from
[ps5-native-app-boilerplate](https://github.com/drakmor/ps5-native-app-boilerplate)
by BlackBearReloaded (GPL-3.0-or-later), with Ninja/incremental-build and
packaging improvements from
[syobon-action-ps5](https://github.com/kvaps/syobon-action-ps5) by Andrei Kvapil
(GPL-3.0-or-later). PS5 UltraPack is by Knutwurst (GPL-3.0-or-later plus its
additional attribution terms; see `THIRD_PARTY_NOTICES.md`). See
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for component details.
