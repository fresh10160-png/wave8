#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build SCAN-8 with fm1-base (base/, a git submodule).
#   ./build.sh [--release X.Y.Z] [--host | --web | --rfm1]
#   JIELI_TOOLCHAIN  JieLi Linux toolchain (default: ~/.jieli/toolchain)
#   AC79_SDK         JieLi AC79 SDK checkout (default: what base/tools/setup_toolchain.sh fetched)
#   PYTHON           a Python with Pillow (and libraqm, for the fonts)
set -e
cd "$(dirname "$0")"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
[ -f base/tools/build.py ] || { echo "build.sh: no fm1-base in base/ (git submodule update --init --recursive)"; exit 1; }
# the update loader with SCAN-8's own screen: base/bsp is a submodule, its file is replaced in this checkout only
for f in ldr_screen.c ldr_wave.h; do cmp -s "app/loader/$f" "base/bsp/loader/$f" || cp "app/loader/$f" "base/bsp/loader/$f"; done
exec "${PYTHON:-python3}" base/tools/build.py app "$@"
