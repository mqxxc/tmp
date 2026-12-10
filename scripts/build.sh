#!/usr/bin/env bash
# Build gzcam-app for ARM Linux.
#
#   ./scripts/build.sh [build-dir] [toolchain-file]
#
# Examples:
#   ./scripts/build.sh
#   ./scripts/build.sh build-armhf cmake/arm-linux-gnueabihf.cmake

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:-build-aarch64}"
TOOLCHAIN="${2:-cmake/aarch64-linux-gnu.cmake}"

cmake -S "${ROOT}" -B "${ROOT}/${BUILD_DIR}" \
    -DCMAKE_TOOLCHAIN_FILE="${ROOT}/${TOOLCHAIN}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DGZAPP_BUILD_TESTS=OFF

cmake --build "${ROOT}/${BUILD_DIR}" -j"$(nproc)"

echo "built: ${ROOT}/${BUILD_DIR}/gzcam-app"
