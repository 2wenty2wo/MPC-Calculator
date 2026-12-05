<div align="center">

<img src="assets/splash/splash4-3.png" width="640" alt="MPC Calculator: an MPC Sample with calculator digits on its pads">

### Counting receipts. Dropping beats.

One machine. Zero explaining yourself to IT.

[![Latest release](https://img.shields.io/github/v/release/2wenty2wo/MPC-Calculator?include_prereleases&label=latest&color=e6243c)](https://github.com/2wenty2wo/MPC-Calculator/releases)
[![CI](https://github.com/2wenty2wo/MPC-Calculator/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/2wenty2wo/MPC-Calculator/actions/workflows/ci.yml)
[![Coverage](https://codecov.io/gh/2wenty2wo/MPC-Calculator/graph/badge.svg)](https://codecov.io/gh/2wenty2wo/MPC-Calculator)
[![Licence](https://img.shields.io/badge/licence-AGPL--3.0-0a6cff)](LICENSE)
<br>
![Price](https://img.shields.io/badge/price-%240.00-ff8a00)
![Maths](https://img.shields.io/badge/maths-Microsoft--grade-0a6cff)
![Beats](https://img.shields.io/badge/beats-on%20lunch%20break-e6243c)
![As seen on TV](https://img.shields.io/badge/as%20seen%20on-TV-555)

**[⬇️ Download now](https://github.com/2wenty2wo/MPC-Calculator/releases)** &nbsp;·&nbsp; [Controls](#controls) &nbsp;·&nbsp; [Fine print](docs/BUILDING.md)

</div>

---

https://github.com/user-attachments/assets/a93407f9-a28c-4dbc-a0af-4f5560361fe8

## 📺 Has this ever happened to you?

> You're halfway through the quarterly numbers when inspiration strikes.<br>
> You reach for your MPC... but it's at home.<br>
> You reach for your calculator... and it has no pads.
>
> ***There has to be a better way.***

## ✨ Introducing MPC Calculator!

Your Akai MPC Sample, now with the one feature Akai forgot: **long division.**

- ✅ 16 pads. Ten of them are numbers!
- ✅ Note Repeat now repeats the most important note of all: **equals.**
- ✅ 32 levels of undo. More than your last beat had bars.
- ✅ Runs Microsoft Calculator's actual maths engine. Same as your work PC. Your boss will never know.
- ✅ Works with **SampleBoot**, **MP Selector** *and* stock autorun!

<table align="center">
  <tr>
    <td align="center"><img src="tests/golden/preview-calc.png" width="280" alt="Calculator showing 1,250 + 375.5 = 1,625.5"></td>
    <td align="center"><img src="tests/golden/preview-calc-shift.png" width="280" alt="Shift held: split pads show the normal and shifted keys"></td>
    <td align="center"><img src="tests/golden/preview-calc-settings.png" width="280" alt="Settings with one knob per setting"></td>
  </tr>
  <tr>
    <td align="center"><sub><b>Crunching</b></sub></td>
    <td align="center"><sub><b>Hold Shift</b>: the secret menu</sub></td>
    <td align="center"><sub><b>Settings</b>: one knob each</sub></td>
  </tr>
</table>

## 🎁 But wait, there's more!

Hold Shift for **square roots, percentages and double-zero** at NO EXTRA COST.

And if you press Pad Bank in the next ten minutes, we'll throw in a whole **scientific calculator**: sin, cos, tan and their inverses, logs, powers, brackets, π and Ans, with real order of operations. Bank B lights up. Your TI-83 gets the day off.

<p align="center"><img src="tests/golden/preview-calc-sci-shift.png" width="280" alt="Scientific mode with Shift held: every pad shows its digit and its scientific function"></p>

Press it again and it **draws**. Bank C is a graph: type `y =` with the pads, where the orange pad is now **x**. Two curves at once, a table of values, and push the wheel to jump to zeros, minimums, maximums and where the curves meet.

<p align="center"><img src="tests/golden/preview-calc-graph.png" width="280" alt="Graph mode plotting y = x×sin(x) with a traced point"></p>

Lunch break over? Tap Power, choose Exit, and it's an MPC again. **It's that easy.**

## ☎️ Order now!

Yours today for the low, low price of **$0.00**.

> [!TIP]
> **[Download the latest alpha →](https://github.com/2wenty2wo/MPC-Calculator/releases)**
> Card setup and firmware requirements are in the ZIP's `README.txt`.

> [!WARNING]
> Alpha software. Tested on real hardware by exactly one person. Sample size: 1.
>
> Only tested on Akai firmware **1.3.0.12**. Other firmware versions may work, or may not.

<p align="center"><sub>Operators are not standing by. MPC not included.<br>
Calculator also not included. Technically, it's the MPC.</sub></p>

---

<a id="controls"></a>

## 🎛️ Controls

<details>
<summary><b>The cheat sheet</b> (click to expand)</summary>
<br>

| Control | Does |
| --- | --- |
| Pads | Digits, `.`, `=` and `+ − × ÷`. Pick the MPC or Calculator layout in Settings. |
| Hold Shift | Sign, Root, Percent and `00` on the pads |
| Pad Bank | Standard → Scientific → Graph → Standard. Bank A, B or C lights to show which. Switching keeps the number on screen. |
| Hold Shift (Scientific) | sin cos tan π / ln log x² x^y / ( ) √ 1/x / ± n! e^x 2nd, top row to bottom. **2nd** puts the next Shift press on the 2nd layer, as on a TI-83: sin⁻¹ cos⁻¹ tan⁻¹, 10^x, and **Ans** (the last `=` result) on ±. **K3** sets degrees (left) or radians (right). Not in Scientific yet: hyperbolic functions, `%`, `00`. The mode resets to Standard on restart. |
| Graph | The = pad types x. Hold Shift for the Scientific functions, with e and `\|x\|` in place of ± and n!; 2nd gives asin, acos, atan and 10^x. Top buttons: Trace · Curve y1/y2 · Table; Trace steps through Zero, Min, Max and y1=y2 (where the curves meet), then off; with Shift: Settings · Reset view · Clear y1 or y2. Erase deletes, Shift + Erase clears. Wheel moves the trace (or scrolls the table); push it to jump to the next zero, minimum, maximum or crossing. K1 zooms, K2 and K3 move the view; the table follows K1 only. Trig uses radians. Zeros that only touch the axis (like x² at 0) show up as a Min or Max instead. The formulas reset on restart. |
| Erase / Shift+Erase | Delete / AC. After `=`, Erase twice to clear the result. |
| Note Repeat / Minus / Plus | Equals / Undo / Redo |
| Top left / middle / right | Save + / Save − / Recall. With Shift: Settings / Save − / Forget. |
| Wheel or K2 | Scroll history. Push the wheel to reuse an answer. |
| K1 | Decimal places (Auto or 0–6) |
| Main volume | Click volume |
| Settings: K1 / K2 / K3 | Pad layout / Click sound / Pad brightness |
| Tap Power | Exit, Turn off or Cancel |

</details>

The fine print and build instructions live in [docs/BUILDING.md](docs/BUILDING.md).

<sub>MPC Calculator uses [sample-base](https://github.com/keremimo/sample-base),
JUCE, Microsoft Calculator's CalcManager and tinyexpr. See [THIRD_PARTY.md](THIRD_PARTY.md)
for attribution and [LICENSE](LICENSE) for the AGPL-3.0 licence.
Not affiliated with Akai Professional or Microsoft.</sub>
