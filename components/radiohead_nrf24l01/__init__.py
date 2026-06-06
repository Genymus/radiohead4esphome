"""RadioHead nRF24L01(+) transport driver for ESPHome."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import spi
from esphome import pins
from esphome.const import CONF_ID, CONF_CHANNEL

CODEOWNERS = ["@Genymus"]
DEPENDENCIES = ["spi"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHnRF24L01Driver = radiohead_ns.class_("RHnRF24L01Driver", cg.Component, spi.SPIDevice)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_CE_PIN = "ce_pin"
CONF_TX_POWER = "tx_power"
CONF_DATA_RATE_250KBPS = "data_rate_250kbps"

RHComponent = radiohead_ns.class_("RHComponent")

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(RHnRF24L01Driver),
            cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
            cv.Required(CONF_CE_PIN): pins.internal_gpio_output_pin_schema,
            cv.Optional(CONF_CHANNEL, default=76): cv.int_range(min=0, max=125),
            cv.Optional(CONF_TX_POWER, default=3): cv.int_range(min=0, max=3),
            cv.Optional(CONF_DATA_RATE_250KBPS, default=False): cv.boolean,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(spi.spi_device_schema(cs_pin_required=True))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await spi.register_spi_device(var, config)

    ce_pin = await cg.gpio_pin_expression(config[CONF_CE_PIN])
    cg.add(var.set_ce_pin(ce_pin))
    cg.add(var.set_channel(config[CONF_CHANNEL]))
    cg.add(var.set_tx_power(config[CONF_TX_POWER]))
    cg.add(var.set_data_rate_250kbps(config[CONF_DATA_RATE_250KBPS]))

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_driver(var))
