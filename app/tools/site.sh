#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The site (the gh-pages branch): app/tools/site.sh VERSION OUT_DIR, after ./build.sh --release VERSION and ./build.sh --web
set -eu
cd "$(dirname "$0")/../.."
V="$1"; O="$2"
[ -e "$O" ] && { echo "$O exists"; exit 1; }
"${PYTHON:-python3}" base/tools/make_site.py app "app/build/scan-8-$V.fwsc" "$V" "$O"
touch "$O/.nojekyll"
"${PYTHON:-python3}" app/tools/site_texts.py "$O"
