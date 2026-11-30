# SPDX-License-Identifier: AGPL-3.0-only
"""Compare every arithmetic display transition against an exact Fraction model."""

import argparse
from dataclasses import dataclass
from decimal import Context, Decimal, ROUND_HALF_UP
from fractions import Fraction
from math import isqrt
from pathlib import Path
import random
import subprocess
import time


OPERATORS = "+-*/"
DISPLAY = Context(prec=16, rounding=ROUND_HALF_UP)
DIVZERO = "Cannot divide by 0"
DOMAIN = "Cannot find that root"


@dataclass
class Standard:
    shown: Fraction = Fraction(0)
    entry: str | None = None
    pending: tuple[Fraction, str] | None = None
    operand: bool = False
    repeat: tuple[str, Fraction] | None = None
    error: str = ""

    def clear(self):
        self.shown = Fraction(0)
        self.entry = self.pending = self.repeat = None
        self.operand = False
        self.error = ""

    def arithmetic(self, lhs, op, rhs):
        if op == "+":
            self.shown = lhs + rhs
        elif op == "-":
            self.shown = lhs - rhs
        elif op == "*":
            self.shown = lhs * rhs
        elif rhs:
            self.shown = lhs / rhs
        else:
            self.error = DIVZERO

    def edit(self, key):
        if self.entry is None:
            self.entry = "0"
        if key == ".":
            if "." not in self.entry:
                self.entry += "."
        elif key == "del":
            self.entry = self.entry[:-1].rstrip("-") or "0"
        elif sum(char.isdigit() for char in self.entry) < 16:
            self.entry = self.entry + key if self.entry not in ("0", "-0") else self.entry[:-1] + key
        self.shown = Fraction(self.entry)
        self.operand = True

    def press(self, key):
        if self.error or key == "ac":
            self.clear()
            if key not in "0123456789.":
                return
        if key == "." or key.isdigit() or (key == "del" and self.entry is not None):
            self.edit(key)
        elif key in OPERATORS:
            if self.pending and self.operand:
                self.arithmetic(*self.pending, self.shown)
            self.pending = (self.shown, key)
            self.entry = None
            self.operand = False
        elif key == "=":
            if self.pending:
                lhs, op = self.pending
                rhs = self.shown
                self.arithmetic(lhs, op, rhs)
                self.repeat = (op, rhs)
                self.pending = None
            elif self.repeat:
                self.arithmetic(self.shown, *self.repeat)
            self.entry = None
        elif key == "neg":
            self.shown = -self.shown
            if self.entry is not None:
                self.entry = self.entry[1:] if self.entry.startswith("-") else "-" + self.entry
            self.operand = True
        elif key == "%":
            lhs, op = self.pending or (Fraction(0), "+")
            self.shown *= (lhs if op in "+-" else 1) / Fraction(100)
            self.entry = None
            self.operand = True
        elif key == "sqrt":
            if self.shown < 0:
                self.error = DOMAIN
            else:
                numerator = isqrt(self.shown.numerator)
                denominator = isqrt(self.shown.denominator)
                result = Fraction(numerator, denominator)
                if result * result != self.shown:
                    raise ValueError("The exact oracle only handles rational square roots")
                self.shown = result
            self.entry = None
            self.operand = True

    def displayed(self):
        # Standard displays 16 significant digits. In the ordinary fractional
        # range (down to 0.001) leading zeros share the 16 decimal places.
        value = Context(prec=64).divide(self.shown.numerator, self.shown.denominator)
        if value and -3 <= value.adjusted() < 0:
            return Fraction(value.quantize(Decimal("1e-16"), rounding=ROUND_HALF_UP))
        return Fraction(DISPLAY.create_decimal(value))


def number(rng, value):
    digits = list(str(value))
    if rng.randrange(4) == 0:
        digits[1:1] = [str(rng.randrange(10)), "del"]
    return digits


