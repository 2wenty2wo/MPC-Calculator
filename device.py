#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Run MPC Calculator on an MPC Sample using sample-base's device commands."""
import importlib.util
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent


def base_device(root=ROOT):
    path = root / "base/device.py"
    if not path.is_file():
        raise SystemExit("Run git submodule update --init first")
    spec = importlib.util.spec_from_file_location("sample_base_device", path)
    base = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = base
    spec.loader.exec_module(base)
    base.BINARY = root / "build/mpc-calculator"
    return base


if __name__ == "__main__":
    base_device().cli(default_app="calculator")
