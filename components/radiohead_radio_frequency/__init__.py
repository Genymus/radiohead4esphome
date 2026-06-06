"""RadioHead Radio Frequency component for ESPHome.

Emulates the ESPHome `radio_frequency` component (transmit/receive raw
RF signals) over any RadioHead transport driver.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_FREQUENCY

CODEOWNERS = ["@Genymus"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHRadioFrequencyComponent = radiohead_ns.class_(
    "RHRadioFrequencyComponent", cg.Component
)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_PROTOCOL = "protocol"

RHComponent = radiohead_ns.class_("RHComponent")

PROTOCOL_OPTIONS = {
    "raw": 0,
    "rc_switch": 1,
    "x10": 2,
    "abi_sensor": 3,
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHRadioFrequencyComponent),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_PROTOCOL, default="raw"): cv.enum(PROTOCOL_OPTIONS),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(var.set_rh_component(rh))
    cg.add(var.set_protocol(config[CONF_PROTOCOL]))
