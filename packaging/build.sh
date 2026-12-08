#!/usr/bin/env bash
set -euo pipefail

# Build the packaged binary with the real CardputerZero LVGL path by default.
# Override with OTR_PACKAGE_LVGL=OFF if you explicitly want the host preview.
: "${OTR_PACKAGE_LVGL:=ON}"

cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DOTR_USE_LVGL="${OTR_PACKAGE_LVGL}" \
  -DOTR_USE_SDL=OFF
cmake --build build -j"$(nproc)"
