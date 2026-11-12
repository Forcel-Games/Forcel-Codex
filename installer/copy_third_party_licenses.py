#!/usr/bin/env python3
"""Collect license texts for the locked installer build dependencies."""

from __future__ import annotations

import re
import shutil
from importlib.metadata import distributions
from pathlib import Path


ROOT = Path(__file__).resolve().parent
LOCK = ROOT / "requirements.lock"
OUTPUT = ROOT / "licenses" / "python"
LICENSE_NAMES = {
    "license",
    "license.txt",
    "copying",
    "copying.txt",
    "notice",
    "notice.txt",
}


def normalize(value: str) -> str:
    return re.sub(r"[-_.]+", "-", value).lower()


def main() -> None:
    locked = set()
    for line in LOCK.read_text(encoding="utf-8").splitlines():
        if "==" in line and not line.lstrip().startswith("#"):
            locked.add(normalize(line.split("==", 1)[0]))

    if OUTPUT.exists():
        shutil.rmtree(OUTPUT)
    OUTPUT.mkdir(parents=True)

    for package in distributions():
        name = package.metadata.get("Name", "")
        if normalize(name) not in locked:
            continue
        for item in package.files or ():
            relative = Path(str(item))
            filename = relative.name.lower()
            if filename not in LICENSE_NAMES and not filename.startswith(("license.", "copying.", "notice.")):
                continue
            source = Path(package.locate_file(item))
            if not source.is_file():
                continue
            destination = OUTPUT / f"{name}-{package.version}" / relative.name
            destination.parent.mkdir(parents=True, exist_ok=True)
            content = source.read_text(encoding="utf-8", errors="replace")
            normalized = "\n".join(line.rstrip() for line in content.splitlines()).rstrip() + "\n"
            destination.write_text(normalized, encoding="utf-8")

    print(f"Collected dependency notices in {OUTPUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
