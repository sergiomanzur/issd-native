#!/usr/bin/env bash
# Native PS5 build, run inside WSL by build-all.sh (or directly from Linux/WSL).
#
# Produces a ShadowMountPlus title folder and ZIP plus an installable fPKG:
#   ps5/dist/PPSA19820/                 title folder (/data/homebrew/PPSA19820)
#   ps5/dist/PPSA19820.zip              folder ZIP with 0777 entry modes
#   ps5/dist/ISSDNative-PS5.pkg         installable PS5 fake package (fPKG)
#
# The build fetches the pinned public PS5 payload SDK, zlib, PacBrew SDL2 and
# PS5 UltraPack into ps5/.deps after verifying their published SHA-256 hashes.
# A self-contained title embeds the local verified 2 MB retail cartridge dump;
# set ISSD_ROM to another copy or ISSD_PS5_ALLOW_MISSING_ROM=1 to omit it.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO"

for cmd in clang-18 clang++-18 llvm-ar-18 llvm-ranlib-18 make ninja python3 pkg-config wget unzip tar sha256sum ccache; do
    command -v "$cmd" >/dev/null || {
        echo "[build-ps5] missing host tool: $cmd (Ubuntu: sudo apt-get install clang-18 lld-18 llvm-18 make ninja-build pkg-config python3 wget unzip tar ccache)" >&2
        exit 1
    }
done

bash ps5/tools/build.sh All

echo "[build-ps5] $(ls -l ps5/dist/PPSA19820/eboot.bin | awk '{print $5 " bytes eboot.bin"}')"
echo "[build-ps5] $(ls -l ps5/dist/ISSDNative-PS5.pkg | awk '{print $5 " bytes ISSDNative-PS5.pkg"}')"
