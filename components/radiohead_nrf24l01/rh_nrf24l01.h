#pragma once

#include "esphome/core/component.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/radiohead/radiohead_component.h"

namespace esphome {
namespace radiohead {

/**
 * nRF24L01(+) 2.4 GHz radio driver for RadioHead.
 *
 * Uses pipe 0 for broadcast reception and sending, pipe 1 for unicast.
 * The 5-byte address is derived from network_id (1 byte) + node_address (1 byte)
 * padded with a fixed prefix.
 */
class RHnRF24L01Driver : public RHDriver,
                         public Component,
                         public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST,
                                               spi::CLOCK_POLARITY_LOW,
                                               spi::CLOCK_PHASE_LEADING,
                                               spi::DATA_RATE_8MHZ> {
 public:
    // ── Configuration ─────────────────────────────────────────────────────────
    void set_ce_pin(GPIOPin *pin) { ce_pin_ = pin; }
    void set_channel(uint8_t ch) { channel_ = ch; }
    void set_data_rate_250kbps(bool en) { data_rate_250kbps_ = en; }
    void set_tx_power(uint8_t pwr) { tx_power_ = pwr; }  // 0=min, 3=max

    // ── RHDriver interface ────────────────────────────────────────────────────
    bool init() override;
    bool send_raw(const uint8_t *data, uint8_t len) override;
    bool available() override;
    uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) override;
    bool set_mode_idle() override;
    bool set_mode_rx() override;
    bool set_mode_sleep() override;
    uint8_t max_payload_len() const override { return 32; }

    // ── Component ─────────────────────────────────────────────────────────────
    void setup() override {}
    void loop() override {}
    void dump_config() override;

 protected:
    // nRF24L01 register map
    static constexpr uint8_t NRF_CONFIG = 0x00;
    static constexpr uint8_t NRF_EN_AA = 0x01;
    static constexpr uint8_t NRF_EN_RXADDR = 0x02;
    static constexpr uint8_t NRF_SETUP_AW = 0x03;
    static constexpr uint8_t NRF_SETUP_RETR = 0x04;
    static constexpr uint8_t NRF_RF_CH = 0x05;
    static constexpr uint8_t NRF_RF_SETUP = 0x06;
    static constexpr uint8_t NRF_STATUS = 0x07;
    static constexpr uint8_t NRF_RX_ADDR_P0 = 0x0A;
    static constexpr uint8_t NRF_RX_ADDR_P1 = 0x0B;
    static constexpr uint8_t NRF_TX_ADDR = 0x10;
    static constexpr uint8_t NRF_RX_PW_P0 = 0x11;
    static constexpr uint8_t NRF_RX_PW_P1 = 0x12;
    static constexpr uint8_t NRF_FIFO_STATUS = 0x17;
    static constexpr uint8_t NRF_DYNPD = 0x1C;
    static constexpr uint8_t NRF_FEATURE = 0x1D;

    // SPI commands
    static constexpr uint8_t NRF_CMD_R_REGISTER = 0x00;
    static constexpr uint8_t NRF_CMD_W_REGISTER = 0x20;
    static constexpr uint8_t NRF_CMD_R_RX_PAYLOAD = 0x61;
    static constexpr uint8_t NRF_CMD_W_TX_PAYLOAD = 0xA0;
    static constexpr uint8_t NRF_CMD_FLUSH_TX = 0xE1;
    static constexpr uint8_t NRF_CMD_FLUSH_RX = 0xE2;
    static constexpr uint8_t NRF_CMD_NOP = 0xFF;

    uint8_t read_reg(uint8_t reg);
    void write_reg(uint8_t reg, uint8_t val);
    void write_reg_multi(uint8_t reg, const uint8_t *data, uint8_t len);
    void read_reg_multi(uint8_t reg, uint8_t *data, uint8_t len);
    uint8_t get_status();
    void set_address(uint8_t reg, const uint8_t *addr);
    void build_address(uint8_t node, uint8_t *addr5);

    GPIOPin *ce_pin_{nullptr};
    uint8_t channel_{76};
    bool data_rate_250kbps_{false};
    uint8_t tx_power_{3};  // 3 = max (+0 dBm with nRF24L01+)
};

}  // namespace radiohead
}  // namespace esphome
