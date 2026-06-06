# radiohead4esphome

> **Lightweight, modular RadioHead communication library for ESPHome**

`radiohead4esphome` brings the power of the [RadioHead](https://github.com/epsilonrt/RadioHead)
protocol stack to [ESPHome](https://esphome.io/) as a set of native external components.
It lets you add encrypted, multi-node wireless communication over a wide variety of
radio transports — all from a simple YAML configuration.

---

## ✨ Features

| Feature | Details |
|---------|---------|
| **Multiple transports** | Serial/UART, ESP-NOW, SX127x LoRa, SX126x LoRa, nRF24L01, RF433, CC1101 |
| **End-to-end encryption** | ChaCha20-Poly1305 (default), AES-256-GCM, AES-128-GCM |
| **HW acceleration** | AES on ESP32/ESP32-S3/ESP32-C3 via mbedTLS |
| **Key exchange** | Curve25519 X25519 ECDH for forward secrecy |
| **Hashing / MAC** | BLAKE2s |
| **ESPHome compatibility** | Emulates `packet_transport`, `radio_frequency`, `canbus`, `modbus_controller` |
| **Modular** | Only compile and link the drivers you actually use |
| **Anti-replay** | Optional rolling-code protection in packet transport |

---

## 📦 Component List

### Transport Drivers

| Component | Hardware | Max payload | Notes |
|-----------|----------|-------------|-------|
| `radiohead_serial` | Any UART | 251 B | HDLC framing |
| `radiohead_espnow` | ESP32 family | 250 B | Broadcast via Wi-Fi MAC |
| `radiohead_sx127x` | SX1272/76/78, RFM95 | 255 B | LoRa, SPI |
| `radiohead_sx126x` | SX1261/62/68, E22, LLCC68 | 255 B | LoRa, SPI |
| `radiohead_nrf24l01` | nRF24L01(+) | 32 B | 2.4 GHz, SPI |
| `radiohead_rf433` | Generic OOK modules | 60 B | Manchester encoded, GPIO |
| `radiohead_cc1101` | CC1101 | 61 B | Sub-GHz, SPI, 2-FSK/GFSK/OOK |

### Crypto Layer

| Component | Algorithms |
|-----------|------------|
| `radiohead_crypto` | ChaCha20-Poly1305, AES-256-GCM, AES-128-GCM, Curve25519 ECDH, BLAKE2s |

### High-Level Emulation Components

| Component | Emulates |
|-----------|---------|
| `radiohead_packet_transport` | ESPHome [`packet_transport`](https://esphome.io/components/packet_transport/) |
| `radiohead_radio_frequency` | ESPHome [`radio_frequency`](https://esphome.io/components/radio_frequency/) |
| `radiohead_canbus` | ESPHome [`canbus`](https://esphome.io/components/canbus/) |
| `radiohead_modbus` | ESPHome [`modbus_controller`](https://esphome.io/components/modbus_controller/) |

---

## 🚀 Quick Start

### 1. Add the external component

```yaml
external_components:
  - source: github://Genymus/radiohead4esphome@main
    components: [radiohead, radiohead_serial, radiohead_packet_transport]
```

### 2. Configure (Serial example)

```yaml
uart:
  id: uart_bus
  rx_pin: GPIO16
  tx_pin: GPIO17
  baud_rate: 9600

radiohead:
  id: rh
  node_address: 1
  network_id: 100

radiohead_serial:
  id: rh_serial
  uart_id: uart_bus
  radiohead_id: rh

radiohead_packet_transport:
  id: rh_pt
  radiohead_id: rh
  ping_interval: 30s
```

### 3. Send and receive in automations

```yaml
sensor:
  - platform: dht
    temperature:
      on_value:
        - lambda: id(rh_pt).send_sensor("temperature", x);

esphome:
  on_boot:
    - lambda: |-
        id(rh_pt).add_sensor_callback(
          [](const std::string& name, float value, uint8_t from) {
            ESP_LOGI("main", "Received %s=%.2f from 0x%02X", name.c_str(), value, from);
          });
```

---

## 🔐 Encryption

Add the `radiohead_crypto` component to any configuration to enable transparent
end-to-end encryption:

```yaml
radiohead_crypto:
  id: rh_crypto
  radiohead_id: rh
  algorithm: chacha20_poly1305          # recommended default
  key: "000102...1e1f"                  # 32-byte hex key (64 hex chars)
```

### Supported algorithms

| Algorithm | Key | Nonce | Overhead | HW on ESP32 |
|-----------|-----|-------|----------|-------------|
| `chacha20_poly1305` | 32 B | 12 B | +16 B | No (fast SW) |
| `aes_256_gcm` | 32 B | 12 B | +16 B | **Yes** |
| `aes_128_gcm` | 16 B | 12 B | +16 B | **Yes** |

### Key exchange with Curve25519

Use `RHCurve25519::generate_keypair()` / `::shared_secret()` in C++ lambdas
for ephemeral ECDH sessions. See [`examples/secure_channel.yaml`](examples/secure_channel.yaml).

---

## 🌡️ Packet Transport (ESPHome compatible)

```yaml
radiohead_packet_transport:
  id: rh_pt
  radiohead_id: rh
  rolling_code_enable: true   # enable anti-replay protection
  ping_interval: 60s
```

### Sending data

```cpp
id(rh_pt).send_sensor("temperature", 23.5f);
id(rh_pt).send_binary("motion", true);
id(rh_pt).send_text("status", "OK");
```

---

## 📡 LoRa (SX127x)

```yaml
radiohead_sx127x:
  radiohead_id: rh
  cs_pin: GPIO5
  reset_pin: GPIO14
  irq_pin: GPIO2
  frequency: 868.1
  tx_power: 14
  spreading_factor: 7
  bandwidth: 125
  coding_rate: 5
  sync_word: 0x12
```

---

## 📂 Project structure

```
components/
  radiohead/                  # Base manager + driver interface
  radiohead_serial/           # UART transport
  radiohead_espnow/           # ESP-NOW transport
  radiohead_sx127x/           # SX127x LoRa (RFM95, etc.)
  radiohead_sx126x/           # SX126x LoRa (E22, LLCC68)
  radiohead_nrf24l01/         # nRF24L01(+) 2.4 GHz
  radiohead_rf433/            # Generic RF433 OOK
  radiohead_cc1101/           # CC1101 sub-GHz
  radiohead_crypto/           # Encryption (ChaCha20-Poly1305, AES-GCM, BLAKE2s, Curve25519)
  radiohead_packet_transport/ # packet_transport emulation
  radiohead_radio_frequency/  # radio_frequency emulation
  radiohead_canbus/           # CAN bus emulation
  radiohead_modbus/           # Modbus RTU emulation
examples/                     # Ready-to-use YAML configurations
docs/                         # Architecture and guide docs
```

---

## 📝 License

GPL-2.0 (same as RadioHead upstream). See [LICENSE](LICENSE).

## 👤 Author

[@Genymus](https://github.com/Genymus)
