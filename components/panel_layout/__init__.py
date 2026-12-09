# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""panel_layout: picks the HUB75 screen shape at boot from a saved preference,
so one firmware serves a single 64x64 panel, two or four side by side, and
two rows of two."""

import esphome.codegen as cg
from esphome.components.hub75 import display as hub75_display
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@bharvey88"]

CONF_DISPLAY_ID = "display_id"
CONF_DEFAULT_COLS = "default_cols"
CONF_MAX_COLS = "max_cols"
CONF_MAX_ROWS = "max_rows"
CONF_GRID_START = "grid_start"

panel_layout_ns = cg.esphome_ns.namespace("panel_layout")
PanelLayout = panel_layout_ns.class_("PanelLayout", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(PanelLayout),
        cv.Required(CONF_DISPLAY_ID): cv.use_id(hub75_display.HUB75Display),
        cv.Optional(CONF_DEFAULT_COLS, default=1): cv.int_range(min=1, max=8),
        cv.Optional(CONF_MAX_COLS, default=2): cv.int_range(min=1, max=8),
        cv.Optional(CONF_MAX_ROWS, default=1): cv.int_range(min=1, max=2),
        # The corner the chain starts in on two rows, by the hub75 component's
        # serpentine layout names. The saved serpentine setting picks that
        # layout or its zigzag twin (every row the same way up) at boot.
        cv.Optional(CONF_GRID_START, default="TOP_LEFT_DOWN"): cv.enum(
            {k: v for k, v in hub75_display.PANEL_LAYOUTS.items() if k != "HORIZONTAL" and not k.endswith("_ZIGZAG")},
            upper=True,
        ),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_display(await cg.get_variable(config[CONF_DISPLAY_ID])))
    cg.add(var.set_default_cols(config[CONF_DEFAULT_COLS]))
    cg.add(var.set_max_cols(config[CONF_MAX_COLS]))
    cg.add(var.set_max_rows(config[CONF_MAX_ROWS]))
    cg.add(var.set_grid_start(config[CONF_GRID_START]))
