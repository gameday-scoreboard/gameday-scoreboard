# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""The partition table as ESP-IDF builds it, from its CSV.

A panel on the older flash map writes these bytes over its own table
(storage_move.cpp), so they have to be the ones a factory image carries. No
ESPHome import, so CI can compare them with the build's own table:

  python3 components/storage_area/table.py <partitions CSV> <partition-table.bin>
"""

import hashlib
from pathlib import Path
import struct
import sys

# ESP-IDF's components/partition_table/gen_esp32part.py.
TABLE_BYTES = 0xC00
NAME_BYTES = 16
TYPES = {"app": 0, "data": 1}
SUBTYPES = {
    "app": {"ota_0": 0x10, "ota_1": 0x11},
    "data": {"ota": 0x00, "phy": 0x01, "nvs": 0x02, "littlefs": 0x83},
}


def table_from_csv(text):
    """32-byte entries, their MD5, then 0xFF. Offsets have to be written out.
    Raises ValueError for a line it can't read."""
    out = b""
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        try:
            name, kind, subtype, offset, size = [c.strip() for c in line.split(",")][:5]
            if len(name.encode()) > NAME_BYTES:
                raise ValueError("the name is too long")
            out += struct.pack(
                "<2sBBLL16sL",
                b"\xaa\x50",
                TYPES[kind],
                SUBTYPES[kind][subtype],
                int(offset, 0),
                int(size, 0),
                name.encode(),
                0,
            )
        except (KeyError, ValueError, struct.error) as err:
            raise ValueError(f"can't read this partition line: {line}") from err
    out += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(out).digest()
    if len(out) > TABLE_BYTES:
        raise ValueError("the partition table has too many lines")
    return out.ljust(TABLE_BYTES, b"\xff")


def main(csv, built):
    ours = table_from_csv(Path(csv).read_text(encoding="utf-8"))
    theirs = Path(built).read_bytes()
    if ours != theirs:
        at = next((i for i, (a, b) in enumerate(zip(ours, theirs)) if a != b), min(len(ours), len(theirs)))
        print(f"The table from {csv} isn't the one ESP-IDF built: they differ at byte {at}", file=sys.stderr)
        return 1
    print(f"The table from {csv} is the one ESP-IDF built, all {len(ours)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
