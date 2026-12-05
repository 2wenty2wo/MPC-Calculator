# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
"""Fetch pinned Microsoft Calculator CalcManager into ignored build/deps/."""
from pathlib import Path
import hashlib
import subprocess
from urllib.request import urlopen

# microsoft/calculator main tip as of spike (Harden snapshot replay #2511).
CALCULATOR_REVISION = "79e1ac53bba690cdf930e5dcd6ed9dbc4cbfb128"
FONT_REVISION = "cd5227bd1f61dff3bbd6c814ceaf7ffd95e947d9"
FONT_SHA256 = "a0bf60ef0f83c5ed4d7a75d45838548b1f6873372dfac88f71804491898d138f"
# codeplea/tinyexpr (zlib): parses y= formulas for the graph.
TINYEXPR_REVISION = "ba2e32bbcc2d1e644a7e132d24c2f542821cabe0"
TINYEXPR_SHA256 = {
    "tinyexpr.c": "d98452135db9fbd7c233b23e66103450d785df5251067799ddf3cc6bbd96611a",
    "tinyexpr.h": "6644032507c078167a7ec6e134b6f5bd2147f4d96d955923285dac8c6feb16d8",
    "LICENSE": "aceec33bbb71b99e691681f24fb92f61de7ac6240ca81075863c58ad76d882c9",
}


def prepare(root):
    root = Path(root)
    for name, digest in TINYEXPR_SHA256.items():
        file = root / "build/deps/tinyexpr" / name
        if not file.is_file():
            url = f"https://raw.githubusercontent.com/codeplea/tinyexpr/{TINYEXPR_REVISION}/{name}"
            with urlopen(url, timeout=30) as response:
                data = response.read(1048576)
            if hashlib.sha256(data).hexdigest() != digest:
                raise RuntimeError(f"tinyexpr {name} SHA-256 mismatch")
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(data)
        elif hashlib.sha256(file.read_bytes()).hexdigest() != digest:
            raise RuntimeError(f"tinyexpr {name} SHA-256 mismatch")

    font = root / "build/deps/jetbrains-mono/JetBrainsMono-Regular.ttf"
    if not font.is_file():
        url = f"https://raw.githubusercontent.com/JetBrains/JetBrainsMono/{FONT_REVISION}/fonts/ttf/{font.name}"
        with urlopen(url, timeout=30) as response:
            data = response.read(1048576)
        if hashlib.sha256(data).hexdigest() != FONT_SHA256:
            raise RuntimeError("JetBrains Mono SHA-256 mismatch")
        font.parent.mkdir(parents=True, exist_ok=True)
        font.write_bytes(data)
    elif hashlib.sha256(font.read_bytes()).hexdigest() != FONT_SHA256:
        raise RuntimeError("JetBrains Mono SHA-256 mismatch")

    path = root / "build/deps/calculator"
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(
            ["git", "clone", "--filter=blob:none", "--no-checkout",
             "https://github.com/microsoft/calculator.git", str(path)],
            check=True,
        )
        subprocess.run(["git", "-C", str(path), "fetch", "--depth", "1",
                        "origin", CALCULATOR_REVISION], check=True)
        subprocess.run(["git", "-C", str(path), "checkout", CALCULATOR_REVISION], check=True)
        subprocess.run(["git", "-C", str(path), "sparse-checkout", "init", "--cone"], check=True)
        subprocess.run(["git", "-C", str(path), "sparse-checkout", "set", "src/CalcManager"], check=True)
    revision = subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], text=True).strip()
    if revision != CALCULATOR_REVISION:
        raise RuntimeError(
            "CalcManager revision mismatch; remove build/deps/calculator and rebuild"
        )
    # Upstream pch.h still pulls Windows-only headers (intsafe/winerror/ppltasks).
    # Mirror microsoft/calculator#2431 so a forced include of pch is harmless on GCC.
    pch = path / "src/CalcManager/pch.h"
    text = pch.read_text(encoding="utf-8")
    if "winerror_cross_platform.h" not in text:
        text = text.replace("#include <intsafe.h>\n", "")
        text = text.replace("#include <winerror.h>\n", "")
        text = text.replace(
            "#include <ppltasks.h>\n",
            "#if defined(_WIN32) && defined(_MSC_VER)\n"
            "#include <ppltasks.h>\n"
            "#endif\n",
        )
        text += (
            "\n#if defined(_WIN32) && defined(_MSC_VER)\n"
            "#include <intsafe.h>\n"
            "#include <winerror.h>\n"
            "#else\n"
            "#include \"winerror_cross_platform.h\"\n"
            "#endif\n"
        )
        pch.write_text(text, encoding="utf-8")
    git_apply = ["git", "-C", str(path), "apply"]
    for name in ("calcmanager-state.patch", "calcmanager-ratpack.patch"):
        patch = Path(__file__).with_name(name).resolve()
        applied = subprocess.run([*git_apply, "--reverse", "--check", str(patch)], capture_output=True)
        if applied.returncode != 0:
            subprocess.run([*git_apply, str(patch)], check=True)
