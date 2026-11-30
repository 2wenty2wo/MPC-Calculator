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


def prepare(root):
    root = Path(root)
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
