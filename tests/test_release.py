# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
"""The release zip's autorun is signed, its files are checked and its boot
hands the sample-base folder to the SD boot scripts."""
import hashlib
from io import BytesIO
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_art  # noqa: E402
import make_release  # noqa: E402


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        temp = Path(self.enterContext(tempfile.TemporaryDirectory()))
        for name in ("install", "release", "licenses", "assets"):
            shutil.copytree(ROOT / name, temp / name)
        for name in ("device.py", "LICENSE", "THIRD_PARTY.md"):
            shutil.copyfile(ROOT / name, temp / name)
        base = temp / "base"
        shutil.copytree(ROOT / "base/install", base / "install")
        shutil.copytree(ROOT / "base/LICENSES", base / "LICENSES")
        for name in ("device.py", "THIRD_PARTY.md"):
            shutil.copyfile(ROOT / "base" / name, base / name)
        juce = temp / "build/deps/JUCE"
        juce.mkdir(parents=True)
        (juce / "LICENSE.md").write_text("JUCE licence fixture\n")
        self.binary = temp / "build/mpc-calculator"
        self.binary.write_bytes(b"\x7fELF not really")
        self.root = temp
        self.enterContext(patch.object(make_release, "ROOT", temp))

    def collect(self):
        return make_release.collect(self.binary, "v0.1.0", "0123456789ab")

    def test_autorun_is_signed_and_starts_the_sample_base_folder(self):
        files = self.collect()
        script, manifest = files["autorun/autorun.sh"].decode(), files["autorun/autorun.json"].decode()
        self.assertEqual(files["autorun/autorun.check"].decode(),
                         make_release.base_device(self.root).autorun_check(manifest, script))
        self.assertIn('sd-boot.sh" "$D/sample-base"', script)
        self.assertTrue(script.startswith("#!/bin/sh\n"))
        # Firmware 1.4 runs only an autorun.sh at the card's top: it runs this one.
        self.assertIn(b'/autorun/autorun.sh"', files["autorun.sh"])

    def test_checksums_cover_what_sd_worker_copies(self):
        files = self.collect()
        listed = {}
        for line in files["autorun/sample-base/SHA256SUMS"].decode().splitlines():
            digest, name = line.split("  ")
            listed[name] = digest
        self.assertEqual(set(listed), {"sample-base", "restore-stock.sh", "sd-boot.sh", "sd-worker.sh", "sd-update.sh"})
        for name, digest in listed.items():
            self.assertEqual(hashlib.sha256(files["autorun/sample-base/" + name]).hexdigest(), digest)
        self.assertEqual(files["autorun/sample-base/app"], b"calculator\n")

    def test_device_shim_starts_local_calculator_under_the_base_binary_name(self):
        base = make_release.base_device(self.root)
        with patch.object(base.Device, "check_identity"), \
                patch.object(base.Device, "run_free", return_value=1 << 30), \
                patch.object(base.Device, "copy") as transfer, \
                patch.object(base.Device, "remove_stale_releases"), \
                patch.object(base.Device, "run", return_value=subprocess.CompletedProcess([], 0, "OK", "")) as remote, \
                patch.object(sys, "argv", ["device.py", "--port", "22", "start"]):
            base.cli(default_app="calculator")
        local_binary, remote_binary = transfer.call_args_list[0].args
        self.assertEqual(local_binary, self.binary)
        self.assertTrue(remote_binary.endswith("/sample-base"))
        self.assertTrue(any(f"{remote_binary} --self-test" in call.args[0] for call in remote.call_args_list))
        self.assertTrue(any(f"ExecStart={remote_binary} --app calculator\n" in call.kwargs.get("input", "")
                            for call in remote.call_args_list))

    def test_release_zip_contains_stock_sampleboot_and_mpselector_entries(self):
        # Simulate a Windows checkout even when this test runs on Linux.
        for script in (self.root / "install", self.root / "base/install"):
            for template in script.glob("*.sh"):
                lf = template.read_bytes().replace(b"\r\n", b"\n")
                template.write_bytes(lf.replace(b"\n", b"\r\n"))
        with patch.object(sys, "argv", ["make_release.py", "v0.1.0", "--binary", str(self.binary)]), \
                patch.object(make_release, "git", side_effect=["", "0123456789ab", "1700000000"]):
            make_release.main()
        archive_path = self.root / "dist/mpc-calculator-MPC-Sample-v0.1.0.zip"
        with zipfile.ZipFile(archive_path) as archive:
            self.assertIn("autorun.sh", archive.namelist())
            self.assertEqual(archive.read("autorun/sampleboot.txt"), b"MPC Calculator\n")
            sampleboot = archive.read("autorun/sampleboot.png")
            self.assertNotEqual(sampleboot, make_art.splash_png(self.root))
            with Image.open(BytesIO(sampleboot)) as splash:
                self.assertEqual(splash.size, (320, 240))
                self.assertIsNone(splash.convert("RGB").crop((0, 0, 320, 46)).getbbox())
                self.assertIsNone(splash.convert("RGB").crop((0, 194, 320, 240)).getbbox())
                self.assertIsNotNone(splash.convert("RGB").getbbox())
            manifest = json.loads(archive.read("autorun/autorun.json"))
            self.assertEqual(manifest["value0"]["scripts"][0]["path"], "autorun.sh")
            worker = archive.read("autorun/sample-base/sd-worker.sh")
            copy_list = re.search(rb'^FILES="([^"]+)"', worker, re.MULTILINE).group(1).split()
            self.assertIn(b"sample-base", copy_list)
            self.assertEqual(archive.read("autorun/sample-base/sample-base"), self.binary.read_bytes())
            prefix = "firmware/mpc-calculator/"
            expected = {"name", "run.sh", "akai", "caption", "sample-base", "restore-stock.sh",
                        "cover.png", "cover.rgb565"}
            self.assertEqual({path.removeprefix(prefix) for path in archive.namelist() if path.startswith(prefix)},
                             expected | {"SHA256SUMS"})
            self.assertEqual(archive.read(prefix + "name"), b"MPC Calculator\n")
            self.assertEqual(archive.read(prefix + "caption"), b"Press Power, then Exit\n")
            self.assertIn(b"SIL OPEN FONT LICENSE", archive.read("licenses/JetBrainsMono-OFL.txt"))
            self.assertEqual(archive.read(prefix + "akai"), b"1.3.0.12\n1.4.0.7\n1.4.0.8\n")
            self.assertEqual(archive.read(prefix + "sample-base"), self.binary.read_bytes())
            with Image.open(BytesIO(archive.read(prefix + "cover.png"))) as cover:
                self.assertEqual(cover.size, (96, 96))
                pixels = cover.convert("RGB")
                self.assertIsNotNone(pixels.getbbox())
            raw = archive.read(prefix + "cover.rgb565")
            self.assertEqual(len(raw), 96 * 96 * 2)
            rgb = pixels.tobytes()
            for index, (word,) in enumerate(struct.iter_unpack("<H", raw)):
                r, g, b = word >> 11, (word >> 5) & 63, word & 31
                decoded = ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))
                png = rgb[index * 3:index * 3 + 3]
                self.assertTrue(all(abs(a - b) <= cap for a, b, cap in zip(decoded, png, (7, 3, 7))))
            lines = archive.read(prefix + "SHA256SUMS").decode().splitlines()
            entries = {name: digest for digest, name in (line.split("  ") for line in lines)}
            self.assertEqual(set(entries), expected)
            for name, digest in entries.items():
                self.assertEqual(hashlib.sha256(archive.read(prefix + name)).hexdigest(), digest)
            for name in archive.namelist():
                if name.endswith(".sh"):
                    self.assertNotIn(b"\r", archive.read(name), name)

    def test_mpselector_runner_leaves_launcher_in_charge(self):
        files = self.collect()
        script = files["firmware/mpc-calculator/run.sh"].decode()
        self.assertNotRegex(script, r"\bac50\b|\breboot\b")
        worker = files["autorun/sample-base/sd-worker.sh"].decode()
        self.assertEqual(re.findall(r"[0-9a-f]{64}", script), re.findall(r"[0-9a-f]{64}", worker))

    def test_selector_restore_keeps_hardware_cleanup_and_skips_stock_restart(self):
        files = self.collect()
        stock = files["autorun/sample-base/restore-stock.sh"]
        selector = files["firmware/mpc-calculator/restore-stock.sh"]
        command = b"exec /bin/systemctl start ac50.service\n"
        upstream = (ROOT / "base/install/restore-stock.sh").read_bytes().replace(b"\r\n", b"\n")
        self.assertEqual(stock, upstream)
        self.assertTrue(stock.endswith(command))
        self.assertEqual(selector, stock[:-len(command)])

    def test_packaging_rejects_changed_upstream_restore_contract(self):
        upstream = self.root / "base/install/restore-stock.sh"
        original = upstream.read_bytes().replace(b"\r\n", b"\n")
        command = b"exec /bin/systemctl start ac50.service\n"
        for script in (original.replace(command, b"true\n"), original + command, original + b"true\n"):
            with self.subTest(script=script[-80:]):
                upstream.write_bytes(script)
                with self.assertRaisesRegex(RuntimeError, "restore-stock.sh.*exactly once.*final command"):
                    self.collect()

    @unittest.skipUnless(shutil.which("sh"), "POSIX shell unavailable")
    def test_mpselector_runner_checks_payload_runs_app_and_recovers(self):
        stage = self.root / "stage in RAM"
        stage.mkdir()
        (stage / "fakes").mkdir()
        card = stage / "card with spaces"
        own_folder = card / "firmware/mpc-calculator"
        own_folder.mkdir(parents=True)
        digest = "473fb7260e597e61cc55d9d30595eb9d9aa1304ff1b88960e633ad19457dc91a"
        scripts = {
            "run.sh": self.collect()["firmware/mpc-calculator/run.sh"],
            "sample-base": b'''#!/bin/sh
if [ "$1" = --self-test ]; then
    echo self-test >> calls
    touch "$2"
    exit "$SELF_TEST"
fi
[ "$1 $2 $3" = '--app calculator --runtime-dir' ] && [ -d "$4" ] && [ ! -e "$4/test.wav" ] || exit 99
[ "$(cat sd-folder)" = "$SETTINGS_FOLDER" ] || exit 98
echo saved > "$SETTINGS_FOLDER/.mpc-calculator-settings"
echo calculator >> calls
exit "$APP_STATUS"
''',
            "restore-stock.sh": b'#!/bin/sh\necho "restore$*" >> calls\n[ "$#" = 0 ]\n',
            "fakes/sha256sum": b'''#!/bin/sh
if [ "$1" = '/usr/bin/MPC Sample' ]; then
    echo "$FIRMWARE  $1"
else
    exec /usr/bin/sha256sum "$@"
fi
''',
        }
        for name, data in scripts.items():
            (stage / name).write_bytes(data)
            (stage / name).chmod(0o755)
        sums = stage / "SHA256SUMS"
        checksums = "".join(f"{hashlib.sha256(scripts[name]).hexdigest()}  {name}\n"
                            for name in ("run.sh", "sample-base", "restore-stock.sh"))
        for label, firmware, manifest, self_test, app_status, expected_status, expected_calls in (
            ("success", digest, checksums, 0, 0, 0, ["self-test", "calculator", "restore"]),
            ("app failure", digest, checksums, 0, 7, 7, ["self-test", "calculator", "restore"]),
            ("self-test failure", digest, checksums, 4, 0, 4, ["self-test", "restore"]),
            ("bad checksum", digest, checksums.replace(hashlib.sha256(scripts["sample-base"]).hexdigest(), "0" * 64),
             0, 0, 1, []),
            ("unknown firmware", "0" * 64, checksums, 0, 0, 1, []),
        ):
            with self.subTest(label=label):
                calls = stage / "calls"
                calls.unlink(missing_ok=True)
                settings = own_folder / ".mpc-calculator-settings"
                settings.unlink(missing_ok=True)
                sums.write_bytes(manifest.encode())
                result = subprocess.run(["sh", "-c",
                                         'card="$PWD/card with spaces"; export SETTINGS_FOLDER="$card/firmware/mpc-calculator"; '
                                         'PATH="./fakes:$PATH" exec sh ./run.sh "$card" log'],
                                        cwd=stage, capture_output=True, text=True, timeout=10,
                                        env={**os.environ, "FIRMWARE": firmware, "SELF_TEST": str(self_test),
                                             "APP_STATUS": str(app_status)})
                self.assertEqual(result.returncode, expected_status, result.stdout + result.stderr)
                self.assertEqual(calls.read_text().splitlines() if calls.exists() else [], expected_calls)
                self.assertFalse((stage / "runtime").exists())
                self.assertFalse((stage / "sd-folder").exists())
                self.assertEqual(settings.exists(), "calculator" in expected_calls)
                self.assertFalse((card / ".mpc-calculator-settings").exists())

    def test_nothing_private_ships(self):
        files = self.collect()
        for name, data in files.items():
            make_release.scan(name, data)
        self.assertIn(b"v0.1.0", files["README.txt"])


if __name__ == "__main__":
    unittest.main()
