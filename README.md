# MPC Calculator

Standalone calculator for the Akai MPC Sample. The release supports stock
autorun, SampleBoot and MP Selector. See [release/README.txt](release/README.txt)
for card setup and firmware requirements.

## Build

1. Run `git submodule update --init`.
2. Run `./build.sh` with Docker. It creates `build/mpc-calculator` and
   `build/preview-calc.png`.
3. Run `./release.sh v0.1.0` from a clean checkout to build the ZIP in `dist/`.

The device helper uses sample-base's commands and defaults to Calculator.
Run `python3 device.py --help` for the command list.

MPC Calculator uses [sample-base](https://github.com/keremimo/sample-base),
JUCE and Microsoft Calculator's CalcManager. See [THIRD_PARTY.md](THIRD_PARTY.md)
for attribution and [LICENSE](LICENSE) for the AGPL-3.0 licence.

[MPC Calculator source](https://github.com/2wenty2wo/MPC-Calculator)
