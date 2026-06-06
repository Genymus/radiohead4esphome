"""RadioHead ESP-NOW transport driver for ESPHome (ESP32 family only)."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_CHANNEL
from esphome.components.esp32 import add_idf_component

CODEOWNERS = ["@Genymus"]
DEPENDENCIES = ["esp32"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHEspNowDriver = radiohead_ns.class_("RHEspNowDriver", cg.Component)

CONF_RADIOHEAD_ID = "radiohead_id"
RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHEspNowDriver),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_CHANNEL, default=1): cv.int_range(min=1, max=13),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_channel(config[CONF_CHANNEL]))

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_driver(var))
