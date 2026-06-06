#pragma once

#include "esphome/core/component.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/radiohead/radiohead_component.h"

namespace esphome {
namespace radiohead {

/**
 * Texas Instruments CC1101 sub-GHz transceiver driver.
 *
 * Supports 2-FSK, GFSK, OOK, 4-FSK, MSK modulations.
 * Frequency range: 300–348 MHz, 387–464 MHz, 779–928 MHz.
 * Max packet length: 61 bytes (hardware FIFO).
 */
class RHCC1101Driver : public RHDriver,
                       public Component,
                       public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST,
                                             spi::CLOCK_POLARITY_LOW,
                                             spi::CLOCK_PHASE_LEADING,
                                             spi::DATA_RATE_4MHZ> {
 public:
    // ── Configuration ─────────────────────────────────────────────────────────
    void set_gdo0_pin(GPIOPin *pin) { gdo0_pin_ = pin; }
    void set_frequency(float mhz) { freq_mhz_ = mhz; }
    void set_tx_power_dbm(int8_t dbm) { tx_power_dbm_ = dbm; }
    void set_modulation(uint8_t mod) { modulation_ = mod; }
    void set_bit_rate(uint32_t bps) { bit_rate_ = bps; }
    void set_deviation(float khz) { deviation_khz_ = khz; }
    void set_rx_bandwidth(float khz) { rx_bw_khz_ = khz; }

    // ── RHDriver interface ────────────────────────────────────────────────────
    bool init() override;
    bool send_raw(const uint8_t *data, uint8_t len) override;
    bool available() override;
    uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) override;
    bool set_mode_idle() override;
    bool set_mode_rx() override;
    bool set_mode_sleep() override;
    uint8_t max_payload_len() const override { return 61; }

    // ── Component ─────────────────────────────────────────────────────────────
    void setup() override {}
    void loop() override {}
    void dump_config() override;

 protected:
    // CC1101 register addresses
    static constexpr uint8_t CC_IOCFG2 = 0x00;
    static constexpr uint8_t CC_IOCFG0 = 0x02;
    static constexpr uint8_t CC_FIFOTHR = 0x03;
    static constexpr uint8_t CC_SYNC1 = 0x04;
    static constexpr uint8_t CC_SYNC0 = 0x05;
    static constexpr uint8_t CC_PKTLEN = 0x06;
    static constexpr uint8_t CC_PKTCTRL1 = 0x07;
    static constexpr uint8_t CC_PKTCTRL0 = 0x08;
    static constexpr uint8_t CC_ADDR = 0x09;
    static constexpr uint8_t CC_CHANNR = 0x0A;
    static constexpr uint8_t CC_FSCTRL1 = 0x0B;
    static constexpr uint8_t CC_FREQ2 = 0x0D;
    static constexpr uint8_t CC_FREQ1 = 0x0E;
    static constexpr uint8_t CC_FREQ0 = 0x0F;
    static constexpr uint8_t CC_MDMCFG4 = 0x10;
    static constexpr uint8_t CC_MDMCFG3 = 0x11;
    static constexpr uint8_t CC_MDMCFG2 = 0x12;
    static constexpr uint8_t CC_MDMCFG1 = 0x13;
    static constexpr uint8_t CC_DEVIATN = 0x15;
    static constexpr uint8_t CC_MCSM1 = 0x17;
    static constexpr uint8_t CC_MCSM0 = 0x18;
    static constexpr uint8_t CC_AGCCTRL2 = 0x1B;
    static constexpr uint8_t CC_RXFIFO = 0x3F;

    // Command strobes
    static constexpr uint8_t CC_SRES = 0x30;
    static constexpr uint8_t CC_SCAL = 0x33;
    static constexpr uint8_t CC_SRX = 0x34;
    static constexpr uint8_t CC_STX = 0x35;
    static constexpr uint8_t CC_SIDLE = 0x36;
    static constexpr uint8_t CC_SFRX = 0x3A;
    static constexpr uint8_t CC_SFTX = 0x3B;

    // Status register
    static constexpr uint8_t CC_PKTSTATUS = 0xF8;
    static constexpr uint8_t CC_VERSION = 0xF1;

    uint8_t read_reg(uint8_t reg);
    void write_reg(uint8_t reg, uint8_t val);
    void strobe(uint8_t cmd);
    uint8_t read_status(uint8_t reg);
    void set_frequency_internal();
    void set_bit_rate_internal();

    GPIOPin *gdo0_pin_{nullptr};
    float freq_mhz_{433.92f};
    int8_t tx_power_dbm_{10};
    uint8_t modulation_{0};  // 0=2FSK
    uint32_t bit_rate_{4800};
    float deviation_khz_{47.6f};
    float rx_bw_khz_{203.0f};

    int8_t last_rssi_{0};
};

}  // namespace radiohead
}  // namespace esphome
