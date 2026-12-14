#!/usr/bin/env bash
# ISSD Native - native PS5 title build.
#
# Builds the shared ISSD Native sources (cmake/issd_sources.cmake,
# recomp/generated and deps/snesrecomp/runner/runner.cmake) against the public
# PS5 payload SDK and PacBrew SDL2, links and signs eboot.bin, and assembles
# the ShadowMountPlus application folder and ZIP under ps5/dist/.
#
# Set ISSD_PS5_ALLOW_MISSING_ROM=1 to build a title without a bundled
# cartridge. By default a self-contained title embeds the verified 2 MB
# headerless USA dump from ISSD_ROM or the repository root (never tracked).

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
repo=$(cd -- "$root/.." && pwd)
format=${1:-Folder}
format=${format,,}
case "$format" in folder|pkg|all) ;; *)
    echo "usage: tools/build.sh [Folder|Pkg|All]" >&2
    exit 2
esac

for command in python3 sha256sum; do
    command -v "$command" >/dev/null || {
        echo "missing required command: $command" >&2
        exit 2
    }
done

bash "$root/tools/setup-native-dependencies.sh" >/dev/null

param="$root/sce_sys/param.json"
title_id=$(python3 - "$param" <<'PY'
import json, re, sys

with open(sys.argv[1], encoding="utf-8") as source:
    value = json.load(source)

title_id = value.get("titleId", "")
concept_id = value.get("conceptId", "")
content_id = value.get("contentId", "")
if not re.fullmatch(r"PPSA\d{5}", title_id):
    raise SystemExit("param.json titleId must use PPSA followed by five digits")
if not re.fullmatch(r"\d{5}", concept_id):
    raise SystemExit("param.json conceptId must contain five digits")
if (not re.fullmatch(r"[A-Z]{2}\d{4}-PPSA\d{5}_00-[A-Z0-9]{16}", content_id)
        or title_id not in content_id):
    raise SystemExit("param.json contentId must be valid and contain titleId")
if not re.fullmatch(r"\d{2}\.\d{3}\.\d{3}", value.get("contentVersion", "")):
    raise SystemExit("param.json contentVersion must use NN.NNN.NNN")
if not re.fullmatch(r"\d{2}\.\d{2}", value.get("masterVersion", "")):
    raise SystemExit("param.json masterVersion must use NN.NN")
size = value.get("downloadDataSize")
if isinstance(size, bool) or not isinstance(size, int) or size < 0:
    raise SystemExit("param.json downloadDataSize must be a non-negative integer")

category = value.get("applicationCategoryType")
badge = value.get("contentBadgeType")
if (category, badge) not in {(0, 1), (65536, 2)}:
    raise SystemExit("param.json category and badge must describe a game or media app")
if category == 0:
    intents = value.get("gameIntent", {}).get("permittedIntents", [])
    if not any(item.get("intentType") == "launchActivity" for item in intents):
        raise SystemExit("game param.json must permit the launchActivity intent")
elif "gameIntent" in value:
    raise SystemExit("media param.json must not contain gameIntent")

localized = value.get("localizedParameters", {})
language = localized.get("defaultLanguage", "")
title = localized.get(language, {}).get("titleName", "")
if not isinstance(title, str) or not title.strip():
    raise SystemExit("param.json default-language titleName cannot be empty")
print(title_id)
PY
)

# Loader/container constants validated on firmware 6.02 and 12.70 by the
# upstream native-app boilerplate. Deliberately independent of contentVersion.
module_sdk=0x02000009
companion_sdk=0x08050001
fself_magic=0x1D3D154F

bash "$root/tools/validate-assets.sh" "$root/sce_sys"

sdk_root="$root/.deps/native/ps5-payload-sdk"
build="$root/build"
dist="$root/dist"
native="$root/tooling/native"
tool="$build/host/ps5-native-tool"
mkdir -p "$build/host" "$build/obj" "$dist"
bash "$root/tools/build-host-tools.sh"
source "$root/tools/ninja-build.sh"
ninja_begin "$build/app.ninja"
target_compiler=$(command -v "${PS5_CLANG:-clang-18}")

