#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare the app's dependencies through the pinned sample-base."""
import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

if __name__ == "__main__":
    path = ROOT / "base/tools/dependencies.py"
    if not path.is_file():
        raise SystemExit("Run git submodule update --init first")
    spec = importlib.util.spec_from_file_location("sample_base_dependencies", path)
    base = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(base)
    base.prepare(ROOT)
