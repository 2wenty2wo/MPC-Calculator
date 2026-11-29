# MPC Calculator

Standalone calculator for the Akai MPC Sample. The release supports stock
autorun, SampleBoot and MP Selector. See [release/README.txt](release/README.txt)
for card setup and firmware requirements.

## Controls

| Control | Calculator key |
| --- | --- |
| Pads 1–4 / 5–8 / 9–12 / 13–16 | `1 2 3 4` / `5 6 7 8` / `9 0 . =` / `+ − × ÷` |
| Erase / Shift+Erase | Delete / AC |
| Note Repeat / Minus / Plus | Equals / Undo / Redo |
| Top left / middle / right | M+ / M− / MR. Shift+top right clears memory. |
| Shift + pads 14 / 16 / 15 / 10 | ± / % / √ / 00 |
| Turn wheel / K1 | History tape / display decimals (FLOAT or 0–6) |

Press Equals while viewing the tape to recall a result. Push the wheel to
leave the calculator. Standard mode evaluates as you enter operators, so
`2 + 3 × 4 = 20`. Undo steps through up to 32 actions within a calculation.
AC keeps memory and tape and starts a new undo window. If replay history
exceeds 128 actions, undo pauses until the next AC.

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
