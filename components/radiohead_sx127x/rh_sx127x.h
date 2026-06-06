#pragma once

#include "esphome/core/component.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/radiohead/radiohead_component.h"

namespace esphome {
namespace radiohead {

/**
 * SX127x (SX1272/SX1276/SX1278) LoRa driver for RadioHead.
 *
 * Supports LoRa modulation only (FSK not implemented).
 * Tested with RFM95/96/97/98 modules.
 */
class RHSX127xDriver : public RHDriver,
                       public Component,
                       public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST,
                                             spi::CLOCK_POLARITY_LOW,
                                             spi::CLOCK_PHASE_LEADING,
                                             spi::DATA_RATE_1MHZ> {
 public:
    // ── Configuration ─────────────────────────────────────────────────────────
    void set_reset_pin(GPIOPin *pin) { reset_pin_ = pin; }
    void set_irq_pin(GPIOPin *pin) { irq_pin_ = pin; }
    void set_frequency(float mhz) { freq_mhz_ = mhz; }
    void set_tx_power(int8_t dbm) { tx_power_dbm_ = dbm; }
    void set_spreading_factor(uint8_t sf) { spreading_factor_ = sf; }
    void set_bandwidth(float bw_khz) { bandwidth_khz_ = bw_khz; }
    void set_coding_rate(uint8_t cr) { coding_rate_ = cr; }
    void set_preamble_length(uint16_t len) { preamble_length_ = len; }
    void set_sync_word(uint8_t sw) { sync_word_ = sw; }
    void set_crc_enable(bool en) { crc_enable_ = en; }

    // ── RHDriver interface ────────────────────────────────────────────────────
    bool init() override;
    bool send_raw(const uint8_t *data, uint8_t len) override;
    bool available() override;
    uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) override;
    bool set_mode_idle() override;
    bool set_mode_rx() override;
    bool set_mode_sleep() override;
    uint8_t max_payload_len() const override { return 255; }

    // ── Component ─────────────────────────────────────────────────────────────
    void setup() override {}
    void loop() override;
    void dump_config() override;

 protected:
    // SX127x register addresses
    static constexpr uint8_t REG_FIFO = 0x00;
    static constexpr uint8_t REG_OP_MODE = 0x01;
    static constexpr uint8_t REG_FR_MSB = 0x06;
    static constexpr uint8_t REG_FR_MID = 0x07;
    static constexpr uint8_t REG_FR_LSB = 0x08;
    static constexpr uint8_t REG_PA_CONFIG = 0x09;
    static constexpr uint8_t REG_LNA = 0x0C;
    static constexpr uint8_t REG_FIFO_ADDR_PTR = 0x0D;
    static constexpr uint8_t REG_FIFO_TX_BASE = 0x0E;
    static constexpr uint8_t REG_FIFO_RX_BASE = 0x0F;
    static constexpr uint8_t REG_FIFO_RX_CURRENT = 0x10;
    static constexpr uint8_t REG_IRQ_FLAGS_MASK = 0x11;
    static constexpr uint8_t REG_IRQ_FLAGS = 0x12;
    static constexpr uint8_t REG_RX_NB_BYTES = 0x13;
    static constexpr uint8_t REG_PKT_SNR = 0x19;
    static constexpr uint8_t REG_PKT_RSSI = 0x1A;
    static constexpr uint8_t REG_MODEM_CONFIG1 = 0x1D;
    static constexpr uint8_t REG_MODEM_CONFIG2 = 0x1E;
    static constexpr uint8_t REG_PREAMBLE_MSB = 0x20;
    static constexpr uint8_t REG_PREAMBLE_LSB = 0x21;
    static constexpr uint8_t REG_PAYLOAD_LENGTH = 0x22;
    static constexpr uint8_t REG_MODEM_CONFIG3 = 0x26;
    static constexpr uint8_t REG_SYNC_WORD = 0x39;
    static constexpr uint8_t REG_DIO_MAPPING1 = 0x40;
    static constexpr uint8_t REG_VERSION = 0x42;
    static constexpr uint8_t REG_PA_DAC = 0x4D;

    // Mode bits
    static constexpr uint8_t MODE_LONG_RANGE = 0x80;
    static constexpr uint8_t MODE_SLEEP = 0x00;
    static constexpr uint8_t MODE_STDBY = 0x01;
    static constexpr uint8_t MODE_TX = 0x03;
    static constexpr uint8_t MODE_RX_CONTINUOUS = 0x05;

    // IRQ flags
    static constexpr uint8_t IRQ_TX_DONE = 0x08;
    static constexpr uint8_t IRQ_RX_DONE = 0x40;
    static constexpr uint8_t IRQ_VALID_HEADER = 0x10;
    static constexpr uint8_t IRQ_PAYLOAD_CRC_ERROR = 0x20;

    uint8_t read_register(uint8_t reg);
    void write_register(uint8_t reg, uint8_t value);
    void read_fifo(uint8_t *buf, uint8_t len);
    void write_fifo(const uint8_t *buf, uint8_t len);
    void set_frequency_internal();
    void set_tx_power_internal();
    void set_modem_config();
    bool wait_for_mode_ready(uint32_t timeout_ms = 100);

    GPIOPin *reset_pin_{nullptr};
    GPIOPin *irq_pin_{nullptr};
    float freq_mhz_{434.0f};
    int8_t tx_power_dbm_{13};
    uint8_t spreading_factor_{7};
    float bandwidth_khz_{125.0f};
    uint8_t coding_rate_{5};
    uint16_t preamble_length_{8};
    uint8_t sync_word_{0x12};
    bool crc_enable_{true};

    int8_t last_rssi_{0};
    int8_t last_snr_{0};
    bool rx_pending_{false};
};

}  // namespace radiohead
}  // namespace esphome
