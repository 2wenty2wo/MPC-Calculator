# SPDX-License-Identifier: AGPL-3.0-only
import re
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
BASE = ROOT / "base/src"
LAYERS = {"surface", "dsp", "drivers", "runtime"}
INCLUDE = re.compile(r'^\s*#\s*include\s+(?:"([^"]+)"|<([^>]+)>)', re.MULTILINE)


class LayoutTests(unittest.TestCase):
    def test_main_and_calculator_are_the_only_app_sources(self):
        self.assertEqual({p.name for p in SRC.iterdir() if not p.name.startswith(".")}, {"main.cpp", "calculator"})

    def test_calculator_depends_only_on_itself_and_base_layers(self):
        for path in SRC.rglob("*"):
            if path.suffix not in {".h", ".cpp"}:
                continue
            for quoted, system in INCLUDE.findall(path.read_text(encoding="utf-8")):
                name = quoted or system
                with self.subTest(file=path.relative_to(ROOT), include=name):
                    layer = name.split("/")[0]
                    self.assertFalse(Path(name).is_absolute() or ".." in name.split("/"))
                    if system and not (BASE / system).is_file() and not (SRC / system).is_file():
                        continue
                    self.assertIn(layer, LAYERS | {"calculator"})
                    self.assertTrue(((SRC if layer == "calculator" else BASE) / name).is_file())
