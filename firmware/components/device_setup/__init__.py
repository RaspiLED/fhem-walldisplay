# SPDX-License-Identifier: GPL-3.0-or-later
"""Setup over the display's own Wi-Fi, see parts/portal.h. Switches on what ESPHome leaves out by default."""
import esphome.config_validation as cv
from esphome.components.esp32 import add_idf_sdkconfig_option, include_builtin_idf_component

DEPENDENCIES = ["wifi", "mqtt", "lvgl"]
CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    include_builtin_idf_component("esp_http_server")
    add_idf_sdkconfig_option("CONFIG_ESP_WIFI_SOFTAP_SUPPORT", True)
    add_idf_sdkconfig_option("CONFIG_LWIP_DHCPS", True)
