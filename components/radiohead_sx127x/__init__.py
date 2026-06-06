"""RadioHead SX127x (LoRa) transport driver for ESPHome."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import spi
from esphome import pins
from esphome.const import CONF_ID, CONF_FREQUENCY

CODEOWNERS = ["@Genymus"]
DEPENDENCIES = ["spi"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHSX127xDriver = radiohead_ns.class_("RHSX127xDriver", cg.Component, spi.SPIDevice)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_RESET_PIN = "reset_pin"
CONF_IRQ_PIN = "irq_pin"
CONF_TX_POWER = "tx_power"
CONF_SPREADING_FACTOR = "spreading_factor"
CONF_BANDWIDTH = "bandwidth"
CONF_CODING_RATE = "coding_rate"
CONF_PREAMBLE_LENGTH = "preamble_length"
CONF_SYNC_WORD = "sync_word"
CONF_CRC_ENABLE = "crc_enable"

RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(RHSX127xDriver),
            cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
            cv.Optional(CONF_RESET_PIN): cv.All(pins.internal_gpio_output_pin_schema),
            cv.Optional(CONF_IRQ_PIN): cv.All(pins.gpio_input_pin_schema),
            cv.Optional(CONF_FREQUENCY, default=434.0): cv.float_range(min=137.0, max=1020.0),
            cv.Optional(CONF_TX_POWER, default=13): cv.int_range(min=2, max=20),
            cv.Optional(CONF_SPREADING_FACTOR, default=7): cv.int_range(min=6, max=12),
            cv.Optional(CONF_BANDWIDTH, default=125): cv.one_of(
                7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125.0, 250.0, 500.0
            ),
            cv.Optional(CONF_CODING_RATE, default=5): cv.int_range(min=5, max=8),
            cv.Optional(CONF_PREAMBLE_LENGTH, default=8): cv.int_range(min=6, max=65535),
            cv.Optional(CONF_SYNC_WORD, default=0x12): cv.hex_uint8_t,
            cv.Optional(CONF_CRC_ENABLE, default=True): cv.boolean,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(spi.spi_device_schema(cs_pin_required=True))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await spi.register_spi_device(var, config)

    cg.add(var.set_frequency(config[CONF_FREQUENCY]))
    cg.add(var.set_tx_power(config[CONF_TX_POWER]))
    cg.add(var.set_spreading_factor(config[CONF_SPREADING_FACTOR]))
    cg.add(var.set_bandwidth(config[CONF_BANDWIDTH]))
    cg.add(var.set_coding_rate(config[CONF_CODING_RATE]))
    cg.add(var.set_preamble_length(config[CONF_PREAMBLE_LENGTH]))
    cg.add(var.set_sync_word(config[CONF_SYNC_WORD]))
    cg.add(var.set_crc_enable(config[CONF_CRC_ENABLE]))

    if CONF_RESET_PIN in config:
        pin = await cg.gpio_pin_expression(config[CONF_RESET_PIN])
        cg.add(var.set_reset_pin(pin))

    if CONF_IRQ_PIN in config:
        pin = await cg.gpio_pin_expression(config[CONF_IRQ_PIN])
        cg.add(var.set_irq_pin(pin))

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_driver(var))
