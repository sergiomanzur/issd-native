#!/usr/bin/env bash
# Fetch and verify the pinned PS5 UltraPack release used to build the fPKG.
# The release bundle exposes its backend CLI through --backend-internal.

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cache="$root/.deps/ultrapack"
version=3.0.0
archive="$cache/PS5-UltraPack-$version-linux-x64.tar.gz"
url="https://github.com/knutwurst/ps5-ultrapack/releases/download/v$version/PS5-UltraPack-$version-linux-x64.tar.gz"
hash=e5976f2f72555c15845b5579b84bdf370ae04c23401873d783a36b904b72ef57
tool="$cache/PS5 UltraPack/PS5 UltraPack"

if [[ -x $tool ]]; then
    printf '%s\n' "$cache/PS5 UltraPack"
    exit 0
fi

for command in wget tar sha256sum; do
    command -v "$command" >/dev/null || {
        echo "missing required command for PS5 UltraPack: $command" >&2
        exit 2
    }
done

mkdir -p "$cache"
if [[ ! -f $archive ]] || ! printf '%s  %s\n' "$hash" "$archive" | sha256sum --check --strict >/dev/null 2>&1; then
    temporary="$archive.download"
    echo "==> [ultrapack] Downloading PS5 UltraPack $version (about 91 MB)" >&2
    wget -q "$url" -O "$temporary"
    printf '%s  %s\n' "$hash" "$temporary" | sha256sum --check --strict >&2
    mv "$temporary" "$archive"
fi
tar -xzf "$archive" -C "$cache"
[[ -x $tool ]] || {
    echo "PS5 UltraPack bundle is incomplete: $tool" >&2
    exit 2
}
printf '%s\n' "$cache/PS5 UltraPack"
