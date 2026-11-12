# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build ZIP's frozen version-5 SFX data package from its actual x86 stubs."""
import argparse
from pathlib import Path
import re
import struct
import zlib


def deflated(data):
    stream = zlib.compressobj(9, zlib.DEFLATED, -15)
    return stream.compress(data) + stream.flush()


def make_package(small, big, source):
    # These source text files are legacy encoded byte-format inputs. Decoding
    # and re-encoding them would change the self-extractor's on-disk protocol.
    texts = re.findall(rb'"([^\"]*)"', source)
    if len(texts) != 6:
        raise ValueError("Expected six SFX text fields")
    language = int(source[:2], 16)
    if not all(data[:2] == b"MZ" and len(data) <= 65536 for data in (small, big)):
        raise ValueError("SFX executables must fit the frozen 64 KiB format limit")
    text = b"".join(texts)
    blocks = [deflated(data) for data in (text, small, big)]
    values = [0x01584654, 5, 5, language, *map(len, texts), len(blocks[0]),
              76 + len(blocks[0]), len(blocks[1]), zlib.crc32(small),
              76 + len(blocks[0]) + len(blocks[1]), len(blocks[2]),
              zlib.crc32(big), zlib.crc32(text)]
    header = struct.pack("<18I", *values)
    return header + struct.pack("<I", zlib.crc32(header)) + b"".join(blocks)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("small", "big", "texts", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    package = make_package(args.small.read_bytes(), args.big.read_bytes(), args.texts.read_bytes())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary = args.output.with_suffix(args.output.suffix + ".tmp")
    try:
        temporary.write_bytes(package)
        temporary.replace(args.output)
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    main()
