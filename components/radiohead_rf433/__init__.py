"""RadioHead RF433 (generic OOK/ASK) transport driver for ESPHome."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.const import CONF_ID, CONF_FREQUENCY

CODEOWNERS = ["@Genymus"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHRF433Driver = radiohead_ns.class_("RHRF433Driver", cg.Component)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_TX_PIN = "tx_pin"
CONF_RX_PIN = "rx_pin"
CONF_BIT_RATE = "bit_rate"

RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHRF433Driver),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_TX_PIN): pins.internal_gpio_output_pin_schema,
        cv.Optional(CONF_RX_PIN): pins.gpio_input_pin_schema,
        cv.Optional(CONF_FREQUENCY, default=433.92): cv.float_range(min=300.0, max=928.0),
        cv.Optional(CONF_BIT_RATE, default=2000): cv.int_range(min=100, max=115200),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    cg.add(var.set_frequency(config[CONF_FREQUENCY]))
    cg.add(var.set_bit_rate(config[CONF_BIT_RATE]))

    if CONF_TX_PIN in config:
        tx_pin = await cg.gpio_pin_expression(config[CONF_TX_PIN])
        cg.add(var.set_tx_pin(tx_pin))

    if CONF_RX_PIN in config:
        rx_pin = await cg.gpio_pin_expression(config[CONF_RX_PIN])
        cg.add(var.set_rx_pin(rx_pin))

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_driver(var))
