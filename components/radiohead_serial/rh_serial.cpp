#include "rh_serial.h"
#include "esphome/core/log.h"

namespace esphome {
namespace radiohead {

static const char *const TAG_SER = "rh_serial";

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHSerialDriver::init() {
    ESP_LOGD(TAG_SER, "Serial driver init");
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Loop – drain UART RX into internal ring buffer
// ────────────────────────────────────────────────────────────────────────────

void RHSerialDriver::loop() {
    while (available_uart()) {
        uint8_t b;
        read_byte(&b);
        rx_byte(b);
    }
}

// ────────────────────────────────────────────────────────────────────────────
// Byte-by-byte HDLC decoder
// ────────────────────────────────────────────────────────────────────────────

void RHSerialDriver::rx_byte(uint8_t b) {
    if (b == FRAME_BOUNDARY) {
        if (rx_pos_ > 0 && !in_escape_) {
            // End-of-frame
            frame_len_ = rx_pos_;
            frame_ready_ = true;
        }
        rx_pos_ = 0;
        in_escape_ = false;
        return;
    }
    if (b == FRAME_ESCAPE) {
        in_escape_ = true;
        return;
    }
    if (in_escape_) {
        b ^= FRAME_XOR;
        in_escape_ = false;
    }
    if (rx_pos_ < RX_BUF_SIZE) {
        rx_buf_[rx_pos_++] = b;
    } else {
        // Overflow – drop frame
        rx_pos_ = 0;
        in_escape_ = false;
    }
}

// ────────────────────────────────────────────────────────────────────────────
// Driver interface
// ────────────────────────────────────────────────────────────────────────────

bool RHSerialDriver::available() {
    // Drain UART before checking
    while (available_uart()) {
        uint8_t b;
        read_byte(&b);
        rx_byte(b);
    }
    return frame_ready_;
}

uint8_t RHSerialDriver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    if (!frame_ready_)
        return 0;
    uint8_t copy = (frame_len_ < buf_len) ? (uint8_t)frame_len_ : buf_len;
    memcpy(buf, rx_buf_, copy);
    frame_ready_ = false;
    frame_len_ = 0;
    return copy;
}

bool RHSerialDriver::send_raw(const uint8_t *data, uint8_t len) {
    write_byte(FRAME_BOUNDARY);
    for (uint8_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        if (b == FRAME_BOUNDARY || b == FRAME_ESCAPE) {
            write_byte(FRAME_ESCAPE);
            write_byte(b ^ FRAME_XOR);
        } else {
            write_byte(b);
        }
    }
    write_byte(FRAME_BOUNDARY);
    flush();
    return true;
}

void RHSerialDriver::dump_config() {
    ESP_LOGCONFIG(TAG_SER, "  Transport : Serial (HDLC framing)");
}

}  // namespace radiohead
}  // namespace esphome
