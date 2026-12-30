#!/usr/bin/env python3
"""Merge ESP32 flash images and generate SHA256SUMS.txt + flash-manifest.json.

Works both as a standalone CLI tool and as a PlatformIO post-build script.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path
from typing import Dict, List, Tuple

OFFSET_BOOTLOADER = 0x1000
OFFSET_PARTITIONS = 0x8000
OFFSET_BOOT_APP0 = 0xE000
OFFSET_APP0 = 0x10000
FLASH_SIZE_BYTES = 8 * 1024 * 1024
ESP_IMAGE_MAGIC = 0xE9


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def merge_esp32_segments(
    segments: List[Tuple[int, bytes, str]],
    validate_magic: bool = True,
    max_flash_bytes: int = FLASH_SIZE_BYTES,
) -> bytes:
    """Merge (offset, payload, name) segments into a 0xFF-padded ESP32 image."""
    if not segments:
        raise ValueError("No firmware segments supplied")

    ordered = sorted(segments, key=lambda item: item[0])
    prev_end = 0
    total_len = 0

    for offset, payload, name in ordered:
        if offset < 0:
            raise ValueError(f"Negative offset for {name}: {hex(offset)}")
        if not payload:
            raise ValueError(f"Empty segment for {name}")
        if offset < prev_end:
            raise ValueError(
                f"Segment overlap: {name} starts at {hex(offset)} before previous end {hex(prev_end)}"
            )
        end = offset + len(payload)
        if end > max_flash_bytes:
            raise ValueError(
                f"Segment {name} exceeds flash size ({hex(end)} > {hex(max_flash_bytes)})"
            )
        if validate_magic and name in ("bootloader", "firmware") and payload[0] != ESP_IMAGE_MAGIC:
            raise ValueError(
                f"Invalid ESP32 image magic for {name}: expected 0x{ESP_IMAGE_MAGIC:02X}, got 0x{payload[0]:02X}"
            )
        prev_end = end
        total_len = end

    merged = bytearray(b"\xFF" * total_len)
    for offset, payload, _name in ordered:
        merged[offset : offset + len(payload)] = payload
    return bytes(merged)


def package_role(
    role: str,
    version: str,
    bootloader_path: Path,
    partitions_path: Path,
    boot_app0_path: Path,
    firmware_path: Path,
    out_dir: Path,
    validate_magic: bool = True,
) -> Dict[str, object]:
    out_dir.mkdir(parents=True, exist_ok=True)
    bootloader = bootloader_path.read_bytes()
    partitions = partitions_path.read_bytes()
    boot_app0 = boot_app0_path.read_bytes()
    firmware = firmware_path.read_bytes()

    segments = [
        (OFFSET_BOOTLOADER, bootloader, "bootloader"),
        (OFFSET_PARTITIONS, partitions, "partitions"),
        (OFFSET_BOOT_APP0, boot_app0, "boot_app0"),
        (OFFSET_APP0, firmware, "firmware"),
    ]
    merged_bytes = merge_esp32_segments(segments, validate_magic=validate_magic)

    merged_name = f"bandit-nano-{role}-v{version}-merged.bin"
    app_name = f"bandit-nano-{role}-v{version}-firmware.bin"
    merged_out = out_dir / merged_name
    app_out = out_dir / app_name
    merged_out.write_bytes(merged_bytes)
    app_out.write_bytes(firmware)

    return {
        "role": role,
        "version": version,
        "firmware": {
            "filename": app_name,
            "offset": hex(OFFSET_APP0),
            "size_bytes": len(firmware),
            "sha256": sha256_bytes(firmware),
        },
        "merged": {
            "filename": merged_name,
            "offset": "0x0",
            "size_bytes": len(merged_bytes),
            "sha256": sha256_bytes(merged_bytes),
        },
        "segments": [
            {"name": "bootloader", "offset": hex(OFFSET_BOOTLOADER), "size_bytes": len(bootloader), "sha256": sha256_bytes(bootloader)},
            {"name": "partitions", "offset": hex(OFFSET_PARTITIONS), "size_bytes": len(partitions), "sha256": sha256_bytes(partitions)},
            {"name": "boot_app0", "offset": hex(OFFSET_BOOT_APP0), "size_bytes": len(boot_app0), "sha256": sha256_bytes(boot_app0)},
            {"name": "firmware", "offset": hex(OFFSET_APP0), "size_bytes": len(firmware), "sha256": sha256_bytes(firmware)},
        ],
    }


def write_checksums_and_manifest(
    role_entries: List[Dict[str, object]],
    version: str,
    out_dir: Path,
) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    sums_lines: List[str] = []
    for entry in role_entries:
        fw = entry["firmware"]
        mg = entry["merged"]
        sums_lines.append(f"{fw['sha256']}  {fw['filename']}")
        sums_lines.append(f"{mg['sha256']}  {mg['filename']}")
    (out_dir / "SHA256SUMS.txt").write_text("\n".join(sums_lines) + "\n", encoding="utf-8")

    manifest = {
        "schema": "bandit-nano-flash-manifest-v1",
        "board": "radiomaster_bandit_nano",
        "hardware_rev": "NANO_B_V1.4",
        "chip": "esp32",
        "version": version,
        "flash_size": "8MB",
        "flash_mode": "dio",
        "flash_freq": "40m",
        "artifacts": role_entries,
    }
    (out_dir / "flash-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )


def _cli_main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Package Bandit Nano ESP32 firmware binaries")
    parser.add_argument("--role", required=True, help="Role label, e.g. companion_all, repeater")
    parser.add_argument("--version", required=True, help="Firmware version, e.g. 1.0.0")
    parser.add_argument("--bootloader", required=True, type=Path)
    parser.add_argument("--partitions", required=True, type=Path)
    parser.add_argument("--boot-app0", required=True, type=Path)
    parser.add_argument("--firmware", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--manifest-append", action="store_true",
                        help="Merge into existing flash-manifest.json in out-dir")
    args = parser.parse_args(argv)

    entry = package_role(
        role=args.role,
        version=args.version,
        bootloader_path=args.bootloader,
        partitions_path=args.partitions,
        boot_app0_path=args.boot_app0,
        firmware_path=args.firmware,
        out_dir=args.out_dir,
    )

    entries: List[Dict[str, object]] = []
    manifest_path = args.out_dir / "flash-manifest.json"
    if args.manifest_append and manifest_path.exists():
        existing = json.loads(manifest_path.read_text(encoding="utf-8"))
        entries = [a for a in existing.get("artifacts", []) if a.get("role") != args.role]
    entries.append(entry)
    write_checksums_and_manifest(entries, args.version, args.out_dir)
    print(f"Packaged {entry['merged']['filename']} ({entry['merged']['size_bytes']} bytes)")
    return 0


def pio_post_action(source, target, env):  # type: ignore[no-untyped-def]
    """PlatformIO SCons post-action for $BUILD_DIR/${PROGNAME}.bin."""
    _ = source  # source[0] is firmware.elf; target[0] is firmware.bin.
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    role = env_name.replace("bandit_nano_", "")
    version = os.environ.get("BANDIT_FW_VERSION", "1.0.0")
    fw_dir = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32"))
    boot_app0 = fw_dir / "tools" / "partitions" / "boot_app0.bin"
    out_dir = build_dir / "release"
    entry = package_role(
        role=role,
        version=version,
        bootloader_path=build_dir / "bootloader.bin",
        partitions_path=build_dir / "partitions.bin",
        boot_app0_path=boot_app0,
        firmware_path=Path(target[0].get_abspath()),
        out_dir=out_dir,
    )
    write_checksums_and_manifest([entry], version, out_dir)


# Detect PlatformIO SCons execution vs standalone CLI invocation.
if "SCons" in sys.modules or os.environ.get("PLATFORMIO_SCons"):
    Import("env")  # type: ignore[name-defined]  # noqa: F821
    env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", pio_post_action)  # type: ignore[name-defined]  # noqa: F821
elif __name__ == "__main__":
    raise SystemExit(_cli_main())
