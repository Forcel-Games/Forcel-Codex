"""Verify the firmware images bundled in the desktop installer."""

from __future__ import annotations

import hashlib
import re
from pathlib import Path


FIRMWARE_DIR = Path(__file__).resolve().parent / "firmware"
FIRMWARE_FILES = (
    "bootloader.bin",
    "partitions.bin",
    "boot_app0.bin",
    "forcel-codex.bin",
)


def verify_firmware(firmware_dir: Path = FIRMWARE_DIR) -> None:
    manifest = firmware_dir / "SHA256SUMS.txt"
    if not manifest.is_file():
        raise ValueError("The firmware checksum file is missing.")

    expected: dict[str, str] = {}
    for line in manifest.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) != 2 or not re.fullmatch(r"[0-9a-fA-F]{64}", parts[0]):
            raise ValueError("The firmware checksum file has an invalid format.")
        filename = parts[1].lstrip("*")
        if filename in expected:
            raise ValueError(f"The firmware checksum file contains a duplicate entry for {filename}.")
        expected[filename] = parts[0].lower()

    for filename in FIRMWARE_FILES:
        firmware = firmware_dir / filename
        if not firmware.is_file():
            raise ValueError(f"Firmware file {filename} is missing.")
        expected_hash = expected.get(filename)
        if not expected_hash:
            raise ValueError(f"No checksum is recorded for {filename}.")
        actual_hash = hashlib.sha256(firmware.read_bytes()).hexdigest()
        if actual_hash != expected_hash:
            raise ValueError(f"File {filename} is corrupted or does not match this release.")


if __name__ == "__main__":
    verify_firmware()
    print("Firmware files match their checksums.")
