#!/usr/bin/env python3
# ProsperoRadio - Build the pinned upstream Lapy one-shot helper.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and verify upstream Lapy's exact-title elfldr helper.

Lapy, its logging header and the PS5 payload SDK it builds with are pinned in
deps.json; tools/deps.py fetches and verifies them and refuses a Lapy checkout
with local changes, so privileged code is only ever built from the pin.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fetch(*names):
    """Place the named deps.json entries and return their paths."""
    result = subprocess.run([sys.executable, str(ROOT / "tools/deps.py"), "fetch", "--print", *names],
                            check=True, stdout=subprocess.PIPE, text=True)
    return [Path(line) for line in result.stdout.splitlines()]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("title")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r"PPSA[0-9]{5}", args.title):
        parser.error("title must use PPSA followed by five digits")

    sdk, lapy, ps5log = fetch("ps5-payload-sdk", "ps5-lapy-bootstrap", "ps5log")
    environment = os.environ.copy()
    environment.update(PS5_PAYLOAD_SDK=str(sdk), LOGGING_CLIENT=str(ps5log.parent))
    subprocess.run(["make", "owned-helper", f"TARGET_TITLE={args.title}"], cwd=lapy,
                   env=environment, check=True)

    source = lapy / f"build/owned_root_helper-{args.title}"
    elf = source / "lapy.elf"
    manifest_path = source / "lapy-manifest.json"
    manifest = json.loads(manifest_path.read_text())
    expected = {
        "schema": "lapy-owned-build/1",
        "target_title": args.title,
        "mode": "elf-helper",
        "max_requests": 1,
        "service": False,
        "require_client_result": False,
        "console_validated": False,
    }
    for key, value in expected.items():
        if manifest.get(key) != value:
            raise RuntimeError(f"Lapy manifest {key}: {manifest.get(key)!r}, expected {value!r}")
    if manifest.get("features") != ["root_layout_probe_retry"]:
        raise RuntimeError("Lapy helper lacks the required root-layout retry feature")
    if manifest.get("elf_sha256") != digest(elf):
        raise RuntimeError("Lapy helper differs from its generated manifest")
    if manifest.get("protocol_sha256") != digest(lapy / "source/lapy_elevation_protocol.h"):
        raise RuntimeError("Lapy helper protocol differs from the pinned checkout's protocol")
    if elf.read_bytes()[:6] != b"\x7fELF\x02\x01":
        raise RuntimeError("Lapy helper is not a little-endian ELF64")

    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    shutil.copy2(elf, output / "lapy.elf")
    shutil.copy2(manifest_path, output / "lapy-manifest.json")
    shutil.copy2(lapy / "LICENSE", output / "Lapy-MIT.txt")
    print(f"Lapy helper verified: {manifest['build_id']} {manifest['elf_sha256']}")


if __name__ == "__main__":
    main()
