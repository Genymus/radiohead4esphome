"""RadioHead Modbus component for ESPHome.

Emulates the ESPHome `modbus_controller` component API over any RadioHead
transport driver. Implements Modbus RTU framing over the radio link.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_ADDRESS

CODEOWNERS = ["@Genymus"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHModbusComponent = radiohead_ns.class_("RHModbusComponent", cg.Component)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_SLAVE_ADDRESS = "slave_address"
CONF_TIMEOUT = "timeout"
CONF_MAX_REGISTERS = "max_registers"
CONF_IS_MASTER = "is_master"

RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHModbusComponent),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_SLAVE_ADDRESS, default=1): cv.int_range(min=1, max=247),
        cv.Optional(CONF_IS_MASTER, default=True): cv.boolean,
        cv.Optional(CONF_TIMEOUT, default="1s"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_MAX_REGISTERS, default=32): cv.int_range(min=1, max=125),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(var.set_rh_component(rh))
    cg.add(var.set_slave_address(config[CONF_SLAVE_ADDRESS]))
    cg.add(var.set_is_master(config[CONF_IS_MASTER]))
    cg.add(var.set_timeout_ms(config[CONF_TIMEOUT]))
    cg.add(var.set_max_registers(config[CONF_MAX_REGISTERS]))
