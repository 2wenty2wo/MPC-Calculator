# SPDX-License-Identifier: AGPL-3.0-only
"""Check the calculator decision-coverage thresholds in gcovr Cobertura XML."""

import sys
import xml.etree.ElementTree as ET


def main():
    report = ET.parse(sys.argv[1]).getroot()
    settings = next(node for node in report.findall(".//class")
                    if node.attrib["filename"] == "src/calculator/calculator_settings.cpp")
    total = float(report.attrib["branch-rate"])
    settings_rate = float(settings.attrib["branch-rate"])
    print(f"Calculator branches {total:.2%} (minimum 85%); settings {settings_rate:.2%} (minimum 80%)")
    return total < 0.85 or settings_rate < 0.80


if __name__ == "__main__":
    raise SystemExit(main())
