# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""storage: mounts the flash map's LittleFS area at /storage at boot, so any
feature can keep files there in a folder of its own (storage.h).

Only boards whose map has the area declare it (firmware/controllers/
waveshare.yaml with firmware/partitions-waveshare.csv). A panel still on an
older map runs the same build and reports the area absent."""

import esphome.codegen as cg
from esphome.components.esp32 import add_idf_component, add_idf_sdkconfig_option, require_vfs_dir
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@bharvey88"]
DEPENDENCIES = ["esp32"]

storage_ns = cg.esphome_ns.namespace("storage")
StorageComponent = storage_ns.class_("StorageComponent", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(StorageComponent),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    # Code that keeps files builds that part only when this is set (storage.h).
    cg.add_define("USE_STORAGE")
    # ESPHome builds in no file system; LittleFS comes from the IDF component
    # registry. 1.20.3, not the 1.20.1 ESP-IDF 5.5's own example uses: 1.20.1
    # calls time() without including time.h, which ESP-IDF 6.1.1 (ESPHome
    # 2026.12.0b4) refuses to build (esp_littlefs.c:2403).
    add_idf_component(name="joltwallet/littlefs", ref="1.20.3")
    # Its caches and file handles in PSRAM, not internal RAM.
    add_idf_sdkconfig_option("CONFIG_LITTLEFS_MALLOC_STRATEGY_SPIRAM", True)
    # ESPHome 2026.11.3 turns CONFIG_VFS_SUPPORT_DIR off unless a component
    # asks for it, and in ESP-IDF 5.5 that option carries stat, unlink, rename
    # and mkdir as well as opendir. Without it every rename of an upload
    # failed with ENOSYS (errno 88), seen on a Waveshare panel on 12/14.
    require_vfs_dir()
