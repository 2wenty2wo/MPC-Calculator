# Windows Calculator STANDARD-mode vectors

Independent oracle for MPC Calculator. These cases describe **Microsoft
Windows Calculator in Standard mode** (immediate / chain execution:
`2 + 3 × 4 =` → **20**), plus a few app-specific rules noted below.

They were written **without** reading `src/calculator/` or the project’s
C++/Python calculator tests.

## File

`standard.tsv` — UTF-8, TAB-separated, header row then one case per line:

| Column | Meaning |
| --- | --- |
| `id` | Stable case id (`std_NNNN`) |
| `keys` | Space-separated key tokens (see below) |
| `expected_display` | Primary display after the sequence |
| `expected_expression` | Expression line, ignoring whitespace, or `-` to skip it |
| `note` | Category and rationale. Reviewed cases use `CORRECTED:` or `VERIFIED:`. |

## Key tokens

`0`–`9` `.` `+` `-` `*` `/` `=` `%` `neg` `sqrt` `00` `del` `ac`
`ms+` `ms-` `mr` `mc` `undo` `redo`

## Display conventions

- Digit grouping uses commas (`1,234`).
- Errors use classes, not Windows prose:
  - `ERR:div0` — divide by zero
  - `ERR:undefined` — e.g. `0 / 0`
  - `ERR:invalid` — e.g. `√` of negative
  - `ERR:overflow` — magnitude too large
- Both divide-by-zero classes display `Cannot divide by 0` on MPC. The harness
  checks the user-facing message for both. [Engine division errors][division]
- Leading `.` while typing is shown as `0.` when that is what Standard shows.

## App rules that differ from stock Windows

1. **After an error**, digits, `00`, and the decimal point start a new entry.
   Recall loads the saved value on the same press. Other keys clear the error,
   and Undo can restore the state before the failing operation.
2. **`undo`** steps back one key press within the current calculation and
   preserves memory. AC starts a new undo window.
3. **`redo`** re-applies a previously undone key within that window.

Memory tokens map to our soft keys: `ms+` / `ms-` / `mr` / `mc`
(Windows M+ / M− / MR / MC).

## Review against the pinned source

The original suite passed 875 of 922 cases. The pinned Microsoft engine
confirmed 38 corrected expectations. The remaining nine cases cover MPC
behavior. Seven expectations were corrected for MPC Undo, and MPC was changed
to load memory in the two cases that press Recall after an error. All six
previously uncertain cases are resolved in the TSV, including three that
already matched. Each changed row records how to derive its result.

- **[chain] and [entry]** use immediate execution and digit editing.
  [Standard mode setup][mode] · [Binary operators][commands] · [Delete][delete]
- **[equals]** duplicates the last number if no right operand was entered.
  Following a completed operation, Equals can repeat the saved operation with a
  newly entered left operand. [Equals handling][equals] · [Repeat state][repeat]
- **[percent]** displays the transformed operand before Equals. For (×) and
  (÷) the right operand is divided by 100. For addition, subtraction and bare
  Percent, this fraction is multiplied by the stored left operand.
  [Percent calculation][percent] · [Unary dispatch][unary]
- **[precision]** uses 16 digits in Standard mode and rounds the exact or
  higher-precision result for display. [Precision constant][precision] ·
  [Number formatting][formatting]
- **[memory] and [mpc]** cover the Windows Recall guard and MPC's Undo and error
  rules. [Windows memory controls][memory] · [MPC controls](../../README.md)

[mode]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CalculatorManager.cpp#L159-L173
[commands]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CEngine/scicomm.cpp#L229-L345
[delete]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CEngine/scicomm.cpp#L472-L487
[equals]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CEngine/scicomm.cpp#L488-L553
[repeat]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CEngine/scicomm.cpp#L884-L925
[percent]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CEngine/scifunc.cpp#L98-L111
[unary]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CEngine/scicomm.cpp#L349-L396
[precision]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/CalculatorManager.h#L18-L27
[formatting]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/Ratpack/conv.cpp#L1076-L1155
[memory]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/Calculator/Views/Calculator.xaml.cs#L864-L873
[division]: https://github.com/microsoft/calculator/blob/79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128/src/CalcManager/Ratpack/rat.cpp#L141-L159

## Running

From the Linux builder run `make build/calculator-cli` and then
`python3 tests/check_vectors.py`. The coverage job checks every `*.tsv` in
this directory with the same header and key tokens.

`python3 tests/vectors/_gen_standard.py` writes the same hand-specified data
and preserves the stable IDs. Keep corrections and their rationale in the
generator so regeneration preserves them.
