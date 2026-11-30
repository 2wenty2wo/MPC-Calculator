#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Run inside a fresh calculator build tree with gcovr and Pillow installed.
set -eu
export CALCULATOR_CHECK_FLAGS="-O0 -g --coverage"
make -j"${CALCULATOR_BUILD_JOBS:-2}" all build/calculator-test build/calculator-stress build/calculator-cli
find build/obj -name '*.gcda' -delete
build/calculator-test
timeout 60s python3 tests/differential.py --cases "${CALCULATOR_ORACLE_CASES:-2400}"
timeout 60s python3 tests/check_vectors.py
timeout 60s build/calculator-stress fuzz
timeout 20s build/calculator-stress threads
build/mpc-calculator --self-test build/coverage-test.wav
build/mpc-calculator --preview-calc build/preview-calc.png
build/calculator-test --golden-edge build
python3 tests/compare_previews.py
gcovr --filter '^src/calculator/' --print-summary --xml build/coverage-raw.xml build/obj
gcovr --filter '^src/calculator/' --exclude-throw-branches --exclude-unreachable-branches \
    --print-summary --xml build/coverage-decisions.xml build/obj
python3 tests/check_coverage.py build/coverage-decisions.xml
