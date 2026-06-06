"""RadioHead base component for ESPHome.

Provides the core driver interface and manager used by all transport-specific
sub-components (radiohead_serial, radiohead_espnow, radiohead_sx127x, …).
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = ["@Genymus"]
MULTI_CONF = False

radiohead_ns = cg.esphome_ns.namespace("radiohead")

RHComponent = radiohead_ns.class_("RHComponent", cg.Component)

CONF_NODE_ADDRESS = "node_address"
CONF_NETWORK_ID = "network_id"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHComponent),
        cv.Optional(CONF_NODE_ADDRESS, default=1): cv.int_range(min=1, max=254),
        cv.Optional(CONF_NETWORK_ID, default=100): cv.int_range(min=0, max=255),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_node_address(config[CONF_NODE_ADDRESS]))
    cg.add(var.set_network_id(config[CONF_NETWORK_ID]))