# Collect the port's shared source list from the same CMake manifests the
# desktop and Android builds use, so this port cannot drift from them.
mapfile -d '' -t source_paths < <(python3 - "$repo" "$root" <<'PY'
from pathlib import Path
import re, sys

repo = Path(sys.argv[1])
ps5 = Path(sys.argv[2])
seen = []
def add(path_text):
    p = repo / path_text
    if not p.is_file():
        raise SystemExit(f"source listed by build manifests is missing: {path_text}")
    rel = p.relative_to(repo).as_posix()
    if rel not in seen:
        seen.append(rel)

cmake = (repo / "cmake/issd_sources.cmake").read_text(encoding="utf-8")
block = re.search(r"set\(ISSD_GAME_SOURCES\b(.*?)\)", cmake, re.S)
if not block:
    raise SystemExit("ISSD_GAME_SOURCES not found in cmake/issd_sources.cmake")
for item in re.findall(r'\$\{ISSD_ROOT\}/([^"\s)]+)', block.group(1)):
    add(item)

for generated in sorted((repo / "recomp/generated").glob("*.c")):
    add(generated.relative_to(repo).as_posix())

runner = (repo / "deps/snesrecomp/runner/runner.cmake").read_text(encoding="utf-8")
rblock = re.search(r"set\(SNESRECOMP_RUNNER_SOURCES\b(.*?)\n\)", runner, re.S)
if not rblock:
    raise SystemExit("SNESRECOMP_RUNNER_SOURCES not found in runner.cmake")
for item in re.findall(r'\$\{SNESRECOMP_RUNNER_ROOT\}/([A-Za-z0-9_./-]+)', rblock.group(1)):
    add("deps/snesrecomp/runner/" + item)
# Added by a separate list(APPEND ...) in runner.cmake (Cx4 coprocessor).
add("deps/snesrecomp/runner/src/snes/cx4.c")

for extra in sorted((ps5 / "src").glob("*")):
    if extra.suffix in (".c", ".cc", ".cpp"):
        add(extra.relative_to(repo).as_posix())

for item in seen:
    sys.stdout.write(item + "\0")
PY
)

