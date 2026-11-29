#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
cd "$(dirname "$0")"
[ -f base/base.mk ] || git submodule update --init
docker build --platform linux/arm64 -t sample-base-builder base/tools
./tools/builder.sh sh -ec '
    python3 tools/dependencies.py
    make -j"$1" all build/calculator-test
    python3 -m unittest discover -s tests -v
    build/mpc-calculator --self-test build/test.wav
    build/mpc-calculator --preview-calc build/preview-calc.png
' sh "${CALCULATOR_BUILD_JOBS:-4}"
