#pragma once

#include "esphome/core/component.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/radiohead/radiohead_component.h"

namespace esphome {
namespace radiohead {

/**
 * Serial (UART) transport driver for RadioHead.
 *
 * Uses a simple HDLC-inspired framing:
 *   Start-of-frame   : 0x7E
 *   Payload bytes    : byte-stuffed (0x7D + (byte ^ 0x20) for 0x7E or 0x7D)
 *   End-of-frame     : 0x7E
 *
 * The raw frame content is the wire format produced/consumed by RHComponent
 * (preamble + length + header + payload + CRC16).
 */
class RHSerialDriver : public RHDriver, public Component, public uart::UARTDevice {
 public:
    // ── RHDriver interface ────────────────────────────────────────────────────
    bool init() override;
    bool send_raw(const uint8_t *data, uint8_t len) override;
    bool available() override;
    uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) override;

    // ── Component ─────────────────────────────────────────────────────────────
    void setup() override {}  // init() is called from RHComponent::setup()
    void loop() override;
    void dump_config() override;

 protected:
    static constexpr uint8_t FRAME_BOUNDARY = 0x7E;
    static constexpr uint8_t FRAME_ESCAPE = 0x7D;
    static constexpr uint8_t FRAME_XOR = 0x20;
    static constexpr size_t RX_BUF_SIZE = 290;  // max stuffed frame

    uint8_t rx_buf_[RX_BUF_SIZE]{};
    size_t rx_pos_{0};
    bool in_escape_{false};
    bool frame_ready_{false};
    size_t frame_len_{0};

    void rx_byte(uint8_t b);
};

}  // namespace radiohead
}  // namespace esphome
