#pragma once

#include "esphome/core/component.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/radiohead/radiohead_component.h"

namespace esphome {
namespace radiohead {

/**
 * SX126x (SX1261/SX1262/SX1268) LoRa driver for RadioHead.
 *
 * Supports LoRa modulation only.
 * Tested with E22 and LLCC68 based modules.
 */
class RHSX126xDriver : public RHDriver,
                       public Component,
                       public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST,
                                             spi::CLOCK_POLARITY_LOW,
                                             spi::CLOCK_PHASE_LEADING,
                                             spi::DATA_RATE_1MHZ> {
 public:
    // ── Configuration ─────────────────────────────────────────────────────────
    void set_reset_pin(GPIOPin *pin) { reset_pin_ = pin; }
    void set_busy_pin(GPIOPin *pin) { busy_pin_ = pin; }
    void set_irq_pin(GPIOPin *pin) { irq_pin_ = pin; }
    void set_frequency(float mhz) { freq_mhz_ = mhz; }
    void set_tx_power(int8_t dbm) { tx_power_dbm_ = dbm; }
    void set_spreading_factor(uint8_t sf) { spreading_factor_ = sf; }
    void set_bandwidth(float bw_khz) { bandwidth_khz_ = bw_khz; }
    void set_coding_rate(uint8_t cr) { coding_rate_ = cr; }
    void set_preamble_length(uint16_t len) { preamble_length_ = len; }
    void set_sync_word(uint8_t sw) { sync_word_ = sw; }
    void set_crc_enable(bool en) { crc_enable_ = en; }
    void set_tcxo_voltage(float v) { tcxo_voltage_ = v; }
    void set_use_dcdc(bool dc) { use_dcdc_ = dc; }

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
    // SX126x commands
    static constexpr uint8_t CMD_SET_SLEEP = 0x84;
    static constexpr uint8_t CMD_SET_STANDBY = 0x80;
    static constexpr uint8_t CMD_SET_TX = 0x83;
    static constexpr uint8_t CMD_SET_RX = 0x82;
    static constexpr uint8_t CMD_SET_RF_FREQUENCY = 0x86;
    static constexpr uint8_t CMD_SET_PACKET_TYPE = 0x8A;
    static constexpr uint8_t CMD_SET_TX_PARAMS = 0x8E;
    static constexpr uint8_t CMD_SET_MODULATION_PARAMS = 0x8B;
    static constexpr uint8_t CMD_SET_PACKET_PARAMS = 0x8C;
    static constexpr uint8_t CMD_GET_IRQ_STATUS = 0x12;
    static constexpr uint8_t CMD_CLEAR_IRQ_STATUS = 0x02;
    static constexpr uint8_t CMD_SET_DIO_IRQ_PARAMS = 0x08;
    static constexpr uint8_t CMD_SET_REGULATOR_MODE = 0x96;
    static constexpr uint8_t CMD_SET_DIO3_AS_TCXO = 0x97;
    static constexpr uint8_t CMD_WRITE_BUFFER = 0x0E;
    static constexpr uint8_t CMD_READ_BUFFER = 0x1E;
    static constexpr uint8_t CMD_GET_RX_BUFFER_STATUS = 0x13;
    static constexpr uint8_t CMD_GET_PACKET_STATUS = 0x14;
    static constexpr uint8_t CMD_CALIBRATE = 0x89;
    static constexpr uint8_t CMD_CALIBRATE_IMAGE = 0x98;

    // IRQ bits
    static constexpr uint16_t IRQ_TX_DONE = 0x0001;
    static constexpr uint16_t IRQ_RX_DONE = 0x0002;
    static constexpr uint16_t IRQ_CRC_ERROR = 0x0040;

    void wait_busy();
    void send_command(uint8_t cmd, const uint8_t *params, size_t params_len);
    void read_command(uint8_t cmd, uint8_t *resp, size_t resp_len);
    uint16_t get_irq_status();
    void clear_irq_status(uint16_t mask);
    void set_standby();
    void configure_modem();

    GPIOPin *reset_pin_{nullptr};
    GPIOPin *busy_pin_{nullptr};
    GPIOPin *irq_pin_{nullptr};
    float freq_mhz_{434.0f};
    int8_t tx_power_dbm_{14};
    uint8_t spreading_factor_{7};
    float bandwidth_khz_{125.0f};
    uint8_t coding_rate_{5};
    uint16_t preamble_length_{8};
    uint8_t sync_word_{0x12};
    bool crc_enable_{true};
    float tcxo_voltage_{0.0f};
    bool use_dcdc_{false};

    int8_t last_rssi_{0};
    int8_t last_snr_{0};
    bool rx_pending_{false};
};

}  // namespace radiohead
}  // namespace esphome
