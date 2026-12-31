"""A touch that is never pressed, for boards without one. The pages need a touch in the configuration."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import touchscreen
from esphome.const import CONF_ID

NoTouch = cg.esphome_ns.namespace("no_touch").class_("NoTouch", touchscreen.Touchscreen)

CONFIG_SCHEMA = touchscreen.TOUCHSCREEN_SCHEMA.extend({cv.GenerateID(): cv.declare_id(NoTouch)})


async def to_code(config):
    await touchscreen.register_touchscreen(cg.new_Pvariable(config[CONF_ID]), config)
