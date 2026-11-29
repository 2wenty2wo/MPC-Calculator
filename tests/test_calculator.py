# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
import os
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CalculatorTests(unittest.TestCase):
    def test_number_semantics_and_keys(self):
        env = os.environ.copy()
        if "CXX" not in env:
            env["CXX"] = "c++"
        subprocess.run(
            ["make", "calculator-test"],
            cwd=ROOT, check=True, env=env,
        )
