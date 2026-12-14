# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""flash_map: a one-time build that moves a panel to another flash map over
Wi-Fi. It carries the target partition table, and once the panel has booted
well it rewrites the table in flash through ESPHome's own partition-table
OTA code (allow_partition_access), then restarts. GET /flashmap reports the
map, the running slot and the last move's steps."""

import hashlib
from pathlib import Path
import struct

import esphome.codegen as cg
from esphome.components import web_server_base
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.core import CORE

CODEOWNERS = ["@bharvey88"]
DEPENDENCIES = ["esp32", "ota"]
AUTO_LOAD = ["web_server_base"]

CONF_TABLE = "table"
CONF_MOVE_AFTER = "move_after"
CONF_AUTO_MOVE = "auto_move"

flash_map_ns = cg.esphome_ns.namespace("flash_map")
FlashMap = flash_map_ns.class_("FlashMap", cg.Component)

# ESP-IDF's partition table format (components/partition_table/gen_esp32part.py):
# 32-byte entries, then an MD5 entry over the entries, padded with 0xFF.
TABLE_MAX_LEN = 0xC00
ENTRY_MAGIC = b"\xaa\x50"
MD5_ENTRY = b"\xeb\xeb" + b"\xff" * 14
TYPES = {"app": 0x00, "data": 0x01}
APP_SUBTYPES = {"factory": 0x00, "test": 0x20}
APP_SUBTYPES.update({f"ota_{n}": 0x10 + n for n in range(16)})
DATA_SUBTYPES = {
    "ota": 0x00,
    "phy": 0x01,
    "nvs": 0x02,
    "coredump": 0x03,
    "nvs_keys": 0x04,
    "efuse": 0x05,
    "undefined": 0x06,
    "esphttpd": 0x80,
    "fat": 0x81,
    "spiffs": 0x82,
    "littlefs": 0x83,
}


def _number(text: str, what: str) -> int:
    t = text.strip().lower()
    mult = 1
    if t.endswith("k"):
        mult, t = 1024, t[:-1]
    elif t.endswith("m"):
        mult, t = 1024 * 1024, t[:-1]
    try:
        return int(t, 0) * mult
    except ValueError as e:
        raise cv.Invalid(f"{what}: '{text}' is not a number") from e


def table_from_csv(text: str) -> bytes:
    """The binary table for a CSV with every offset written out. The build
    of the target map must use the same CSV, so the two tables match byte
    for byte; offsets are required so nothing depends on auto-placement."""
    out = b""
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        cols = [c.strip() for c in line.split(",")]
        if len(cols) < 5:
            raise cv.Invalid(f"table line {lineno}: needs name, type, subtype, offset, size")
        name, ptype, subtype, offset, size = cols[:5]
        if ptype not in TYPES:
            raise cv.Invalid(f"table line {lineno}: type '{ptype}'")
        subtypes = APP_SUBTYPES if ptype == "app" else DATA_SUBTYPES
        if subtype in subtypes:
            sub = subtypes[subtype]
        else:
            sub = _number(subtype, f"table line {lineno} subtype")
        if not offset:
            raise cv.Invalid(f"table line {lineno}: '{name}' needs an offset")
        if len(name.encode()) > 16:
            raise cv.Invalid(f"table line {lineno}: name '{name}' is over 16 bytes")
        out += struct.pack(
            "<2sBBLL16sL",
            ENTRY_MAGIC,
            TYPES[ptype],
            sub,
            _number(offset, f"table line {lineno} offset"),
            _number(size, f"table line {lineno} size"),
            name.encode(),
            0,
        )
    out += MD5_ENTRY + hashlib.md5(out).digest()
    if len(out) > TABLE_MAX_LEN:
        raise cv.Invalid("table has too many entries")
    return out + b"\xff" * (TABLE_MAX_LEN - len(out))


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(FlashMap),
        cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(
            web_server_base.WebServerBase
        ),
        # The target map's CSV, relative to the YAML: the same file the
        # target build names under esp32: partitions:.
        cv.Required(CONF_TABLE): cv.file_,
        # How long the panel runs well before it moves. ESPHome's safe mode
        # marks the boot good after a minute; the move waits for that too.
        cv.Optional(
            CONF_MOVE_AFTER, default="90s"
        ): cv.positive_time_period_milliseconds,
        # Off: only report the map; POST /flashmap?move=1 starts it.
        cv.Optional(CONF_AUTO_MOVE, default=True): cv.boolean,
    }
).extend(cv.COMPONENT_SCHEMA)


def _needs_partition_access(config):
    for item in fv.full_config.get().get("ota", []):
        if item.get("platform") == "esphome" and item.get("allow_partition_access"):
            return config
    raise cv.Invalid(
        "flash_map writes the partition table through the esphome OTA platform; "
        "set allow_partition_access: true on it"
    )


FINAL_VALIDATE_SCHEMA = _needs_partition_access


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(
        var.set_web_server_base(
            await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
        )
    )
    table = table_from_csv(Path(CORE.relative_config_path(config[CONF_TABLE])).read_text())
    arr = ", ".join(f"0x{b:02x}" for b in table)
    cg.add_global(
        cg.RawStatement(
            f"static const uint8_t FLASH_MAP_TABLE[{len(table)}] = {{{arr}}};"
        )
    )
    cg.add(var.set_table(cg.RawExpression("FLASH_MAP_TABLE")))
    cg.add(var.set_move_after(config[CONF_MOVE_AFTER]))
    cg.add(var.set_auto_move(config[CONF_AUTO_MOVE]))
