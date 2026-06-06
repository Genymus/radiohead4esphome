"""RadioHead Packet Transport component for ESPHome.

Emulates the ESPHome `packet_transport` component API over any RadioHead
transport driver. This allows the same YAML structure (providers, sensors,
binary sensors) to work transparently over LoRa, ESP-NOW, Serial, etc.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@Genymus"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHPacketTransportComponent = radiohead_ns.class_(
    "RHPacketTransportComponent", cg.Component
)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_ROLLING_CODE_ENABLE = "rolling_code_enable"
CONF_ENCRYPTION_KEY = "encryption_key"
CONF_PING_INTERVAL = "ping_interval"

RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHPacketTransportComponent),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_ROLLING_CODE_ENABLE, default=False): cv.boolean,
        cv.Optional(CONF_PING_INTERVAL, default="60s"): cv.positive_time_period_milliseconds,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(var.set_rh_component(rh))
    cg.add(var.set_rolling_code_enable(config[CONF_ROLLING_CODE_ENABLE]))
    cg.add(var.set_ping_interval(config[CONF_PING_INTERVAL]))
