# SPDX-License-Identifier: GPL-3.0-or-later
"""Setup over the display's own Wi-Fi and over USB, see parts/portal.h and parts/usb.h. Switches on what ESPHome leaves out by default."""
import esphome.config_validation as cv
from esphome.components import logger
from esphome.components.esp32 import add_idf_sdkconfig_option, include_builtin_idf_component

DEPENDENCIES = ["logger", "wifi", "mqtt", "lvgl"]
CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    include_builtin_idf_component("esp_http_server")
    add_idf_sdkconfig_option("CONFIG_ESP_WIFI_SOFTAP_SUPPORT", True)
    add_idf_sdkconfig_option("CONFIG_LWIP_DHCPS", True)
    # Receive buffer of the USB port. The default of 65 bytes loses data while the display is busy, see parts/usb.h
    logger.request_console(4096)
