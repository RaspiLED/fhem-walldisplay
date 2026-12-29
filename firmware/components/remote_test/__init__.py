# SPDX-License-Identifier: GPL-3.0-or-later
"""Optional test access for the wall display. Off by default, see parts/remote_test.h."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components.esp32 import include_builtin_idf_component
from esphome.const import CONF_PORT

DEPENDENCIES = ["wifi", "lvgl"]
AUTO_LOAD = ["hmac_sha256"]
CONF_ENABLED = "enabled"


CONFIG_SCHEMA = cv.Schema(
    {
        cv.Optional(CONF_ENABLED, default=False): cv.boolean,
        cv.Optional(CONF_PORT, default=8080): cv.port,
    }
)


async def to_code(config):
    if not config[CONF_ENABLED]:
        return
    include_builtin_idf_component("esp_http_server")
    cg.add_define("USE_REMOTE_TEST")
    cg.add_define("REMOTE_TEST_PORT", config[CONF_PORT])
