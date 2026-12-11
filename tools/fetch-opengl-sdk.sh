#!/usr/bin/env bash
# ProsperoRadio - Pinned ps5-opengl SDK download.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Places the ps5-opengl release pinned in deps.json (tools/deps.py fetches and
# verifies the archive), checks the SDK against its own manifest and prints the
# SDK prefix (the directory holding manifest.sha256).

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
prefix="$(python3 "$root/tools/deps.py" fetch --print ps5-opengl)/sdk"
(cd "$prefix" && sha256sum --check --strict --quiet manifest.sha256) || {
    echo "ps5-opengl SDK manifest verification failed: $prefix" >&2
    exit 2
}
printf '%s\n' "$prefix"
