#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Property checks for the ledger (verify/ledger.tsv). Builds in the arm64 builder, then:
#   verify/check.sh standard        every existing test, and every screen pixel-equal to tests/golden
#   verify/check.sh <test-name>     one named case of build/calculator-test
set -eu
cd "$(dirname "$0")/.."
name=${1:?usage: verify/check.sh standard|<test-name>}
if [ "$name" != standard ]; then
    exec ./tools/builder.sh sh -ec 'make -s build/calculator-test >/dev/null && ./build/calculator-test "$1"' sh "$name"
fi
rm -rf build/verify-screens
./tools/builder.sh sh -ec '
    make -s all build/calculator-test >/dev/null
    ./build/calculator-test >/dev/null 2>&1 || { echo "FAIL calculator-test"; exit 1; }
    mkdir -p build/verify-screens
    ./build/calculator-test --golden-edge build/verify-screens
    build/mpc-calculator --preview-calc build/verify-screens/preview-calc.png'
status=0
for golden in tests/golden/*.png; do
    if ! cmp -s "$golden" "build/verify-screens/$(basename "$golden")"; then
        echo "FAIL screen $(basename "$golden")"
        status=1
    fi
done
[ "$status" = 0 ] && echo "PASS standard: all tests, $(ls tests/golden/*.png | wc -l) screens pixel-equal"
exit "$status"
