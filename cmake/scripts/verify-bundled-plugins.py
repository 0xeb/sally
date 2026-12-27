# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check required plugin payloads in a runtime directory or a ZIP, without loading code."""
import argparse
import json
from pathlib import Path, PurePosixPath
import struct
import zipfile


def machine(data, platform):
    if platform == "windows" and data[:2] == b"MZ":
        offset = struct.unpack_from("<I", data, 60)[0]
        if data[offset:offset + 4] != b"PE\0\0":
            raise ValueError("Invalid PE signature")
        return {0x14c: "x86", 0x8664: "x64", 0xaa64: "arm64"}.get(struct.unpack_from("<H", data, offset + 4)[0])
    if platform == "linux" and data[:4] == b"\x7fELF":
        order = "<" if data[5] == 1 else ">"
        return {3: "x86", 62: "x64", 183: "arm64"}.get(struct.unpack_from(order + "H", data, 18)[0])
    if platform == "macos":
        magic = data[:4]
        if magic in (b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xfe\xed\xfa\xce"):
            order = "<" if magic[0] in (0xcf, 0xce) else ">"
            return {0x01000007: "x64", 0x0100000c: "arm64", 7: "x86"}.get(struct.unpack_from(order + "I", data, 4)[0])
        if magic in (b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"):
            count = struct.unpack_from(">I", data, 4)[0]
            stride = 32 if magic[-1] == 0xbf else 20
            return {machine(b"\xfe\xed\xfa\xcf" + data[8 + i * stride:12 + i * stride], platform)
                    for i in range(count)}
    raise ValueError(f"Not a {platform} binary")


def verify(read, platform, arch=None, manifest=None):
    extension = "dll" if platform == "windows" else "so"
    modules = [f"winscp/winscp.{extension}", f"pictview/pictview.{extension}"]
    backend = {"windows": "sally-winscp-ssh.dll", "linux": "libsally-winscp-ssh.so",
               "macos": "libsally-winscp-ssh.dylib"}[platform]
    text = (manifest if manifest is not None else read("plugins.ver")).decode("utf-8-sig")
    lines = [line.strip() for line in text.splitlines() if line.strip()]
    if not lines or not lines[0].isdigit():
        raise ValueError("Missing discovery generation")
    entries = []
    for line in lines[1:]:
        generation, separator, name = line.partition(":")
        if not separator or not generation.isdigit() or int(generation) > int(lines[0]):
            raise ValueError("Invalid discovery entry")
        name = name.replace("\\", "/")
        if not name or name.startswith("/") or ":" in name or ".." in PurePosixPath(name).parts:
            raise ValueError("Discovery entry escapes the plugins directory")
        entries.append(name)
    for module in modules:
        if entries.count(module) != 1:
            raise ValueError(f"Required plugin must be registered exactly once: {module}")
    common_arches = None
    for name in modules + ["winscp/" + backend]:
        data = read(name)
        try:
            actual = machine(data, platform)
        except (struct.error, IndexError) as error:
            raise ValueError(f"Truncated binary: {name}") from error
        arches = actual if isinstance(actual, set) else {actual}
        if not arches or None in arches:
            raise ValueError(f"Unsupported architecture for {name}")
        if arch and arch not in arches:
            raise ValueError(f"Wrong architecture for {name}: {actual}, expected {arch}")
        common_arches = arches if common_arches is None else common_arches & arches
        if not common_arches:
            raise ValueError(f"Plugin and backend architectures do not match: {name}")
    return {"platform": platform, "plugins": modules, "backend": backend, "architecture": arch}


def check_directory(folder, platform, arch=None, manifest=None):
    folder = Path(folder)
    return verify(lambda name: (folder / name).read_bytes(), platform, arch,
                  Path(manifest).read_bytes() if manifest else None)


def check_archive(path, platform, arch=None):
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        manifests = [name for name in names if name == "plugins/plugins.ver" or name.endswith("/plugins/plugins.ver")]
        if len(manifests) != 1:
            raise ValueError("Archive must contain one plugin discovery manifest")
        prefix = manifests[0][:-len("plugins.ver")]
        if prefix.startswith("/") or ".." in PurePosixPath(prefix).parts:
            raise ValueError("Invalid archive plugin root")
        if len(names) != len(set(names)):
            raise ValueError("Duplicate archive entries")
        return verify(lambda name: archive.read(prefix + name), platform, arch)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--plugins", type=Path)
    source.add_argument("--archive", type=Path)
    parser.add_argument("--manifest", type=Path, help="Build-tree manifest, before installation")
    parser.add_argument("--platform", choices=("windows", "linux", "macos"), required=True)
    parser.add_argument("--arch", type=str.lower, choices=("x86", "x64", "arm64"))
    args = parser.parse_args()
    try:
        if args.archive:
            if args.manifest:
                parser.error("--manifest applies only to a build directory")
            result = check_archive(args.archive, args.platform, args.arch)
        else:
            result = check_directory(args.plugins, args.platform, args.arch, args.manifest)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Bundled plugins: {error}\n")
    print(json.dumps(result))


if __name__ == "__main__":
    main()
