"""RadioHead CAN Bus component for ESPHome.

Emulates the ESPHome `canbus` component API over any RadioHead transport
driver. This allows CAN-style message passing (with 11/29-bit IDs) over
LoRa, ESP-NOW, Serial, etc.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@Genymus"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHCanBusComponent = radiohead_ns.class_("RHCanBusComponent", cg.Component)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_CAN_ID = "can_id"
CONF_EXTENDED_ID = "use_extended_id"
CONF_BIT_RATE = "bit_rate"

RHComponent = radiohead_ns.class_("RHComponent")

BITRATE_OPTIONS = {
    "1mbps": 1000000,
    "800kbps": 800000,
    "500kbps": 500000,
    "250kbps": 250000,
    "125kbps": 125000,
    "100kbps": 100000,
    "50kbps": 50000,
    "25kbps": 25000,
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHCanBusComponent),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_CAN_ID, default=0): cv.hex_int,
        cv.Optional(CONF_EXTENDED_ID, default=False): cv.boolean,
        cv.Optional(CONF_BIT_RATE, default="250kbps"): cv.enum(BITRATE_OPTIONS),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(var.set_rh_component(rh))
    cg.add(var.set_can_id(config[CONF_CAN_ID]))
    cg.add(var.set_extended_id(config[CONF_EXTENDED_ID]))
    cg.add(var.set_bit_rate(config[CONF_BIT_RATE]))
