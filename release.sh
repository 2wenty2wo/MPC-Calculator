#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
cd "$(dirname "$0")"
[ $# -ge 1 ] || { echo "usage: ./release.sh VERSION [--allow-dirty]" >&2; exit 2; }
./build.sh
./tools/builder.sh sh -ec '
    strip -o build/mpc-calculator.release build/mpc-calculator
    build/mpc-calculator.release --self-test build/release-test.wav
    python3 tools/make_release.py "$@"
' sh "$@"
