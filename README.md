# MPC Calculator

[![CI](https://github.com/2wenty2wo/MPC-Calculator/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/2wenty2wo/MPC-Calculator/actions/workflows/ci.yml)

Standalone calculator for the Akai MPC Sample. The release supports stock
autorun, SampleBoot and MP Selector. See [release/README.txt](release/README.txt)
for card setup and firmware requirements.

## Controls

The startup splash shows for about 1.5 seconds. Press any pad or button to
dismiss it. The first press only dismisses the splash.

| Control | Calculator key |
| --- | --- |
| Pads 1–4 / 5–8 / 9–12 / 13–16 | `1 2 3 4` / `5 6 7 8` / `9 0 . =` / `+ − × ÷` |
| Erase / Shift+Erase | Delete / AC. After `=`, the first Erase clears the equation; a second Erase clears the result to 0 (like CE). Memory and history stay. |
| Note Repeat / Minus / Plus | Equals / Undo / Redo |
| Top left / middle / right | Save + / Save − / Recall. Shift changes the outside buttons to Settings and Forget. |
| Hold Shift | Shifted pads show the shifted function large and the normal key small (Sign/Root/Percent/00). |
| Turn wheel / K2 | Browse history (K2 maps absolute position to an entry) |
| K1 | Display decimals (Auto or 0–6) |
| Tap Power | Select Exit, Turn off, or Cancel. Confirm with Equals or the wheel push. |

Press Equals or push the wheel while viewing History to reuse an answer.
Settings lets you choose the MPC or Calculator pad layout, click sound
and pad brightness. Turn the wheel to select a setting. Change the selected
row with Minus, Plus, or the wheel push. K1 / K2 / K3 always set pad layout,
click sound, and pad brightness by absolute band. Card launches save these
settings in the calculator's folder. Any key clears an error. Digits, `00`,
and the decimal point start a fresh entry. Recall loads the saved number on
the same press. Undo can back out the operation that failed.

Standard mode evaluates as you enter operators, so
`2 + 3 × 4 = 20`. Undo steps through up to 32 actions within a calculation.
AC keeps memory and tape and starts a new undo window. If replay history
exceeds 128 actions, undo pauses until the next AC.

## Build

1. Run `git submodule update --init`.
2. Run `./build.sh` with Docker. It creates `build/mpc-calculator` and
   `build/preview-calc.png` plus Shift, History, Error, Settings, Power and splash previews.
3. Run `./release.sh v0.2.0` from a clean checkout to build the ZIP in `dist/`.

Preview PNGs are compared pixel for pixel against `tests/golden/`.
After an intentional visual change, run `./build.sh` and
`./tools/builder.sh build/calculator-test --golden-edge build`, then review the previews.
With Pillow installed, run `UPDATE_GOLDEN=1 python3 tests/compare_previews.py`
to replace the references. Without that variable, the command writes any
pixel differences to `build/golden-diffs/`.

The device helper uses sample-base's commands and defaults to Calculator.
Run `python3 device.py --help` for the command list.

MPC Calculator uses [sample-base](https://github.com/keremimo/sample-base),
JUCE and Microsoft Calculator's CalcManager. See [THIRD_PARTY.md](THIRD_PARTY.md)
for attribution and [LICENSE](LICENSE) for the AGPL-3.0 licence.

[MPC Calculator source](https://github.com/2wenty2wo/MPC-Calculator)
