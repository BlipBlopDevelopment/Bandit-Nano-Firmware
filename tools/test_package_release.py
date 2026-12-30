#!/usr/bin/env python3
"""Unit tests for tools/package_release.py."""

from __future__ import annotations

import hashlib
import json
import tempfile
import unittest
from pathlib import Path

import package_release as pr


class TestPackageRelease(unittest.TestCase):
    def _write_dummy_images(self, tmp: Path):
        bootloader = tmp / "bootloader.bin"
        partitions = tmp / "partitions.bin"
        boot_app0 = tmp / "boot_app0.bin"
        firmware = tmp / "firmware.bin"

        bootloader.write_bytes(bytes([0xE9]) + b"\x11" * 2047)
        partitions.write_bytes(b"\xAA\x50" + b"\x22" * 3070)
        boot_app0.write_bytes(b"\x33" * 8192)
        firmware.write_bytes(bytes([0xE9]) + b"\x44" * 4095)
        return bootloader, partitions, boot_app0, firmware

    def test_merge_offsets_padding_and_manifest(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            bl, pt, ba, fw = self._write_dummy_images(tmp)
            out_dir = tmp / "release"
            entry = pr.package_role("companion_all", "1.0.0", bl, pt, ba, fw, out_dir)
            pr.write_checksums_and_manifest([entry], "1.0.0", out_dir)

            merged = (out_dir / "bandit-nano-companion_all-v1.0.0-merged.bin").read_bytes()
            self.assertEqual(len(merged), 0x10000 + 4096)
            # Gaps are 0xFF padded
            self.assertEqual(merged[0:0x1000], b"\xFF" * 0x1000)
            # Exact segment placement
            self.assertEqual(merged[0x1000 : 0x1000 + 2048], bl.read_bytes())
            self.assertEqual(merged[0x8000 : 0x8000 + 3072], pt.read_bytes())
            self.assertEqual(merged[0xE000 : 0xE000 + 8192], ba.read_bytes())
            self.assertEqual(merged[0x10000 : 0x10000 + 4096], fw.read_bytes())

            # SHA256SUMS.txt matches actual file bytes
            sums = (out_dir / "SHA256SUMS.txt").read_text(encoding="utf-8").strip().splitlines()
            self.assertEqual(len(sums), 2)
            for line in sums:
                digest, name = line.split("  ")
                actual = hashlib.sha256((out_dir / name).read_bytes()).hexdigest()
                self.assertEqual(digest, actual)

            # flash-manifest.json schema
            manifest = json.loads((out_dir / "flash-manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["schema"], "bandit-nano-flash-manifest-v1")
            self.assertEqual(manifest["flash_size"], "8MB")
            self.assertEqual(manifest["flash_mode"], "dio")
            self.assertEqual(manifest["flash_freq"], "40m")
            self.assertEqual(manifest["artifacts"][0]["role"], "companion_all")
            self.assertEqual(manifest["artifacts"][0]["firmware"]["offset"], "0x10000")

    def test_overlap_rejected(self):
        with self.assertRaisesRegex(ValueError, "overlap"):
            pr.merge_esp32_segments(
                [
                    (0x1000, bytes([0xE9]) + b"\x00" * 0x8000, "bootloader"),
                    (0x8000, b"\x01" * 16, "partitions"),
                ]
            )

    def test_bad_magic_rejected(self):
        with self.assertRaisesRegex(ValueError, "magic"):
            pr.merge_esp32_segments([(0x1000, b"\x00" * 64, "bootloader")])

    def test_exceed_flash_rejected(self):
        with self.assertRaisesRegex(ValueError, "exceeds flash"):
            pr.merge_esp32_segments(
                [(0x10000, bytes([0xE9]) + b"\x00" * 1024, "firmware")],
                max_flash_bytes=0x10200,
            )

    def test_cli_manifest_append(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            bl, pt, ba, fw = self._write_dummy_images(tmp)
            out_dir = tmp / "dist"
            rc1 = pr._cli_main([
                "--role", "repeater", "--version", "1.0.0",
                "--bootloader", str(bl), "--partitions", str(pt),
                "--boot-app0", str(ba), "--firmware", str(fw),
                "--out-dir", str(out_dir), "--manifest-append",
            ])
            rc2 = pr._cli_main([
                "--role", "room_server", "--version", "1.0.0",
                "--bootloader", str(bl), "--partitions", str(pt),
                "--boot-app0", str(ba), "--firmware", str(fw),
                "--out-dir", str(out_dir), "--manifest-append",
            ])
            self.assertEqual(rc1, 0)
            self.assertEqual(rc2, 0)
            manifest = json.loads((out_dir / "flash-manifest.json").read_text(encoding="utf-8"))
            roles = [a["role"] for a in manifest["artifacts"]]
            self.assertEqual(roles, ["repeater", "room_server"])

    def test_pio_post_action_uses_target_bin_not_source_elf(self):
        class FakeNode:
            def __init__(self, path: Path):
                self._path = path

            def get_abspath(self) -> str:
                return str(self._path)

        class FakePlatform:
            def __init__(self, fw_dir: Path):
                self._fw_dir = fw_dir

            def get_package_dir(self, name: str) -> str:
                if name != "framework-arduinoespressif32":
                    raise KeyError(name)
                return str(self._fw_dir)

        class FakeEnv:
            def __init__(self, build_dir: Path, pioenv: str, fw_dir: Path):
                self._vars = {"$BUILD_DIR": str(build_dir), "$PIOENV": pioenv}
                self._platform = FakePlatform(fw_dir)

            def subst(self, key: str) -> str:
                return self._vars[key]

            def PioPlatform(self) -> FakePlatform:
                return self._platform

        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            build_dir = tmp / "build"
            build_dir.mkdir()
            fw_dir = tmp / "fw"
            part_dir = fw_dir / "tools" / "partitions"
            part_dir.mkdir(parents=True)

            bl, pt, ba, fw_bin = self._write_dummy_images(build_dir)
            (part_dir / "boot_app0.bin").write_bytes(ba.read_bytes())
            # Deliberately put invalid ELF bytes in source[0] to catch any regression.
            fw_elf = build_dir / "firmware.elf"
            fw_elf.write_bytes(b"\x7fELF" + b"\x00" * 4096)

            fake_env = FakeEnv(build_dir, "bandit_nano_repeater", fw_dir)
            pr.pio_post_action(
                source=[FakeNode(fw_elf)],
                target=[FakeNode(fw_bin)],
                env=fake_env,
            )

            out_dir = build_dir / "release"
            merged_path = out_dir / "bandit-nano-repeater-v1.0.0-merged.bin"
            app_path = out_dir / "bandit-nano-repeater-v1.0.0-firmware.bin"
            self.assertTrue(merged_path.exists())
            self.assertEqual(app_path.read_bytes(), fw_bin.read_bytes())
            merged = merged_path.read_bytes()
            self.assertEqual(merged[0x1000 : 0x1000 + len(bl.read_bytes())], bl.read_bytes())
            self.assertEqual(merged[0x8000 : 0x8000 + len(pt.read_bytes())], pt.read_bytes())
            self.assertEqual(merged[0x10000 : 0x10000 + len(fw_bin.read_bytes())], fw_bin.read_bytes())

            sums = (out_dir / "SHA256SUMS.txt").read_text(encoding="utf-8").strip().splitlines()
            self.assertEqual(len(sums), 2)
            for line in sums:
                digest, name = line.split("  ")
                actual = hashlib.sha256((out_dir / name).read_bytes()).hexdigest()
                self.assertEqual(digest, actual)

            manifest = json.loads((out_dir / "flash-manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["artifacts"][0]["role"], "repeater")


if __name__ == "__main__":
    unittest.main()