def random_sequence(rng):
    keys = number(rng, rng.randrange(1, 1000))
    if rng.randrange(4) == 0:
        keys += [".", str(rng.randrange(10))]
    if rng.randrange(4) == 0:
        keys.append("neg")
    for _ in range(rng.randrange(1, 5)):
        op = rng.choice(OPERATORS)
        keys.append(op)
        style = rng.randrange(5)
        if style == 0:
            keys += number(rng, rng.randrange(1, 20) ** 2) + ["sqrt"]
        else:
            keys += number(rng, rng.randrange(1, 100))
            if style == 1:
                keys.append("%")
            elif style == 2:
                keys += [".", str(rng.randrange(10))]
            elif style == 3:
                keys.append("neg")
    keys += ["="] * rng.randrange(1, 4)
    if rng.randrange(5) == 0:
        keys += ["ac", str(rng.randrange(10)), "/", "0", "=", "7"]
    return keys


def observed(cli, cases, deadline):
    remaining = deadline - time.monotonic()
    if remaining <= 0:
        raise TimeoutError("Differential test deadline expired")
    process = subprocess.run(
        [str(cli)], input="".join(" ".join(case) + "\n" for case in cases),
        text=True, encoding="utf-8", capture_output=True, timeout=remaining, check=True,
    )
    chunks = process.stdout.removesuffix("\n\n").split("\n\n")
    if len(chunks) != len(cases):
        raise AssertionError(f"Expected {len(cases)} CLI responses, got {len(chunks)}")
    return [chunk.splitlines() for chunk in chunks]


def mismatch(keys, rows):
    if len(keys) != len(rows):
        raise AssertionError(f"Expected {len(keys)} transitions, got {len(rows)}")
    model = Standard()
    for index, (key, row) in enumerate(zip(keys, rows), 1):
        display, expression, error = row.split("\t")
        model.press(key)
        if model.error:
            correct = error == model.error and display == "ERROR"
        else:
            try:
                parsed = Fraction(display.replace(",", "").replace("−", "-"))
            except (ValueError, ZeroDivisionError):
                parsed = None
            correct = not error and parsed == model.displayed()
        if not correct:
            expect = model.error or str(model.displayed())
            return index, f"expected {expect}, got {display!r}, expression {expression!r}, error {error!r}"
    return None


def shrink(cli, keys, reason, deadline):
    # Trim chunks, then individual keys. Ignore reductions outside the rational-root domain.
    size = max(1, len(keys) // 2)
    budget = 64
    while size and budget and deadline - time.monotonic() > 1:
        smaller = False
        for start in range(0, len(keys) - size + 1):
            candidate = keys[:start] + keys[start + size:]
            if not candidate or not budget or deadline - time.monotonic() <= 1:
                break
            budget -= 1
            try:
                result = mismatch(candidate, observed(cli, [candidate], deadline)[0])
            except ValueError:
                continue
            except (subprocess.TimeoutExpired, TimeoutError):
                return keys, reason
            if result:
                keys = candidate[:result[0]]
                reason = result[1]
                smaller = True
                break
        size = min(size, len(keys) - 1) if smaller else size // 2
    return keys, reason


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path, default=Path("build/calculator-cli"))
    parser.add_argument("--seed", type=int, default=0x4D5043)
    parser.add_argument("--cases", type=int, default=2400)
    args = parser.parse_args()
    rng = random.Random(args.seed)
    fixed = [
        "1 / 3 = 2 * 3 =", "2 / 3 =", "2 + 3 * 4 = =", "2 + = =",
        "2 0 0 + 1 0 % = =", "2 0 0 * 1 0 % = =", "2 0 0 / 1 0 % =",
        "5 neg sqrt 7", "9 sqrt = 9 neg sqrt ac", "9 . 2 del del del",
        "1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7", "5 / 0 = +",
    ]
    cases = [case.split() for case in fixed] + [random_sequence(rng) for _ in range(args.cases)]
    deadline = time.monotonic() + 55
    results = observed(args.cli, cases, deadline)
    failures = [(keys[:failure[0]], failure[1]) for keys, rows in zip(cases, results)
                if (failure := mismatch(keys, rows))]
    if failures:
        print(f"Differential seed {args.seed}: {len(failures)} failing sequences")
        for keys, reason in failures[:5]:
            print(" ".join(keys), reason)
        example, reason = shrink(args.cli, *failures[0], deadline)
        raise SystemExit(f"Reduced example: {' '.join(example)}: {reason}")
    print(f"{len(cases)} sequences, {sum(map(len, cases))} transitions, seed {args.seed}")


if __name__ == "__main__":
    main()
