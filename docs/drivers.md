# Driver Reference

## Serial (UART) – `radiohead_serial`

**Transport:** UART with HDLC byte stuffing  
**Dependencies:** `uart` component  
**Max payload:** 251 bytes

### Configuration

```yaml
uart:
  id: my_uart
  rx_pin: GPIO16
  tx_pin: GPIO17
  baud_rate: 9600     # recommended: 9600–115200

radiohead_serial:
  id: rh_serial
  uart_id: my_uart
  radiohead_id: rh
```

### Notes
- Full-duplex or half-duplex (one direction only is supported)
- Connect TX of device A to RX of device B and vice versa
- Maximum theoretical throughput at 9600 baud: ~780 messages/s for 1-byte payload

---

## ESP-NOW – `radiohead_espnow`

**Transport:** IEEE 802.11 ESP-NOW (broadcast)  
**Dependencies:** `esp32` component (ESP32/S2/S3/C3 only)  
**Max payload:** 250 bytes

### Configuration

```yaml
radiohead_espnow:
  id: rh_espnow
  radiohead_id: rh
  channel: 6         # Wi-Fi channel (1–13)
```

### Notes
- All devices must be on the same Wi-Fi channel
- Sends to broadcast MAC `FF:FF:FF:FF:FF:FF`
- No pairing or peer registration required
- Range: typically 50–200 m (open air)
- If also using Wi-Fi, set `channel` to match your AP's channel

---

## SX127x LoRa – `radiohead_sx127x`

**Transport:** SX1272/SX1276/SX1278 LoRa via SPI  
**Dependencies:** `spi` component  
**Max payload:** 255 bytes

### Configuration

```yaml
spi:
  clk_pin: GPIO18
  mosi_pin: GPIO23
  miso_pin: GPIO19

radiohead_sx127x:
  id: rh_lora
  radiohead_id: rh
  cs_pin: GPIO5
  reset_pin: GPIO14       # optional but recommended
  irq_pin: GPIO2          # optional; enables interrupt-driven RX
  frequency: 868.1        # MHz (137–1020)
  tx_power: 14            # dBm (2–20; >17 uses PA_BOOST+high-power)
  spreading_factor: 7     # SF7–SF12 (higher = more range, less throughput)
  bandwidth: 125          # kHz (7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125, 250, 500)
  coding_rate: 5          # 4/CR (5=4/5 … 8=4/8)
  preamble_length: 8      # symbols (6–65535)
  sync_word: 0x12         # 0x12 = private LoRa, 0x34 = LoRaWAN public
  crc_enable: true
```

### Compatible modules
- Semtech SX1272, SX1276, SX1277, SX1278, SX1279
- HopeRF RFM95W, RFM96W, RFM97W, RFM98W
- AI-Thinker Ra-02

### Frequency bands
| Region | Frequency |
|--------|-----------|
| Europe | 433 MHz or 868 MHz |
| North America | 915 MHz |
| Asia | 433 MHz, 470 MHz, 923 MHz |

---

## SX126x LoRa – `radiohead_sx126x`

**Transport:** SX1261/SX1262/SX1268/LLCC68 LoRa via SPI  
**Dependencies:** `spi` component  
**Max payload:** 255 bytes

### Configuration

```yaml
radiohead_sx126x:
  id: rh_lora
  radiohead_id: rh
  cs_pin: GPIO5
  reset_pin: GPIO14     # required
  busy_pin: GPIO13      # required (SX126x BUSY signal)
  irq_pin: GPIO2        # optional
  frequency: 868.1
  tx_power: 14          # dBm (-9 to +22 for SX1262)
  spreading_factor: 7
  bandwidth: 125
  coding_rate: 5
  sync_word: 0x12
  tcxo_voltage: 1.8     # V; set if module uses TCXO (0.0 = XTAL)
  use_dcdc: true        # use DC-DC regulator (most E22 modules)
```

### Compatible modules
- Ebyte E22 series (E22-400M22S, E22-900M22S, etc.)
- Waveshare SX1262 LoRa HAT
- Seeed WIO-E5 (LLCC68)

---

## nRF24L01(+) – `radiohead_nrf24l01`

**Transport:** Nordic Semiconductor nRF24L01(+) 2.4 GHz via SPI  
**Dependencies:** `spi` component  
**Max payload:** 32 bytes

### Configuration

```yaml
radiohead_nrf24l01:
  id: rh_nrf
  radiohead_id: rh
  cs_pin: GPIO15
  ce_pin: GPIO4         # required (chip enable)
  channel: 76           # 0–125 (MHz offset from 2.4 GHz)
  tx_power: 3           # 0=min (-18dBm), 1, 2, 3=max (0dBm)
  data_rate_250kbps: false   # false=1Mbps (default), true=250kbps (+)
```

### Notes
- nRF24L01+ (plus) supports 250 kbps for better range
- Payload is fixed at 32 bytes (padded automatically)
- RadioHead addresses are encoded into the nRF24L01 5-byte pipe address

---

## RF433 – `radiohead_rf433`

**Transport:** Generic 433 MHz OOK/ASK module via GPIO  
**Dependencies:** None  
**Max payload:** 60 bytes

### Configuration

```yaml
radiohead_rf433:
  id: rh_433
  radiohead_id: rh
  tx_pin: GPIO17          # optional (send only if rx_pin omitted)
  rx_pin: GPIO16          # optional (receive only if tx_pin omitted)
  frequency: 433.92       # MHz (informational only)
  bit_rate: 2000          # bps (100–115200)
```

### Notes
- Uses Manchester encoding for clock recovery
- Compatible with SRX882, RXB12, XD-RF-5V, etc.
- Low bit rate (2000 bps default) gives best range
- GPIO must be able to toggle at 2× bit rate

---

## CC1101 – `radiohead_cc1101`

**Transport:** Texas Instruments CC1101 sub-GHz via SPI  
**Dependencies:** `spi` component  
**Max payload:** 61 bytes

### Configuration

```yaml
radiohead_cc1101:
  id: rh_cc1101
  radiohead_id: rh
  cs_pin: GPIO15
  gdo0_pin: GPIO4         # optional IRQ pin
  frequency: 433.92       # MHz (300–928)
  tx_power: 10            # dBm (-30 to +10)
  modulation: 2fsk        # 2fsk, gfsk, ook, 4fsk, msk
  bit_rate: 4800          # bps (600–500000)
  deviation: 47.6         # kHz (FSK only)
  rx_bandwidth: 203.0     # kHz
```

### Modulation modes
| Mode | Notes |
|------|-------|
| `2fsk` | Default, good sensitivity |
| `gfsk` | Gaussian FSK, lower spectral occupancy |
| `ook` | OOK/ASK, compatible with simple RF modules |
| `4fsk` | 4-level FSK, higher throughput |
| `msk` | Minimum-shift keying |
