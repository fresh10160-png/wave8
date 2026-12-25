#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# SCAN-8's tests: the engine measured against theory, the whole app in fm1-base's simulator, and the update path against
# the package (./build.sh first). Screenshots and logs in app/build/tests/.
#   tests/run_tests.sh
set -u
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
B=app/build
OUT=$B/tests
FAIL=0
mkdir -p "$OUT/behave" "$OUT/look"
run() {
    name="$1"; shift
    if "$@" > "$OUT/$name.log" 2>&1; then
        echo "  ok   $name"
    else
        echo "  FAIL $name (see $OUT/$name.log)"
        tail -15 "$OUT/$name.log" | sed 's/^/       /'
        FAIL=1
    fi
}
run engine sh -c "$CC -O2 -DPLAT_HOST -Ibase/include -Iapp/dsp -o $OUT/engine_test tests/engine_test.c app/dsp/engine.c -lm && $OUT/engine_test"
run pedal sh -c "$CC -O2 -DPLAT_HOST -Ibase/include -Iapp/dsp -o $OUT/pedal_test tests/pedal_test.c app/dsp/seq.c app/dsp/engine.c -lm && $OUT/pedal_test"
# the update loader's screen: felucca-bsp's own test of what it says and when, on SCAN-8's file
run update-screen sh -c "sed 's#../loader/ldr_screen.c#../../../app/loader/ldr_screen.c#' base/bsp/tests/ldr_screen_test.c > $OUT/ldr_screen_test.c && \
    $CC -Wall -Wno-unused-function -fsanitize=address,undefined -Ibase/bsp/loader -o $OUT/ldr_screen_test $OUT/ldr_screen_test.c && $OUT/ldr_screen_test"
if [ -f $B/scan-8.fwsc ]; then
    run ota-entry sh -c "$CC -w -o $OUT/ota_test base/tests/ota_test.c && $OUT/ota_test $B/scan-8.fwsc"
    run update-loader sh -c "head -c 100000 $B/scan-8.bin > $OUT/old_app.bin && \
        $PY base/tools/fm1pkg_make.py $OUT/old_app.bin $B/loader/ota.bin $OUT/old.fwsc >/dev/null && \
        $CC -w -o $OUT/ldr_test base/tests/ldr_test.c && $OUT/ldr_test $OUT/old.fwsc $B/scan-8.fwsc"
else
    echo "  skip update path (no $B/scan-8.fwsc: ./build.sh)"
fi
run host-build sh build.sh --host
run behave $B/host/scan-8_host tests/behave.txt "$OUT/behave"
run look $B/host/scan-8_host tests/look.txt "$OUT/look"
exit $FAIL
