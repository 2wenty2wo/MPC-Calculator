# Building MPC Calculator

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

See [release/README.txt](../release/README.txt) for card setup and firmware requirements.

## Calculator behaviour

The startup splash shows for about 1.5 seconds. The first press only dismisses it.

After `=`, the first Erase clears the equation; a second Erase clears the
result to 0 (like CE). Memory and history stay. K2 maps its absolute
position to a history entry. Press Equals or push the wheel while viewing
History to reuse an answer.

Settings: turn the wheel to select a row and change it with Minus, Plus or
the wheel push. K1 / K2 / K3 always set pad layout, click sound and pad
brightness by absolute band. Card launches save these settings in the
calculator's folder.

Any key clears an error. Digits, `00` and the decimal point start a fresh
entry. Recall loads the saved number on the same press. Undo can back out
the operation that failed.

Standard mode evaluates as you enter operators, so `2 + 3 × 4 = 20`.
Undo steps through up to 32 actions within a calculation. AC keeps memory
and tape and starts a new undo window. If replay history exceeds 128
actions, undo pauses until the next AC.
