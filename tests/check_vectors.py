# SPDX-License-Identifier: AGPL-3.0-only
"""Check independent black-box vectors against the calculator CLI."""

import argparse
import csv
from pathlib import Path
import time

from differential import observed


COLUMNS = ["id", "keys", "expected_display", "expected_expression", "note"]
KEY_ALIASES = {"ms+": "m+", "ms-": "m-"}
ERROR_MESSAGES = {
    "ERR:div0": "Cannot divide by 0",
    "ERR:undefined": "Cannot divide by 0",
    "ERR:invalid": "Cannot find that root",
    "ERR:overflow": "Number is too large",
}


def compare(case, transitions):
    actual_display, actual_expression, actual_error = transitions[-1].split("\t")
    display = case["expected_display"]
    expression = case["expected_expression"]
    if display in ERROR_MESSAGES:
        display_matches = actual_display == "ERROR" and actual_error == ERROR_MESSAGES[display]
    else:
        display_matches = actual_display == display and not actual_error
    expression_matches = expression == "-" or expression.split() == actual_expression.split()
    if not (display_matches and expression_matches):
        return (f"display {display!r}, expression {expression!r} expected, "
                f"got {actual_display!r}, {actual_expression!r}, error {actual_error!r}")
    return None


def check(cli, path, deadline):
    with path.open(encoding="utf-8", newline="") as source:
        reader = csv.DictReader(source, delimiter="\t")
        if reader.fieldnames != COLUMNS:
            raise ValueError(f"{path}: expected header {COLUMNS}")
        cases = list(reader)
    if not cases:
        raise ValueError(f"{path}: no vectors")
    seen = set()
    sequences = []
    for line, case in enumerate(cases, 2):
        if None in case or any(value is None for value in case.values()):
            raise ValueError(f"{path}:{line}: expected five columns")
        name, keys = case["id"], case["keys"].split()
        if not name or name in seen or not keys:
            raise ValueError(f"{path}:{line}: expected a unique id and at least one key")
        display = case["expected_display"]
        if not display or (display.startswith("ERR:") and display not in ERROR_MESSAGES):
            raise ValueError(f"{path}:{line}: unknown expected display {display!r}")
        seen.add(name)
        sequences.append([KEY_ALIASES.get(key, key) for key in keys])
    failures = 0
    for case, keys, transitions in zip(cases, sequences, observed(cli, sequences, deadline)):
        if len(transitions) != len(keys):
            raise ValueError(f"{path} {case['id']}: expected {len(keys)} CLI transitions")
        if reason := compare(case, transitions):
            failures += 1
            print(f"{path.name} {case['id']} ({case['keys']}): {reason}")
    print(f"{path.name}: {len(cases) - failures}/{len(cases)} passed")
    return failures


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path, default=Path("build/calculator-cli"))
    parser.add_argument("--directory", type=Path, default=Path(__file__).with_name("vectors"))
    args = parser.parse_args()
    paths = sorted(args.directory.glob("*.tsv"))
    if not paths:
        parser.error(f"no TSV vectors in {args.directory}")
    deadline = time.monotonic() + 55
    return bool(sum(check(args.cli, path, deadline) for path in paths))


if __name__ == "__main__":
    raise SystemExit(main())
