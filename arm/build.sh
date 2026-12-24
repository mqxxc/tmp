#!/bin/sh
# 用法（在 Linux / WSL 中执行）：
#   CROSS_COMPILE=/opt/gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabihf/bin/arm-linux-gnueabihf- ./build.sh
# 或者工具链已在 PATH 中：
#   ./build.sh
set -eu
cd "$(dirname "$0")"
CROSS_COMPILE="${CROSS_COMPILE:-arm-linux-gnueabihf-}"
exec make CROSS_COMPILE="$CROSS_COMPILE" "$@"
