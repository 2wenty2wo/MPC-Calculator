# MPC Calculator

[![CI](https://github.com/2wenty2wo/MPC-Calculator/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/2wenty2wo/MPC-Calculator/actions/workflows/ci.yml)

<p align="center"><img src="docs/casio-mpc-sample-meme.webp" width="600" alt="Corporate needs you to find the difference between a Casio calculator and an MPC Sample running MPC Calculator. They're the same picture."></p>

**Spreadsheets from 9 to 5. Sample chops from 12 to 1.**
One machine. Zero explaining yourself to IT.

## Has this ever happened to you?

You're halfway through the quarterly numbers when inspiration strikes.
You reach for your MPC... but it's at home.
You reach for your calculator... and it has no pads.

**There has to be a better way.**

## Introducing MPC Calculator!

Your Akai MPC Sample, now with the one feature Akai forgot: **long division.**

- ✅ 16 pads. Ten of them are numbers!
- ✅ Note Repeat now repeats the most important note of all: **equals.**
- ✅ 32 levels of undo. More than your last beat had bars.
- ✅ Runs Microsoft Calculator's actual maths engine. Same as your work PC. Your boss will never know.
- ✅ Works with **SampleBoot**, **MP Selector** *and* stock autorun!

<p align="center">
  <img src="tests/golden/preview-calc-splash.png" width="320" alt="MPC Calculator splash screen">
  <img src="tests/golden/preview-calc.png" width="320" alt="MPC Calculator showing 1,250 + 375.5 = 1,625.5">
</p>

## But wait, there's more!

Hold Shift for **square roots, percentages and double-zero** at NO EXTRA COST.

Lunch break over? Tap Power, choose Exit, and it's an MPC again. **It's that easy.**

## Order now!

Yours today for the low, low price of **$0.00**.
**[Download the 0.1.0 Alpha →](https://github.com/2wenty2wo/MPC-Calculator/releases)**

Card setup and firmware requirements are in the ZIP's `README.txt`.

<sub>Operators are not standing by. MPC not included.
Calculator also not included. Technically, it's the MPC.</sub>

## Controls

| Control | Does |
| --- | --- |
| Pads | Digits, `.`, `=` and `+ − × ÷`. Pick the MPC or Calculator layout in Settings. |
| Hold Shift | Sign, Root, Percent and `00` on the pads |
| Erase / Shift+Erase | Delete / AC. After `=`, Erase twice to clear the result. |
| Note Repeat / Minus / Plus | Equals / Undo / Redo |
| Top left / middle / right | Save + / Save − / Recall. With Shift: Settings / Save − / Forget. |
| Wheel or K2 | Scroll history. Push the wheel to reuse an answer. |
| K1 | Decimal places (Auto or 0–6) |
| Settings: K1 / K2 / K3 | Pad layout / Click sound / Pad brightness |
| Tap Power | Exit, Turn off or Cancel |

The fine print and build instructions live in [docs/BUILDING.md](docs/BUILDING.md).

MPC Calculator uses [sample-base](https://github.com/keremimo/sample-base),
JUCE and Microsoft Calculator's CalcManager. See [THIRD_PARTY.md](THIRD_PARTY.md)
for attribution and [LICENSE](LICENSE) for the AGPL-3.0 licence.
