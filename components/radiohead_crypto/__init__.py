"""RadioHead Crypto layer for ESPHome.

Provides pluggable encryption for RadioHead messages.
Supported algorithms:
  - chacha20_poly1305  (AEAD, 32-byte key, 12-byte nonce) – DEFAULT
  - aes_256_gcm        (AEAD, 32-byte key, 12-byte nonce) – uses ESP32 HW AES
  - aes_128_gcm        (AEAD, 16-byte key, 12-byte nonce) – uses ESP32 HW AES
  - aes_256_ctr_hmac   (CTR + HMAC-SHA256 MAC)
  - blake2s_mac        (128-bit MAC only, no encryption)
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_KEY

CODEOWNERS = ["@Genymus"]
AUTO_LOAD = ["radiohead"]

radiohead_ns = cg.esphome_ns.namespace("radiohead")
RHCryptoComponent = radiohead_ns.class_("RHCryptoComponent", cg.Component)

CONF_RADIOHEAD_ID = "radiohead_id"
CONF_ALGORITHM = "algorithm"

RHComponent = radiohead_ns.class_("RHComponent")

ALGORITHM_OPTIONS = {
    "chacha20_poly1305": 0,
    "aes_256_gcm": 1,
    "aes_128_gcm": 2,
    "aes_256_ctr_hmac": 3,
    "blake2s_mac": 4,
}

REQUIRED_KEY_LEN = {
    "chacha20_poly1305": 32,
    "aes_256_gcm": 32,
    "aes_128_gcm": 16,
    "aes_256_ctr_hmac": 32,
    "blake2s_mac": 32,
}


def validate_key(config):
    algo = config[CONF_ALGORITHM]
    key_bytes = bytes.fromhex(config[CONF_KEY].replace(":", "").replace(" ", ""))
    required = REQUIRED_KEY_LEN[algo]
    if len(key_bytes) != required:
        raise cv.Invalid(
            f"Algorithm '{algo}' requires a {required}-byte key "
            f"(got {len(key_bytes)} bytes)"
        )
    return config


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RHCryptoComponent),
        cv.Required(CONF_RADIOHEAD_ID): cv.use_id(RHComponent),
        cv.Optional(CONF_ALGORITHM, default="chacha20_poly1305"): cv.enum(
            ALGORITHM_OPTIONS
        ),
        cv.Required(CONF_KEY): cv.string,
    }
).extend(cv.COMPONENT_SCHEMA)

CONFIG_SCHEMA = cv.All(CONFIG_SCHEMA, validate_key)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    algo = config[CONF_ALGORITHM]
    key_str = config[CONF_KEY].replace(":", "").replace(" ", "")
    key_bytes = [int(key_str[i : i + 2], 16) for i in range(0, len(key_str), 2)]

    cg.add(var.set_algorithm(ALGORITHM_OPTIONS[algo]))
    cg.add(var.set_key(key_bytes))

    rh = await cg.get_variable(config[CONF_RADIOHEAD_ID])
    cg.add(rh.set_crypto(var))
