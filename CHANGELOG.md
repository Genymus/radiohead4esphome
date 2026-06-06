# Changelog

All notable changes to `radiohead4esphome` will be documented in this file.

## [Unreleased]

### Added
- Base `radiohead` component with driver interface, framing, CRC-16 and message dispatch
- `radiohead_serial` – UART transport with HDLC byte stuffing
- `radiohead_espnow` – ESP-NOW broadcast transport (ESP32/S2/S3/C3)
- `radiohead_sx127x` – SX127x LoRa driver (SX1272/76/78, RFM95)
- `radiohead_sx126x` – SX126x LoRa driver (SX1261/62/68, E22, LLCC68)
- `radiohead_nrf24l01` – nRF24L01(+) 2.4 GHz driver
- `radiohead_rf433` – Generic RF433 OOK/Manchester driver
- `radiohead_cc1101` – CC1101 sub-GHz driver (2-FSK, GFSK, OOK, 4-FSK, MSK)
- `radiohead_crypto` – Encryption layer:
  - ChaCha20-Poly1305 (RFC 8439) – pure software, constant time
  - AES-256-GCM / AES-128-GCM – with ESP32 hardware acceleration via mbedTLS
  - BLAKE2s hash/MAC (RFC 7693)
  - Curve25519 X25519 ECDH (RFC 7748) for forward secrecy
  - Per-message nonce generation using ESP32 TRNG
- `radiohead_packet_transport` – ESPHome `packet_transport` emulation with:
  - Sensor, binary sensor, and text message types
  - Optional rolling-code anti-replay protection
  - Configurable ping/keepalive interval
- `radiohead_radio_frequency` – ESPHome `radio_frequency` emulation (raw + RC-switch)
- `radiohead_canbus` – ESPHome CAN bus emulation (11/29-bit IDs, DLC 0–8)
- `radiohead_modbus` – Modbus RTU over radio (FC 01/02/03/04/05/06/0F/10)
- Example YAML configurations for serial, ESP-NOW, LoRa, Modbus, and secure channel
- Documentation: architecture, crypto guide, driver reference
