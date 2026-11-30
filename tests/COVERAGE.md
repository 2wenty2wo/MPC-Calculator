# Calculator coverage

Run `sh tests/coverage.sh` in a disposable Linux build tree with the pinned
dependencies, gcovr, and Pillow. The script writes raw and decision coverage
to `build/coverage-raw.xml` and `build/coverage-decisions.xml`. The thresholds
apply to app-owned code under `src/calculator/`. Decision coverage excludes
compiler-generated exception and unreachable edges using gcovr's
`--exclude-throw-branches` and `--exclude-unreachable-branches`. The raw report
keeps those edges visible. Neither report leaves the CI runner.

The seeded Fraction oracle compares every value and error transition after
Standard display rounding. Fractional results down to 0.001 share 16 decimal
places with leading zeros. Scientific results round to 16 significant digits.
The oracle covers exact rational square roots and the negative-root error.

Run `./tools/builder.sh python3 tests/mutate.py` after `./build.sh` for the
local mutation suite. Each mutant runs its named regression in an isolated
copy. A compilation failure invalidates the run. The current suite kills
all 30 mutants, including the initially surviving history selection change.

## Measured coverage

The baseline is `a4e1f25`. Both runs use the arm64 Debian builder and count
only code under `src/calculator/`. Each cell shows baseline to current.

| File | Lines | Raw branches | Decision branches |
| --- | ---: | ---: | ---: |
| `calculator.cpp` | 98.6% to 98.6% | 69.1% to 70.0% | 91.8% to 93.2% |
| `calculator.h` | 100.0% to 100.0% | 100.0% to 100.0% | 100.0% to 100.0% |
| `calculator_app.cpp` | 93.5% to 95.7% | 70.6% to 76.7% | 82.5% to 91.1% |
| `calculator_app.h` | 100.0% to 100.0% | — | — |
| `calculator_controls.h` | 100.0% to 100.0% | 88.9% to 88.9% | 88.9% to 88.9% |
| `calculator_page.cpp` | 99.5% to 99.5% | 66.4% to 66.7% | 93.0% to 93.3% |
| `calculator_power.cpp` | 100.0% to 100.0% | 59.8% to 59.8% | 79.1% to 79.1% |
| `calculator_preview.cpp` | 97.6% to 97.6% | 43.8% to 43.8% | 94.3% to 94.3% |
| `calculator_settings.cpp` | 74.4% to 100.0% | 44.2% to 69.9% | 51.9% to 92.4% |
| `offline.cpp` | 100.0% to 100.0% | 55.1% to 55.1% | 95.6% to 95.6% |
| **Total** | **96.4% to 98.3%** | **63.5% to 67.4%** | **84.8% to 92.0%** |

## Branch reachability

- `calculator.cpp` emits UTF-8 for any Unicode scalar. The pinned English
  CalcManager resources contain no supplementary-plane or isolated surrogate values.
- `calculator.cpp` retains its unknown-command fallback for future keys. All
  current keys take a known branch or are intercepted before command mapping.
- `calculator_controls.h` returns an empty pad label for a non-pad command.
  Both shipped pad tables and their Shift mappings contain only pad commands.
- `calculator_settings.cpp` retains the missing procfs executable-link guard.
  Supported launcher environments mount procfs before this process starts.
- `calculator_page.cpp` retains its system font fallback. The pinned dependency
  build embeds JetBrains Mono, so CI always supplies the embedded face.

Kernel syscall failures, hardware polling, and a failed offline audio write
remain possible in production. They count as uncovered unless exercised.
