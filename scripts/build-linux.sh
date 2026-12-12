#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$(dirname "${BASH_SOURCE[0]}")")"
[[ -d "$HOME/.local/bin" ]] && export PATH="$HOME/.local/bin:$PATH"
BUILD_TYPE="Release"; [[ "${1:-}" == "debug" ]] && BUILD_TYPE="Debug"
for t in cmake ninja meson; do command -v "$t" >/dev/null 2>&1 || { echo "ERROR: $t not found" >&2; exit 1; }; done
# nasm present -> dav1d with hand-written asm; missing -> disable asm
# (dav1d's LocalDav1d.cmake now honors AVIF_DAV1D_ENABLE_ASM via this flag).
ASM_FLAG="OFF"; command -v nasm >/dev/null 2>&1 || ASM_FLAG="ON"
BD="build/linux-${BUILD_TYPE,,}"
cmake -S . -B "$BD" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DGODOTCPP_PLATFORM=linux -DAVIF_GDEXTENSION_ARCH=x86_64 -DAVIF_DAV1D_DISABLE_ASM="$ASM_FLAG" -DGODOTCPP_API_VERSION=4.7
cmake --build "$BD" --parallel
[[ "$BUILD_TYPE" == "Release" ]] && strip --strip-debug bin/linux/*.so 2>/dev/null || true
# glibc 2.31 compat: repuntear las referencias UND versionadas que las
# libstdc++/dav1d precompiladas generan contra la glibc del host
# (pthread_*@GLIBC_2.34 → GLIBC_2.2.5, que existe en TODAS las glibc).
for so in bin/linux/*.so; do
    [[ -f "$so" ]] || continue
    python3 scripts/retag_glibc.py "$so" "$so.tmp" && mv "$so.tmp" "$so" \
        || { echo "WARN: retag failed for $so" >&2; rm -f "$so.tmp"; }
done
echo "==> Done:"; ls -lh bin/linux/ 2>/dev/null
