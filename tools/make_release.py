#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
"""Make an MPC Calculator release zip for stock autorun, SampleBoot and
MP Selector, with installation instructions and licences.

At boot the stock app runs autorun/autorun.sh: firmware 1.3.0.12 by itself
(signed in autorun.check, the firmware's salted digest), firmware 1.4 once
asked, through autorun.sh at the card's top (install/top-autorun.sh; it
needs Developer Mode). It hands autorun/sample-base/ to the SD boot scripts
(install/sd-boot.sh, sd-worker.sh): they check the stock firmware and the
files, copy the app into RAM, run its self-test and start it in place
of the stock app, which comes back on exit or any failure.

SampleBoot uses the same autorun folder. MP Selector loads a separate
firmware/mpc-calculator folder and handles what runs after the app exits.

Run ./release.sh VERSION, which builds, strips and then calls this.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
from time import gmtime
import zipfile
from make_art import sampleboot_png, selector_art

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from device import base_device  # noqa: E402

PACKAGE = "autorun/sample-base"
SELECTOR_PACKAGE = "firmware/mpc-calculator"
APP = "calculator"
TITLE = "MPC Calculator"
SETUP_LOG = "/run/sample-base-sd.log"
SOURCE_URL = "https://github.com/2wenty2wo/MPC-Calculator"
STOCK_RESTART = b"exec /bin/systemctl start ac50.service"
VERSION = re.compile(r"v\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?")
# Nothing personal or private may ship: home or temp paths, keys, tokens.
FORBIDDEN = (re.compile(rb"/Use" rb"rs/|/ho" rb"me/[a-z]|/private/tmp/|/var/folders/"),
             re.compile(rb"PRIVATE KEY|PuTTY-User-Key"),
             re.compile(rb"(ssh-(ed25519|rsa|dss)|ecdsa-sha2-nistp\d+) AAAA"),
             re.compile(rb"authorized_keys|known_hosts|id_ed25519|id_rsa|id_ecdsa|mpc_sample_client"),
             re.compile(rb"ghp_[A-Za-z0-9]{20}|github_pat_|gho_[A-Za-z0-9]{20}|AKIA[0-9A-Z]{16}|sk-ant-"))


def autorun_script(version):
    return ("#!/bin/sh\n"
            f"# {TITLE} {version} starts from\n"
            "# autorun/sample-base once the stock app is up. Delete this autorun folder to uninstall.\n"
            'D=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\n'
            f'/bin/sh "$D/sample-base/sd-boot.sh" "$D/sample-base" > {SETUP_LOG} 2>&1 || true\n')


def autorun_manifest():
    script = {"path": "autorun.sh", "askQuestion": False, "message": f"Start {TITLE}?",
              "yesButtonText": "Start", "noButtonText": "Cancel"}
    return json.dumps({"value0": {"scripts": [script], "files": []}}, indent=2) + "\n"


def sums(files, prefix):
    return "".join(hashlib.sha256(data).hexdigest() + "  " + name[len(prefix):] + "\n"
                   for name, data in sorted(files.items())
                   if name.startswith(prefix) and name.count("/") == prefix.count("/"))


def readme(version, commit):
    text = (ROOT / "release/README.txt").read_text()
    return text.replace("{version}", version).replace("{commit}", commit).replace("{source}", SOURCE_URL).encode()


def selector_restore(script):
    lines = script.splitlines(keepends=True)
    restart = [i for i, line in enumerate(lines) if line.rstrip(b"\n") == STOCK_RESTART]
    if len(restart) != 1 or any(line.strip() for line in lines[restart[0] + 1:]):
        raise RuntimeError("base/install/restore-stock.sh must contain the stock restart exactly once as its final command")
    return b"".join(lines[:restart[0]])


def collect(binary, version, commit):
    """Every file of the zip, as {path in zip: bytes}."""
    base = base_device(ROOT)
    if not binary.is_file():
        raise RuntimeError(f"Missing {binary}; run ./release.sh")
    executable = binary.read_bytes()
    files = {f"{PACKAGE}/sample-base": executable}
    for name in base.SD_FILES[1:]:
        files[f"{PACKAGE}/{name}"] = (base.ROOT / "install" / name).read_bytes().replace(b"\r\n", b"\n")
    files[f"{PACKAGE}/SHA256SUMS"] = sums(files, PACKAGE + "/").encode()
    files[f"{PACKAGE}/app"] = f"{APP}\n".encode()
    files[f"{PACKAGE}/VERSION"] = f"{version} {commit}\n".encode()
    script, manifest = autorun_script(version), autorun_manifest()
    files["autorun/autorun.sh"] = script.encode()
    files["autorun/autorun.json"] = manifest.encode()
    files["autorun/autorun.check"] = base.autorun_check(manifest, script).encode()
    files["autorun/sampleboot.txt"] = f"{TITLE}\n".encode()
    files["autorun/sampleboot.png"] = sampleboot_png(ROOT)
    files["autorun.sh"] = base.TOP_AUTORUN.read_bytes().replace(b"\r\n", b"\n")
    cover_png, cover_rgb565 = selector_art(ROOT)
    selector = {
        "name": f"{TITLE}\n".encode(),
        "run.sh": (ROOT / "install/mpselector-run.sh").read_bytes().replace(b"\r\n", b"\n"),
        "akai": "".join(f"{firmware}\n" for firmware in base.STOCK_FIRMWARES.values()).encode(),
        "caption": b"Press Power, then Exit\n",
        "sample-base": executable,
        "restore-stock.sh": selector_restore(files[f"{PACKAGE}/restore-stock.sh"]),
        "cover.png": cover_png,
        "cover.rgb565": cover_rgb565,
    }
    files.update({f"{SELECTOR_PACKAGE}/{name}": data for name, data in selector.items()})
    files[f"{SELECTOR_PACKAGE}/SHA256SUMS"] = sums(files, SELECTOR_PACKAGE + "/").encode()
    files["README.txt"] = readme(version, commit)
    files["licenses/LICENSE-AGPL-3.0.txt"] = (ROOT / "LICENSE").read_bytes()
    files["licenses/THIRD_PARTY.md"] = (ROOT / "THIRD_PARTY.md").read_bytes()
    files["licenses/CalcManager-MIT.txt"] = (ROOT / "licenses/CalcManager-MIT.txt").read_bytes()
    files["licenses/JetBrainsMono-OFL.txt"] = (ROOT / "licenses/JetBrainsMono-OFL.txt").read_bytes()
    files["licenses/tinyexpr-zlib.txt"] = (ROOT / "licenses/tinyexpr-zlib.txt").read_bytes()
    files["licenses/sample-base-THIRD_PARTY.md"] = (base.ROOT / "THIRD_PARTY.md").read_bytes()
    files["licenses/GPL-2.0.txt"] = (base.ROOT / "LICENSES/GPL-2.0.txt").read_bytes()
    files["licenses/JUCE-LICENSE.md"] = (ROOT / "build/deps/JUCE/LICENSE.md").read_bytes()
    return files


def scan(name, data):
    for pattern in FORBIDDEN:
        if pattern.search(data):
            raise RuntimeError(f"{name} contains {pattern.pattern.decode()!r}; refusing to package it")


def write_zip(files, output, timestamp):
    """A reproducible zip: sorted entries, one timestamp, fixed permissions."""
    date = gmtime(max(timestamp, 315532800 + 86400))[:6]  # zip dates start in 1980
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in sorted(files):
            info = zipfile.ZipInfo(name, date)
            info.compress_type = zipfile.ZIP_DEFLATED
            mode = 0o755 if name.endswith(".sh") or name.endswith("/sample-base") else 0o644
            info.external_attr = (0o100000 | mode) << 16
            info.create_system = 3
            archive.writestr(info, files[name])


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", help="release version, such as v0.1.0")
    parser.add_argument("--binary", default=str(ROOT / "build/mpc-calculator.release"), help="stripped build to ship")
    parser.add_argument("--allow-dirty", action="store_true", help="package uncommitted changes (not for sending)")
    arguments = parser.parse_args()
    if not VERSION.fullmatch(arguments.version):
        raise SystemExit("Version must look like v0.1.0 or v0.1.0-alpha.1")
    if git("status", "--porcelain") and not arguments.allow_dirty:
        raise SystemExit("Commit first: a release names the commit its source is at")
    try:
        commit = git("rev-parse", "--short=12", "HEAD")
        timestamp = int(git("log", "-1", "--format=%ct"))
    except subprocess.CalledProcessError:
        if not arguments.allow_dirty:
            raise
        commit, timestamp = "uncommitted", 0
    files = collect(Path(arguments.binary), arguments.version, commit)
    for name, data in files.items():
        scan(name, data)
    output = ROOT / "dist" / f"mpc-calculator-MPC-Sample-{arguments.version}.zip"
    write_zip(files, output, timestamp)
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    output.with_name(output.name + ".sha256").write_text(f"{digest}  {output.name}\n")
    print(f"Wrote {TITLE} release {output} ({output.stat().st_size // 1024} KiB) at {commit}")
    print(f"SHA256: {digest}")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, OSError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))
