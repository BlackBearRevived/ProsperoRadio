#!/usr/bin/env bash
# ProsperoRadio - Render the interface on the host (Mesa surfaceless EGL) to PNG.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# usage: tools/host-preview.sh [output dir]
#
# Builds the interface (src/app and the staged kit) for the PC against the
# stand-in service in host/fake_service.cpp and plays the tour in
# host/preview_main.cpp. RADIO_REEL=1 also writes an animated WebP of the
# whole tour. The pictures are turned into PNG with Python's Pillow.

set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source "$root/tools/ninja-build.sh"
cxx=$(command -v "${HOST_CXX:-clang++}")
cc=$(command -v "${HOST_CC:-clang}")
build="$root/build/host-preview"

python3 "$root/tools/deps.py" fetch harfbuzz >/dev/null
bash "$root/tools/prepare-ui-kit.sh" >/dev/null
kit="$root/.deps/ui-kit/stage"

ninja_begin "$build/build.ninja"
sources=("$root"/host/*.cpp "$root"/src/app/*.cpp "$root/src/radio_text.cpp"
    "$root/src/radio_history.cpp"
    "$root/src/radio_sun.cpp"
    "$root/src/radio_alarm.cpp")
while IFS= read -r -d '' source; do
    sources+=("$source")
done < <(find "$kit/src" -type f \( -name '*.cpp' -o -name '*.c' \) \
    ! -path "$kit/src/platform/*" ! -path "$kit/src/runtime/*" -print0 | sort -z)
includes=(-I"$root/src" -I"$root/include" -I"$root/host" -I"$kit/src" -I"$kit/src/third_party"
    -I"$root/.deps/native/harfbuzz/src" -I"$root/vendor/stb")

objects=()
for source in "${sources[@]}"; do
    relative=${source#"$root/"}
    object="$build/obj/${relative//\//_}.o"
    if [[ $source == *.c ]]; then
        ninja_inputs=("$source" "$cc")
        ninja_edge CC "$object" "${compiler_cache[@]}" "$cc" -std=c11 -O2 -w "${includes[@]}" \
            -MD -MF "$object.d" -c "$source" -o "$object"
    else
        ninja_inputs=("$source" "$cxx")
        ninja_edge CXX "$object" "${compiler_cache[@]}" "$cxx" -std=c++20 -O2 -Wall -Wextra \
            -DGL_GLEXT_PROTOTYPES=1 "${includes[@]}" -MD -MF "$object.d" -c "$source" -o "$object"
    fi
    objects+=("$object")
done
ninja_inputs=("${objects[@]}")
ninja_edge LINK "$build/radio_preview" "$cxx" "${objects[@]}" -lEGL -lGL -lm -o "$build/radio_preview"
if ! ninja_run >"$build/build.log" 2>&1; then
    grep -E 'error|FAILED|undefined' -A4 "$build/build.log" | head -80 >&2
    exit 1
fi
grep -E 'warning' -A4 "$build/build.log" | head -40 >&2 || true

output=${1:-"$root/build/preview"}
rm -rf -- "$output"
mkdir -p "$output"
python3 "$root/tools/app-icon.py" "$root/sce_sys/icon0.png" "$build/app-icon.rgba"
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe \
    "$build/radio_preview" "$kit/assets/fonts" "$output" "$build/app-icon.rgba"
python3 - "$output" <<'PY'
import pathlib, sys
from PIL import Image
out = pathlib.Path(sys.argv[1])
for f in sorted(out.glob("*.ppm")):
    if f.name.startswith("reel-"):
        continue
    Image.open(f).save(f.with_suffix(".png"), optimize=True)
    f.unlink()
frames = sorted(out.glob("reel-*.ppm"))
if frames:
    images = [Image.open(f).resize((960, 540), Image.LANCZOS) for f in frames]
    images[0].save(out / "tour.webp", save_all=True, append_images=images[1:], duration=33,
                   loop=0, quality=72, method=4)
    for f in frames:
        f.unlink()
    print(f"wrote {out / 'tour.webp'}: {len(images)} frames")
PY
