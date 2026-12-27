#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
# Provision PictView's pinned static codecs outside the source checkout.
set -euo pipefail
manifest=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
vcpkg_root=''
install_root=''
triplet=''
while (($#)); do
    case "$1" in
        --vcpkg-root) vcpkg_root="$2"; shift 2 ;;
        --install-root) install_root="$2"; shift 2 ;;
        --triplet) triplet="$2"; shift 2 ;;
        *) echo "Usage: $0 --vcpkg-root DIR --install-root DIR [--triplet TRIPLET]" >&2; exit 2 ;;
    esac
done
test -n "$vcpkg_root" && test -n "$install_root" || { echo 'Both external directories are required.' >&2; exit 2; }
python_cmd=$(command -v python3 || command -v python)
baseline=$("$python_cmd" -c 'import json,sys; print(json.load(open(sys.argv[1],encoding="utf-8"))["builtin-baseline"])' "$manifest/vcpkg.json")
"$python_cmd" - "$manifest/../../.." "$vcpkg_root" "$install_root" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).resolve()
for value in sys.argv[2:]:
    path = Path(value).resolve()
    if path == source or source in path.parents:
        sys.exit(f'Generated dependencies belong outside Sally: {path}')
PY
if [[ -z "$triplet" ]]; then
    case "$(uname -m)" in x86_64) arch=x64 ;; arm64|aarch64) arch=arm64 ;; *) exit 2 ;; esac
    case "$(uname -s)" in Darwin) os=osx ;; Linux) os=linux ;; *) exit 2 ;; esac
    triplet="$arch-$os"
fi
if [[ ! -d "$vcpkg_root" ]]; then
    git clone https://github.com/microsoft/vcpkg.git "$vcpkg_root"
    git -C "$vcpkg_root" checkout --detach "$baseline"
fi
[[ "$(git -C "$vcpkg_root" rev-parse HEAD)" == "$baseline" ]] || {
    echo "Use a dedicated vcpkg checkout at $baseline: $vcpkg_root" >&2; exit 1;
}
if [[ ! -x "$vcpkg_root/vcpkg" ]]; then
    "$vcpkg_root/bootstrap-vcpkg.sh" -disableMetrics
fi
"$vcpkg_root/vcpkg" install --disable-metrics --triplet "$triplet" --host-triplet "$triplet" \
    --x-manifest-root="$manifest" --overlay-ports="$manifest/ports" --x-install-root="$install_root"
echo "Configure with -DSALLY_IMAGE_CODECS_DIR=$install_root/$triplet"
