#pragma once

#include "esphome/core/component.h"
#include "esphome/components/radiohead/radiohead_component.h"

namespace esphome {
namespace radiohead {

/**
 * Generic RF433 OOK/ASK driver for RadioHead.
 *
 * Implements Manchester-encoded bit-banged OOK modulation over a GPIO TX pin
 * and demodulation from a GPIO RX pin (e.g., SRX882, RXB12).
 *
 * Bit rate is configurable; default 2000 bps gives good range.
 * TX and RX are optional (send-only or receive-only is supported).
 */
class RHRF433Driver : public RHDriver, public Component {
 public:
    // ── Configuration ─────────────────────────────────────────────────────────
    void set_tx_pin(GPIOPin *pin) { tx_pin_ = pin; }
    void set_rx_pin(GPIOPin *pin) { rx_pin_ = pin; }
    void set_frequency(float mhz) { freq_mhz_ = mhz; }
    void set_bit_rate(uint32_t bps) { bit_rate_ = bps; }

    // ── RHDriver interface ────────────────────────────────────────────────────
    bool init() override;
    bool send_raw(const uint8_t *data, uint8_t len) override;
    bool available() override;
    uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) override;
    uint8_t max_payload_len() const override { return 60; }

    // ── Component ─────────────────────────────────────────────────────────────
    void setup() override {}
    void loop() override;
    void dump_config() override;

 protected:
    static constexpr size_t RX_BUF_SIZE = 80;

    void tx_bit(bool bit);
    void tx_byte_manchester(uint8_t byte);
    bool sample_bit();

    GPIOPin *tx_pin_{nullptr};
    GPIOPin *rx_pin_{nullptr};
    float freq_mhz_{433.92f};
    uint32_t bit_rate_{2000};

    // Half-bit period in microseconds
    uint32_t half_bit_us() const { return 500000UL / bit_rate_; }

    uint8_t rx_buf_[RX_BUF_SIZE]{};
    uint8_t rx_len_{0};
    bool rx_ready_{false};

    // Simple state machine for reception
    enum class RxState { IDLE, PREAMBLE, DATA };
    RxState rx_state_{RxState::IDLE};
    uint32_t last_edge_us_{0};
    uint8_t rx_shift_{0};
    uint8_t rx_bit_count_{0};
    bool last_level_{false};
};

}  // namespace radiohead
}  // namespace esphome