sources=("${source_paths[@]}")
(( ${#sources[@]} > 0 )) || { echo "no PS5 sources found" >&2; exit 2; }

definitions=(ISSD_PS5=1 SNESRECOMP_SDL3=0 SNESRECOMP_ENABLE_MODS=0)
includes=(
    "$repo/recomp/config"
    "$repo/ISSDNative"
    "$repo/deps/snesrecomp/runner/src"
    "$repo/deps/snesrecomp/runner/src/snes"
    "$repo/deps/snesrecomp/runner/src/desktop"
    "$repo/recomp/generated"
)

# Link-time wrappers (symbols supplied by ps5/src/ps5_compat.cpp).
wrap_symbols=(sceKeyboardInit sceKeyboardOpen sceKeyboardReadState
    sceKeyboardClose sceImeDialogGetStatus
    malloc free calloc realloc posix_memalign)
wrap_options=()
for symbol in "${wrap_symbols[@]}"; do
    wrap_options+=("--wrap=$symbol")
done

pacbrew_resolution=$(bash "$root/tools/setup-pacbrew-dependencies.sh" --resolve sdl2)
mapfile -d '' -t pacbrew_cflags < <(python3 -c \
    'import json,sys; [print(v, end="\0") for v in json.loads(sys.argv[1])["cflags"]]' \
    "$pacbrew_resolution")
mapfile -d '' -t pacbrew_libs < <(python3 -c \
    'import json,sys; [print(v, end="\0") for v in json.loads(sys.argv[1])["libs"] if not v.startswith("-D")]' \
    "$pacbrew_resolution")
pacbrew_root=$(python3 -c 'import json,sys; print(json.loads(sys.argv[1])["root"])' \
    "$pacbrew_resolution")
# PacBrew's SDL names the console's system libraries with -l: their stubs are the SDK's.
pacbrew_libs+=("-L$sdk_root/target/lib")

objects=()
for source in "${sources[@]}"; do
    [[ $source =~ ^[A-Za-z0-9_./-]+\.(c|cc|cpp)$ && -f $repo/$source ]] || {
        echo "invalid source: $source" >&2
        exit 2
    }
    object="$build/obj/$source.o"
    mkdir -p "$(dirname "$object")"
    if [[ $source == *.c ]]; then standard=-std=gnu11; else standard=-std=gnu++20; fi
    args=("$standard" -O2 -w -Wno-implicit-function-declaration -ffunction-sections -fdata-sections)
    [[ $source == *.c ]] || args+=(-fno-exceptions -fno-rtti)
    for definition in "${definitions[@]}"; do
        args+=("-D$definition")
    done
    for include in "${includes[@]}"; do
        args+=("-I$include")
    done
    args+=("${pacbrew_cflags[@]}")
    ninja_inputs=("$repo/$source" "$root/tooling/prospero-clang18" "$target_compiler")
    ninja_edge CC "$object" env PS5_PAYLOAD_SDK="$sdk_root" \
        PS5_CLANG="$target_compiler" USE_CCACHE="${USE_CCACHE:-0}" \
        sh "$root/tooling/prospero-clang18" "${args[@]}" \
        -MD -MF "$object.d" -c "$repo/$source" -o "$object"
    objects+=("$object")
done

for name in app_crt app_cpp_runtime; do
    object="$build/obj/$name.o"
    ninja_inputs=("$native/$name.cpp" "$root/tooling/prospero-clang18" "$target_compiler")
    ninja_edge CXX "$object" env PS5_PAYLOAD_SDK="$sdk_root" \
        PS5_CLANG="$target_compiler" USE_CCACHE="${USE_CCACHE:-0}" \
        sh "$root/tooling/prospero-clang18" \
        -std=gnu++20 -O2 -Wall -Wextra -fno-exceptions -fno-rtti \
        -ffunction-sections -fdata-sections -MD -MF "$object.d" \
        -c "$native/$name.cpp" -o "$object"
done

link_inputs=("$build/obj/app_crt.o" "$build/obj/app_cpp_runtime.o" "${objects[@]}")
link_inputs+=(--start-group "${pacbrew_libs[@]}" --end-group)
ninja_inputs=("$native/ps5-pie.ld" "$native/app-symbols.map" "$sdk_root/bin/prospero-lld")
for input in "${link_inputs[@]}" "$sdk_root"/target/lib/*.so; do
    [[ $input == -* ]] || ninja_inputs+=("$input")
done
while IFS= read -r -d '' input; do
    ninja_inputs+=("$input")
done < <(find "$pacbrew_root" -type f \( -name '*.a' -o -name '*.so' \) -print0 | sort -z)
ninja_edge LINK "$build/llvm-pie.elf" "$sdk_root/bin/prospero-lld" -T "$native/ps5-pie.ld" --eh-frame-hdr \
    "${wrap_options[@]}" --version-script "$native/app-symbols.map" \
    -e _start -o "$build/llvm-pie.elf" "${link_inputs[@]}" \
    --as-needed "$sdk_root"/target/lib/*.so
ninja_inputs=("$build/llvm-pie.elf" "$tool" "$sdk_root"/target/lib/*.so)
ninja_edge CONVERT "$build/eboot.elf" "$tool" link --in "$build/llvm-pie.elf" --out "$build/eboot.elf" \
    --stub-dir "$sdk_root/target/lib" --module-sdk "$module_sdk" \
    --companion-sdk "$companion_sdk" --file-name eboot.elf
ninja_run

app="$dist/$title_id"
rm -rf -- "$app"
mkdir -p "$app/sce_sys" "$app/sce_module" "$app/assets/rom"
"$tool" self --sign --in "$build/eboot.elf" --out "$app/eboot.bin" \
    --magic "$fself_magic"

cp "$param" "$app/sce_sys/param.json"
for asset in icon0.png pic0.dds pic1.dds snd0.at9; do
    [[ -f $root/sce_sys/$asset ]] && cp "$root/sce_sys/$asset" "$app/sce_sys/$asset"
done

# Shipped mod packs and the runtime boot-deny list.
if [[ -d $repo/mods ]]; then
    cp -a "$repo/mods" "$app/assets/mods"
fi
cp "$repo/recomp/aot_boot_deny.txt" "$app/aot_boot_deny.txt"

# Personal-use, self-contained cartridge image. The project does not track or
# redistribute the ROM, but this local build can embed the user's verified
# headerless USA dump so the installed title launches without an external
# file route. ISSD_PS5_ALLOW_MISSING_ROM=1 builds a launcher-only title.
rom="${ISSD_ROM:-$repo/International Superstar Soccer Deluxe (USA).sfc}"
if [[ -f $rom ]]; then
    python3 - "$rom" <<'PY'
import hashlib, pathlib, sys
path = pathlib.Path(sys.argv[1])
data = path.read_bytes()
if len(data) != 2097152 or hashlib.sha256(data).hexdigest() != "d2fe66c1ce66c65ce14e478c94be2e616f9e2cad374b5783a6a64d3c1a99cfa9":
    raise SystemExit(f"ROM is not the supported 2 MB headerless ISSD (USA) dump: {path}")
PY
    cp "$rom" "$app/assets/rom/isss_deluxe.sfc"
elif [[ ${ISSD_PS5_ALLOW_MISSING_ROM:-0} == 1 ]]; then
    rmdir "$app/assets/rom"
    echo "warning: building without a bundled cartridge (ISSD_PS5_ALLOW_MISSING_ROM=1)" >&2
else
    echo "missing verified ISSD (USA) ROM at '$rom'; set ISSD_ROM or ISSD_PS5_ALLOW_MISSING_ROM=1" >&2
    exit 2
fi

[[ -f $root/runtime/libc.prx ]] || bash "$root/tools/rebuild-libc.sh"
(cd "$root/runtime" && sha256sum --check --strict libc.prx.sha256)
cp "$root/runtime/libc.prx" "$app/sce_module/libc.prx"
"$tool" self --inspect --file "$app/sce_module/libc.prx"
"$tool" self --inspect --file "$app/eboot.bin"

printf '==> [zip] Archiving the application folder\n'
rm -f -- "$dist/$title_id.zip"
(cd "$dist" && python3 -m zipfile -c "$title_id.zip" "$title_id")
# Every entry stored as 0777: the console only starts an app whose files are open to all.
python3 "$root/tools/zip-open-modes.py" "$dist/$title_id.zip"

if [[ $format == pkg || $format == all ]]; then
    ultrapack=$(bash "$root/tools/fetch-ultrapack.sh")
    pkg_work="$build/pkg-out"
    pkg_out="$dist/ISSDNative-PS5.pkg"
    rm -rf -- "$pkg_work"
    mkdir -p "$pkg_work"
    rm -f -- "$pkg_out"
    printf '==> [pkg] Building installable PS5 fPKG with UltraPack\n'
    "$ultrapack/PS5 UltraPack" --backend-internal placeholder "$pkg_work" \
        --fpkg-build "$app" --fpkg-inner kraken --fpkg-kraken-backend builtin
    built_pkg=$(find "$pkg_work" -maxdepth 1 -type f -name '*.pkg' -print -quit)
    [[ -n $built_pkg ]] || { echo "UltraPack produced no .pkg" >&2; exit 1; }
    cp "$built_pkg" "$pkg_out"
    printf '==> [pkg] Validating installable PS5 fPKG\n'
    "$ultrapack/PS5 UltraPack" --backend-internal --fpkg-validate "$pkg_out"
fi

printf 'Build complete.\nApp folder: %s\n' "$app"
printf 'Folder ZIP: %s\n' "$dist/$title_id.zip"
[[ $format == folder ]] || printf 'Installable PKG: %s\n' "$dist/ISSDNative-PS5.pkg"
