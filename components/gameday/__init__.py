# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""gameday: polls ESPN for one team's football game and hands the page
the same fields the Home Assistant blueprint used to push."""

import logging
import re
from pathlib import Path

from esphome import automation
import esphome.codegen as cg
from esphome.components import http_request, light, number, runtime_image, time, web_server_base
from esphome.components.esp32 import add_src_cmake
from esphome.components.http_request.update import HttpRequestUpdate
from esphome.components.panel_layout import PanelLayout
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TIME_ID, CONF_TRIGGER_ID, __version__ as ESPHOME_VERSION
from esphome.core import CORE

_LOGGER = logging.getLogger(__name__)


DEPENDENCIES = ["network", "http_request", "time"]
AUTO_LOAD = ["json", "runtime_image", "select", "socket", "web_server_base"]
CODEOWNERS = ["@bharvey88"]

CONF_HTTP_REQUEST_ID = "http_request_id"
CONF_PANEL_LAYOUT_ID = "panel_layout_id"
# The Brightness and Scroll Speed numbers, for the settings backup (settings_doc.h)
CONF_DISPLAY_ID = "display_id"
CONF_SCROLL_SPEED_ID = "scroll_speed_id"
CONF_ON_UPDATE = "on_update"
CONF_ON_ACTION = "on_action"
# The game events of the game Home Assistant follows (ha_events.h). The
# component sends them to Home Assistant and the webhook itself; these
# triggers are for a build's own YAML: scores, finals, or every event.
CONF_ON_SCORE = "on_score"
CONF_ON_FINAL = "on_final"
CONF_ON_GAME_EVENT = "on_game_event"
# The demo build (firmware/gameday-demo.yaml): a looping scripted game the
# remote and the device page start and stop. Off in release firmware.
CONF_DEMO = "demo"
CONF_BOARD = "board"
# "Follow beta" on the device page (release builds): points the
# update entity at the beta manifest instead of the release one. The demo
# build never updates, so it has none.
CONF_BETA_CHANNEL = "beta_channel"
CONF_UPDATE_ID = "update_id"
CONF_STABLE = "stable"
CONF_BETA = "beta"
# How often the panel checks the manifest on its own. The update entity has
# update_interval: never, and the component starts the first check once the
# boot's reads are done (auto_update.h, update_check_due).
CONF_CHECK_EVERY = "check_every"

gameday_ns = cg.esphome_ns.namespace("gameday")
GamedayComponent = gameday_ns.class_("GamedayComponent", cg.Component)
UpdateFields = gameday_ns.struct("UpdateFields")
UpdateFieldsConstRef = UpdateFields.operator("const").operator("ref")
UpdateTrigger = gameday_ns.class_(
    "UpdateTrigger", automation.Trigger.template(UpdateFieldsConstRef)
)
ActionTrigger = gameday_ns.class_(
    "ActionTrigger", automation.Trigger.template(cg.std_string)
)
HaEventConstRef = (
    cg.global_ns.namespace("espn").struct("HaEvent").operator("const").operator("ref")
)
ScoreTrigger = gameday_ns.class_(
    "ScoreTrigger", automation.Trigger.template(HaEventConstRef)
)
FinalTrigger = gameday_ns.class_(
    "FinalTrigger", automation.Trigger.template(HaEventConstRef)
)
GameEventTrigger = gameday_ns.class_(
    "GameEventTrigger", automation.Trigger.template(HaEventConstRef)
)

COMPONENT_DIR = Path(__file__).resolve().parent

_TZ_RE = re.compile(r'\{"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"\}')


def _timezone_rows():
    text = (COMPONENT_DIR / "timezones.h").read_text(encoding="utf-8")
    text = "\n".join(ln for ln in text.splitlines() if not ln.lstrip().startswith("//"))
    return [(name, posix) for name, posix, _iana in _TZ_RE.findall(text)]


def timezone_options():
    opts = [name for name, _posix in _timezone_rows()]
    if not opts:
        raise cv.Invalid("timezones.h has no entries")
    return opts


def _parsed_timezone_rows():
    # Each row's comment names the zone and the POSIX string it was made from,
    # so a changed string is caught as well as an added or removed zone.
    text = (COMPONENT_DIR / "timezones_parsed.h").read_text(encoding="utf-8")
    return re.findall(r"^\s*\{-?\d+, -?\d+, \{.*//\s*([^:]+): (\S+)\s*$", text, re.M)


def _esphome_at_least(year, month):
    m = re.match(r"(\d+)\.(\d+)", ESPHOME_VERSION)
    return bool(m) and (int(m.group(1)), int(m.group(2))) >= (year, month)


def _not_demo_and_beta(config):
    if CONF_BETA_CHANNEL in config and config[CONF_DEMO]:
        raise cv.Invalid("the demo build never updates itself; remove beta_channel")
    return config


CONFIG_SCHEMA = cv.All(cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(GamedayComponent),
        cv.GenerateID(CONF_HTTP_REQUEST_ID): cv.use_id(
            http_request.HttpRequestComponent
        ),
        cv.GenerateID(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
        cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(
            web_server_base.WebServerBase
        ),
        cv.Optional(CONF_PANEL_LAYOUT_ID): cv.use_id(PanelLayout),
        cv.Optional(CONF_DISPLAY_ID): cv.use_id(light.LightState),
        cv.Optional(CONF_SCROLL_SPEED_ID): cv.use_id(number.Number),
        cv.Optional(CONF_DEMO, default=False): cv.boolean,
        # The controller the build is for, the state's "board" (waveshare or
        # moonhub75).
        cv.Optional(CONF_BOARD, default=""): cv.string,
        cv.Optional(CONF_BETA_CHANNEL): cv.Schema(
            {
                cv.Required(CONF_UPDATE_ID): cv.use_id(HttpRequestUpdate),
                cv.Required(CONF_STABLE): cv.url,
                cv.Required(CONF_BETA): cv.url,
                cv.Optional(
                    CONF_CHECK_EVERY, default="6h"
                ): cv.positive_time_period_milliseconds,
            }
        ),
        cv.Optional(CONF_ON_UPDATE): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(UpdateTrigger)}
        ),
        cv.Optional(CONF_ON_ACTION): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ActionTrigger)}
        ),
        cv.Optional(CONF_ON_SCORE): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ScoreTrigger)}
        ),
        cv.Optional(CONF_ON_GAME_EVENT): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(GameEventTrigger)}
        ),
        cv.Optional(CONF_ON_FINAL): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(FinalTrigger)}
        ),
    }
).extend(cv.COMPONENT_SCHEMA), _not_demo_and_beta)
# Team up's socket (team_up.cpp) isn't counted with socket.consume_sockets():
# each one counted takes 32 bytes of static internal RAM. It is only open on
# Wi-Fi, and the captive portal's four, which are counted, are only in use
# while the panel's hotspot is up.


def _literals_beside_code():
    """Compile the firmware's own sources with -mtext-section-literals.

    An Xtensa l32r load reaches back at most 256 KB. Without the flag each
    function's literal pool is a section of its own, and the linker places
    a pool used by two functions in front of the first one. gameday.cpp
    builds to about 480 KB of code, so the second user can end up more than
    256 KB away. The link then fails with "l32r: literal target out of
    range" on whichever change moves them. The flag keeps each pool inside
    its function's text section. It covers ESPHome's src library (our
    components, ESPHome's and main.cpp), not ESP-IDF.
    """
    if not CORE.using_toolchain_esp_idf:
        _LOGGER.warning("gameday: not the ESP-IDF toolchain, so literal pools stay in their own sections")
        return
    add_src_cmake("target_compile_options(${COMPONENT_LIB} PRIVATE -mtext-section-literals)\n")


def _own_pngle():
    """Build with the copy of the PNG decoder in pngle/ (see its README.md).

    ESPHome 2026.12's runtime_image asks for kikuchan98/pngle 1.1.0 from the
    registry, which can write past an array on a crafted picture. A library
    with a repository wins over the same one without, whichever is added first.
    """
    cg.add_library("kikuchan98/pngle", None, (COMPONENT_DIR / "pngle").as_uri())


def _inline_like_gameday_cpp():
    """Hold back inlining in game_events.cpp as in gameday.cpp, where its code was.

    Past large-unit-insns GCC stops inlining that makes a file's code grow,
    and gameday.cpp is far past it. A small file isn't: the same functions
    built to about 16 KB more there (xtensa GCC 15.2 in ESP-IDF 6.1.1, -O2).
    ESPHome's precompiled header (2026.12) brings its own optimization
    settings and GCC drops these two for them, so this file goes without it.
    """
    if not CORE.using_toolchain_esp_idf:
        return
    add_src_cmake(
        "set_source_files_properties(\"${CMAKE_CURRENT_SOURCE_DIR}/esphome/components/gameday/game_events.cpp\""
        ' PROPERTIES SKIP_PRECOMPILE_HEADERS ON'
        ' COMPILE_OPTIONS "--param=large-unit-insns=0;--param=inline-unit-growth=0")\n'
    )


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    if _parsed_timezone_rows() != _timezone_rows():
        raise cv.Invalid(
            "timezones_parsed.h is out of date; run scripts/build_timezones.py"
        )
    if _esphome_at_least(2026, 9):
        # 2026.9 removed RealTimeClock::set_timezone and the on-device POSIX
        # parser; the clock takes a pre-parsed struct instead.
        cg.add_define("GAMEDAY_TZ_PARSED")
    if config[CONF_DEMO]:
        cg.add_define("GAMEDAY_DEMO")
    if CONF_BETA_CHANNEL in config:
        conf = config[CONF_BETA_CHANNEL]
        cg.add_define("GAMEDAY_BETA_CHANNEL")
        cg.add(
            var.set_beta_channel(
                await cg.get_variable(conf[CONF_UPDATE_ID]),
                conf[CONF_STABLE],
                conf[CONF_BETA],
                conf[CONF_CHECK_EVERY],
            )
        )
    # web_stack.cpp raises the web server task's stack above ESPHome's fixed size.
    cg.add_build_flag("-Wl,--wrap=httpd_start")
    # cert_trust.cpp decides what happens with a server the panel can't verify.
    cg.add_build_flag("-Wl,--wrap=esp_crt_bundle_attach")
    # Every release since the first fireworks has been built with NDEBUG: the
    # fireworks component set it for its physics library, and it reaches all
    # of ESP-IDF, so assert() in FreeRTOS, the ring buffers and the queues
    # compiled out. The celebrations replaced that component; this keeps the
    # build as it was (about 2.4 KB of IRAM and 1.5 KB of DRAM otherwise).
    cg.add_build_flag("-DNDEBUG=1")
    _literals_beside_code()
    _inline_like_gameday_cpp()
    runtime_image.enable_format("PNG")  # logo_cache.cpp decodes ESPN's PNG logos
    _own_pngle()
    cg.add(var.set_http(await cg.get_variable(config[CONF_HTTP_REQUEST_ID])))
    cg.add(var.set_board(config[CONF_BOARD]))
    cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))
    cg.add(
        var.set_web_server_base(
            await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
        )
    )
    if CONF_PANEL_LAYOUT_ID in config:
        cg.add(
            var.set_panel_layout(await cg.get_variable(config[CONF_PANEL_LAYOUT_ID]))
        )
    if CONF_DISPLAY_ID in config:
        cg.add(var.set_display_light(await cg.get_variable(config[CONF_DISPLAY_ID])))
    if CONF_SCROLL_SPEED_ID in config:
        cg.add(var.set_scroll_number(await cg.get_variable(config[CONF_SCROLL_SPEED_ID])))
    for conf in config.get(CONF_ON_UPDATE, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger, [(UpdateFieldsConstRef, "x")], conf
        )
    for conf in config.get(CONF_ON_ACTION, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trigger, [(cg.std_string, "x")], conf)
    for key in (CONF_ON_SCORE, CONF_ON_FINAL, CONF_ON_GAME_EVENT):
        for conf in config.get(key, []):
            trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
            await automation.build_automation(trigger, [(HaEventConstRef, "x")], conf)
