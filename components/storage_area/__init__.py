# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""storage_area: mounts the flash map's LittleFS area at /storage at boot, so any
feature can keep files there in a folder of its own (storage.h).

Only boards whose map has the area declare it (firmware/controllers/
waveshare.yaml with firmware/partitions-waveshare.csv). A panel still on an
older map runs the same build, and moves itself to this build's map
(storage_move.cpp)."""

import hashlib
from pathlib import Path
import struct

import esphome.codegen as cg
from esphome.components.esp32 import add_idf_component, add_idf_sdkconfig_option, require_vfs_dir
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.core import CORE

CODEOWNERS = ["@bharvey88"]
DEPENDENCIES = ["esp32", "ota"]

storage_area_ns = cg.esphome_ns.namespace("storage_area")
StorageComponent = storage_area_ns.class_("StorageComponent", cg.Component)

# ESP-IDF's binary partition table (components/partition_table/gen_esp32part.py).
TABLE_BYTES = 0xC00
SUBTYPES = {
    "app": {"ota_0": 0x10, "ota_1": 0x11},
    "data": {"ota": 0x00, "phy": 0x01, "nvs": 0x02, "littlefs": 0x83},
}


def table_from_csv(text):
    """The table ESP-IDF builds from this CSV, byte for byte: 32-byte entries,
    their MD5, then 0xFF. Offsets have to be written out."""
    out = b""
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        cols = [c.strip() for c in line.split(",")]
        try:
            name, kind, subtype, offset, size = cols[:5]
            out += struct.pack(
                "<2sBBLL16sL",
                b"\xaa\x50",
                {"app": 0, "data": 1}[kind],
                SUBTYPES[kind][subtype],
                int(offset, 0),
                int(size, 0),
                name.encode(),
                0,
            )
        except (KeyError, ValueError) as err:
            raise cv.Invalid(f"storage_area can't read this partition line: {line}") from err
    out += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(out).digest()
    if len(out) > TABLE_BYTES:
        raise cv.Invalid("storage_area: the partition table has too many lines")
    return out.ljust(TABLE_BYTES, b"\xff")


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(StorageComponent),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    # The map this build is made with, for a panel still on the older one.
    partitions = (CORE.config.get("esp32") or {}).get("partitions")
    if not isinstance(partitions, (str, Path)):
        raise cv.Invalid("storage_area needs esp32: partitions: to name a CSV file")
    table = table_from_csv(Path(CORE.relative_config_path(partitions)).read_text(encoding="utf-8"))
    values = ", ".join(str(b) for b in table)
    cg.add_global(cg.RawStatement(f"static const uint8_t STORAGE_AREA_TABLE[{len(table)}] = {{{values}}};"))
    cg.add(var.set_table(cg.RawExpression("STORAGE_AREA_TABLE")))
    # Code that keeps files builds that part only when this is set (storage.h).
    cg.add_define("USE_STORAGE_AREA")
    # ESPHome builds in no file system; LittleFS comes from the IDF component
    # registry. 1.20.3, not the 1.20.1 ESP-IDF 5.5's own example uses: 1.20.1
    # calls time() without including time.h, which ESP-IDF 6.1.1 (ESPHome
    # 2026.12.0b4) refuses to build (esp_littlefs.c:2403).
    add_idf_component(name="joltwallet/littlefs", ref="1.20.3")
    # Its caches and file handles in internal RAM: about 1.2 KB while the area
    # is mounted and 512 B more for each open file. The flash driver can't
    # read into PSRAM or write from it, so with them in PSRAM every flash read
    # took and freed a bounce buffer in internal RAM, and writes went 32 bytes
    # at a time. On a Waveshare panel with a near-full area (ESP-IDF 5.5.6,
    # littlefs 1.20.3, 12/16), setup with 190 pictures took 2.7 s that way
    # and 1.3 s this way, and a 480 KB upload 11 to 24 s against 7 to 8 s.
    add_idf_sdkconfig_option("CONFIG_LITTLEFS_MALLOC_STRATEGY_INTERNAL", True)
    # No modified time on files: nothing here reads it, and keeping it made
    # every stat look the file up twice. Same bench: setup with 190 pictures
    # took 1.8 s without it on its own, and 0.8 s with the line above.
    add_idf_sdkconfig_option("CONFIG_LITTLEFS_USE_MTIME", False)
    # ESPHome 2026.11.3 turns CONFIG_VFS_SUPPORT_DIR off unless a component
    # asks for it, and in ESP-IDF 5.5 that option carries stat, unlink, rename
    # and mkdir as well as opendir. Without it every rename of an upload
    # failed with ENOSYS (errno 88), seen on a Waveshare panel on 12/14.
    require_vfs_dir()
