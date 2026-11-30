# SPDX-License-Identifier: AGPL-3.0-only
"""Exercise targeted mutations in an isolated copy of the calculator sources."""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
# name, owned file, unique source fragment, mutant, named regression
MUTATIONS = [
    ("undo-stack", "calculator.cpp", "auto& from = key == K::Undo", "auto& from = key == K::Redo", "history_limits"),
    ("undo-depth", "calculator.h", "undo_capacity = 32", "undo_capacity = 31", "undo_window"),
    ("replay-limit", "calculator.cpp", "edits.size() == command_limit", "edits.size() > command_limit", "history_limits"),
    ("tape-capacity", "calculator.h", "tape_capacity = 20", "tape_capacity = 21", "history_limits"),
    ("tape-record", "calculator.cpp", "if (history_before != engine->display.history_added)",
     "if (history_before == engine->display.history_added)", "undo_memory_tape"),
    ("tape-first-entry", "calculator.cpp", "tape_index_ = count - 1;", "tape_index_ = 0;", "history_limits"),
    ("tape-ignore-zero", "calculator.cpp", "if (!count || !delta) return;", "if (!count) return;", "history_limits"),
    ("tape-recall", "calculator.cpp", "viewing_tape_ && key == K::Equals;", "viewing_tape_ && key == K::Dot;", "recall_scientific"),
    ("undo-reset", "calculator.cpp", "replayable = true;\n    }", "replayable = false;\n    }", "undo_window"),
    ("error-clearing", "calculator.cpp", "if (engine->display.is_error) {", "if (!engine->display.is_error) {", "error_keys_start_fresh"),
    ("error-recovery-key", "calculator.cpp", "edit.key != Key::Dot && edit.key != Key::DoubleZero",
     "edit.key == Key::Dot && edit.key != Key::DoubleZero", "error_keys_start_fresh"),
    ("rounding-tie", "calculator.cpp", "fraction[places] >= '5'", "fraction[places] > '5'", "fixed_decimals"),
    ("rounding-carry", "calculator.cpp", "if (carry) ++digits[carry - 1];", "if (carry) --digits[carry - 1];", "fixed_decimals"),
    ("keep-negative-zero", "calculator.cpp", "digits.find_first_not_of('0') != std::string::npos", "true", "fixed_decimals"),
    ("digits-shift-sub", "calculator_controls.h", "case K::Sub: return K::Sign;", "case K::Sub: return K::Percent;", "all_pad_input"),
    ("digits-shift-zero", "calculator_controls.h", "case K::D0: return K::DoubleZero;", "case K::D0: return K::D0;", "all_pad_input"),
    ("pad-layout-row", "calculator_controls.h", "K::D5,K::D6,K::D7,K::D8", "K::D8,K::D7,K::D6,K::D5", "all_pad_input"),
    ("pad-layout-switch", "calculator_controls.h", "layout == PadLayout::Calculator", "layout != PadLayout::Calculator", "all_pad_input"),
    ("shift-delete", "calculator_app.cpp", "shifted ? K::AllClear : K::Backspace", "shifted ? K::Backspace : K::AllClear", "all_button_wheel_input"),
    ("wheel-history", "calculator_app.cpp", "else calc.scroll_tape(input.delta);", "else calc.scroll_tape(-input.delta);", "all_button_wheel_input"),
    ("knob-bucket", "calculator_app.cpp", "int(input.value) * 8 / 128 - 1", "int(input.value) * 8 / 120 - 1", "all_button_wheel_input"),
    ("settings-row", "calculator_app.cpp", "settings_row + delta, 0, 2", "settings_row + delta, 0, 1", "settings_persistence"),
    ("memory-minus", "calculator_app.cpp", "case SurfaceButton::TopMiddle: return K::MemMinus;", "case SurfaceButton::TopMiddle: return K::MemPlus;", "all_button_wheel_input"),
    ("power-confirm", "calculator_app.cpp", "row == 0 ? CalculatorExit::Exit : CalculatorExit::TurnOff", "row == 0 ? CalculatorExit::TurnOff : CalculatorExit::Exit", "all_button_wheel_input"),
    ("settings-marker", "calculator_settings.cpp", 'folder.filename() != "mpc-calculator"', 'folder.filename() != "other"', "settings_card_marker"),
    ("settings-format-version", "calculator_settings.cpp", 'line.compare(0, 4, "v1: ") != 0', 'line.compare(0, 4, "v1: ") == 0', "settings_persistence"),
    ("settings-brightness", "calculator_settings.cpp", "line[8] > '2'", "line[8] >= '2'", "settings_persistence"),
    ("settings-write-retry", "calculator_settings.cpp", "count < 0 && errno == EINTR", "count < 0 && errno == EIO", "settings_write_failures"),
    ("settings-fsync", "calculator_settings.cpp", " && fsync(fd) == 0", "", "settings_write_failures"),
    ("settings-cleanup", "calculator_settings.cpp", "    unlink(temporary.c_str());", "    // leave failed temporary file", "settings_write_failures"),
]


def run(root, command, timeout):
    return subprocess.run(command, cwd=root, text=True, capture_output=True, timeout=timeout)


def build(root, jobs):
    result = run(root, ["make", f"-j{jobs}", "CALCULATOR_CHECK_FLAGS=-O0", "build/calculator-test"], 180)
    if result.returncode:
        raise RuntimeError(f"Build error is not a killed mutant.\n{result.stderr[-2000:]}")


def prepare(root):
    shutil.copy2(ROOT / "Makefile", root)
    for folder in ("src", "tests", "assets"):
        shutil.copytree(ROOT / folder, root / folder)
    (root / "tools").mkdir()
    shutil.copy2(ROOT / "tools/make_art.py", root / "tools")
    (root / "base").symlink_to(ROOT / "base", target_is_directory=True)
    (root / "build/obj").mkdir(parents=True)
    (root / "build/deps").symlink_to(ROOT / "build/deps", target_is_directory=True)
    objects = ROOT / "build/obj"
    for folder in ("base", "calcmanager"):
        shutil.copytree(objects / folder, root / "build/obj" / folder)
    for path in objects.glob("juce_*"):
        shutil.copy2(path, root / "build/obj")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--only", nargs="+", choices=[case[0] for case in MUTATIONS])
    args = parser.parse_args()
    cases = [case for case in MUTATIONS if not args.only or case[0] in args.only]
    survivors = []
    with tempfile.TemporaryDirectory(prefix="mutations-", dir=ROOT / "build") as directory:
        root = Path(directory)
        prepare(root)
        build(root, args.jobs)
        for test in sorted({case[-1] for case in cases}):
            result = run(root, ["build/calculator-test", test], 30)
            if result.returncode:
                raise RuntimeError(f"Unmodified baseline failed {test}:\n{result.stderr}")
        for name, source, before, after, test in cases:
            path = root / "src/calculator" / source
            clean = path.read_text(encoding="utf-8")
            if clean.count(before) != 1:
                raise RuntimeError(f"Mutation {name} must match exactly once")
            path.write_text(clean.replace(before, after), encoding="utf-8")
            try:
                build(root, args.jobs)
                result = run(root, ["build/calculator-test", test], 30)
                if result.returncode:
                    print(f"KILLED {name} [{test}]", flush=True)
                else:
                    survivors.append(name)
                    print(f"SURVIVED {name} [{test}]", flush=True)
            finally:
                path.write_text(clean, encoding="utf-8")
    print(f"{len(cases) - len(survivors)}/{len(cases)} killed. Survivors: {', '.join(survivors) or 'none'}")
    return bool(survivors)


if __name__ == "__main__":
    raise SystemExit(main())
