"""RadioHead Serial (UART) transport driver for ESPHome."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import uart
from esphome.const import CONF_ID

CODEOWNERS = ["@Genymus"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHSerialDriver = radiohead_ns.class_("RHSerialDriver", cg.Component)

CONF_RADIOHEAD_ID = "radiohead_id"
RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHSerialDriver),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
    }
).extend(uart.UART_DEVICE_SCHEMA).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_driver(var))
