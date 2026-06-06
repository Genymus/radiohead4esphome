#include "rh_rf433.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"

namespace esphome {
namespace radiohead {

static const char *const TAG_433 = "rh_rf433";

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHRF433Driver::init() {
    if (tx_pin_ != nullptr) {
        tx_pin_->setup();
        tx_pin_->digital_write(false);
    }
    if (rx_pin_ != nullptr) {
        rx_pin_->setup();
    }
    ESP_LOGD(TAG_433, "RF433 driver ready (%.2f MHz, %u bps)", freq_mhz_, bit_rate_);
    return (tx_pin_ != nullptr || rx_pin_ != nullptr);
}

// ────────────────────────────────────────────────────────────────────────────
// TX – Manchester encoding
// Each bit is encoded as two half-bits:
//   '1' → LOW then HIGH
//   '0' → HIGH then LOW
// ────────────────────────────────────────────────────────────────────────────

void RHRF433Driver::tx_bit(bool bit) {
    uint32_t hb = half_bit_us();
    if (bit) {
        tx_pin_->digital_write(false);
        delayMicroseconds(hb);
        tx_pin_->digital_write(true);
        delayMicroseconds(hb);
    } else {
        tx_pin_->digital_write(true);
        delayMicroseconds(hb);
        tx_pin_->digital_write(false);
        delayMicroseconds(hb);
    }
}

void RHRF433Driver::tx_byte_manchester(uint8_t byte) {
    for (int i = 7; i >= 0; i--)
        tx_bit((byte >> i) & 1);
}

bool RHRF433Driver::send_raw(const uint8_t *data, uint8_t len) {
    if (tx_pin_ == nullptr)
        return false;

    // 12 preamble bits (alternating 10)
    for (int i = 0; i < 12; i++)
        tx_bit(i & 1);

    // Start symbol: 0xD5
    tx_byte_manchester(0xD5);

    // Payload
    for (uint8_t i = 0; i < len; i++)
        tx_byte_manchester(data[i]);

    tx_pin_->digital_write(false);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Loop – simple level-change based Manchester decoder
// ────────────────────────────────────────────────────────────────────────────

void RHRF433Driver::loop() {
    if (rx_pin_ == nullptr || rx_ready_)
        return;

    bool level = rx_pin_->digital_read();
    uint32_t now = micros();

    if (level == last_level_)
        return;

    // Edge detected
    uint32_t delta = now - last_edge_us_;
    last_edge_us_ = now;
    last_level_ = level;

    uint32_t hb = half_bit_us();

    switch (rx_state_) {
        case RxState::IDLE:
            if (delta >= hb * 8) {
                rx_state_ = RxState::PREAMBLE;
                rx_bit_count_ = 0;
            }
            break;

        case RxState::PREAMBLE:
            rx_bit_count_++;
            if (rx_bit_count_ >= 8) {
                rx_state_ = RxState::DATA;
                rx_len_ = 0;
                rx_shift_ = 0;
                rx_bit_count_ = 0;
            }
            break;

        case RxState::DATA: {
            bool bit;
            if (delta <= hb * 3 / 2) {
                // Short pulse = half bit, wait for second half
                return;
            } else if (delta <= hb * 5 / 2) {
                // Long pulse = full bit boundary
                bit = level;  // rising = '1' in Manchester
            } else {
                // Too long – reset
                rx_state_ = RxState::IDLE;
                rx_len_ = 0;
                return;
            }
            rx_shift_ = (rx_shift_ << 1) | (bit ? 1 : 0);
            rx_bit_count_++;
            if (rx_bit_count_ == 8) {
                if (rx_len_ < RX_BUF_SIZE)
                    rx_buf_[rx_len_++] = rx_shift_;
                rx_shift_ = 0;
                rx_bit_count_ = 0;
                // Check if we received enough (minimum frame = preamble marker + 11)
                if (rx_len_ >= 11)
                    rx_ready_ = true;
            }
            break;
        }
    }
}

bool RHRF433Driver::available() {
    loop();
    return rx_ready_;
}

uint8_t RHRF433Driver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    if (!rx_ready_)
        return 0;
    uint8_t copy = std::min(rx_len_, buf_len);
    memcpy(buf, rx_buf_, copy);
    rx_ready_ = false;
    rx_len_ = 0;
    rx_state_ = RxState::IDLE;
    return copy;
}

void RHRF433Driver::dump_config() {
    ESP_LOGCONFIG(TAG_433, "  Transport : RF433 (%.2f MHz, %u bps, Manchester)", freq_mhz_, bit_rate_);
}

}  // namespace radiohead
}  // namespace esphome
