"""RadioHead CC1101 sub-GHz driver for ESPHome."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import spi
from esphome import pins
from esphome.const import CONF_ID, CONF_FREQUENCY

CODEOWNERS = ["@Genymus"]
DEPENDENCIES = ["spi"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHCC1101Driver = radiohead_ns.class_("RHCC1101Driver", cg.Component, spi.SPIDevice)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_GDO0_PIN = "gdo0_pin"
CONF_TX_POWER = "tx_power"
CONF_MODULATION = "modulation"
CONF_BIT_RATE = "bit_rate"
CONF_DEVIATION = "deviation"
CONF_RX_BANDWIDTH = "rx_bandwidth"
CONF_SYNC_MODE = "sync_mode"

RHComponent = radiohead_ns.class_("RHComponent")

MODULATION_OPTIONS = {
    "2fsk": 0,
    "gfsk": 1,
    "ook": 3,
    "4fsk": 4,
    "msk": 7,
}

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(RHCC1101Driver),
            cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
            cv.Optional(CONF_GDO0_PIN): pins.gpio_input_pin_schema,
            cv.Optional(CONF_FREQUENCY, default=433.92): cv.float_range(min=300.0, max=928.0),
            cv.Optional(CONF_TX_POWER, default=10): cv.int_range(min=-30, max=10),
            cv.Optional(CONF_MODULATION, default="2fsk"): cv.enum(MODULATION_OPTIONS),
            cv.Optional(CONF_BIT_RATE, default=4800): cv.int_range(min=600, max=500000),
            cv.Optional(CONF_DEVIATION, default=47.6): cv.float_range(min=1.5, max=380.8),
            cv.Optional(CONF_RX_BANDWIDTH, default=203.0): cv.float_range(min=58.0, max=812.0),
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
    cg.add(var.set_tx_power_dbm(config[CONF_TX_POWER]))
    cg.add(var.set_modulation(config[CONF_MODULATION]))
    cg.add(var.set_bit_rate(config[CONF_BIT_RATE]))
    cg.add(var.set_deviation(config[CONF_DEVIATION]))
    cg.add(var.set_rx_bandwidth(config[CONF_RX_BANDWIDTH]))

    if CONF_GDO0_PIN in config:
        pin = await cg.gpio_pin_expression(config[CONF_GDO0_PIN])
        cg.add(var.set_gdo0_pin(pin))

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_driver(var))
