#include "rh_packet_transport.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <cstring>
#include <cmath>

namespace esphome {
namespace radiohead {

static const char *const TAG_PT = "rh_packet_transport";

// ────────────────────────────────────────────────────────────────────────────
// Helpers
// ────────────────────────────────────────────────────────────────────────────

static inline void store32_le(uint8_t *p, uint32_t v) {
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

static inline uint32_t load32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void storef_le(uint8_t *p, float v) {
    uint32_t tmp;
    memcpy(&tmp, &v, 4);
    store32_le(p, tmp);
}

static inline float loadf_le(const uint8_t *p) {
    uint32_t tmp = load32_le(p);
    float v;
    memcpy(&v, &tmp, 4);
    return v;
}

// ────────────────────────────────────────────────────────────────────────────
// Setup
// ────────────────────────────────────────────────────────────────────────────

void RHPacketTransportComponent::setup() {
    if (rh_ == nullptr) {
        mark_failed();
        return;
    }
    rh_->add_on_receive_callback([this](const RHMessage &msg) { on_receive(msg); });
    ESP_LOGD(TAG_PT, "Packet transport ready (ping_interval=%u ms)", ping_interval_ms_);
}

void RHPacketTransportComponent::loop() {
    uint32_t now = millis();
    if (ping_interval_ms_ > 0 && (now - last_ping_ms_) >= ping_interval_ms_) {
        last_ping_ms_ = now;
        send_ping();
    }
}

void RHPacketTransportComponent::dump_config() {
    ESP_LOGCONFIG(TAG_PT, "Packet Transport:");
    ESP_LOGCONFIG(TAG_PT, "  Rolling code : %s", rolling_code_ ? "yes" : "no");
    ESP_LOGCONFIG(TAG_PT, "  Ping interval: %u ms", ping_interval_ms_);
}

// ────────────────────────────────────────────────────────────────────────────
// Send
// ────────────────────────────────────────────────────────────────────────────

void RHPacketTransportComponent::send_sensor(const std::string &name, float value, uint8_t to) {
    uint8_t buf[64];
    size_t name_len = std::min(name.size(), (size_t)32);
    buf[0] = PKT_SENSOR;
    buf[1] = (uint8_t)name_len;
    memcpy(buf + 2, name.c_str(), name_len);
    storef_le(buf + 2 + name_len, value);
    uint8_t total = (uint8_t)(2 + name_len + 4);
    if (rolling_code_) {
        store32_le(buf + total, ++my_rolling_code_);
        total += 4;
    }
    rh_->send(buf, total, to);
}

void RHPacketTransportComponent::send_binary(const std::string &name, bool state, uint8_t to) {
    uint8_t buf[40];
    size_t name_len = std::min(name.size(), (size_t)32);
    buf[0] = PKT_BINARY;
    buf[1] = (uint8_t)name_len;
    memcpy(buf + 2, name.c_str(), name_len);
    buf[2 + name_len] = state ? 1 : 0;
    uint8_t total = (uint8_t)(3 + name_len);
    if (rolling_code_) {
        store32_le(buf + total, ++my_rolling_code_);
        total += 4;
    }
    rh_->send(buf, total, to);
}

void RHPacketTransportComponent::send_text(const std::string &name, const std::string &value, uint8_t to) {
    uint8_t buf[80];
    size_t name_len = std::min(name.size(), (size_t)20);
    size_t val_len = std::min(value.size(), (size_t)50);
    buf[0] = PKT_TEXT;
    buf[1] = (uint8_t)name_len;
    memcpy(buf + 2, name.c_str(), name_len);
    buf[2 + name_len] = (uint8_t)val_len;
    memcpy(buf + 3 + name_len, value.c_str(), val_len);
    rh_->send(buf, (uint8_t)(3 + name_len + val_len), to);
}

void RHPacketTransportComponent::send_ping(uint8_t to) {
    uint8_t buf[5] = {PKT_PING, 0, 0, 0, 0};
    store32_le(buf + 1, millis());
    rh_->send(buf, 5, to);
}

// ────────────────────────────────────────────────────────────────────────────
// Receive
// ────────────────────────────────────────────────────────────────────────────

void RHPacketTransportComponent::on_receive(const RHMessage &msg) {
    const uint8_t *data = msg.payload;
    uint8_t len = msg.payload_len;

    if (len < 1)
        return;

    if (rolling_code_) {
        // Rolling code is the last 4 bytes
        if (len < 5)
            return;
        uint32_t code = load32_le(data + len - 4);
        uint32_t &expected = rolling_codes_[msg.from];
        if (code <= expected) {
            ESP_LOGW(TAG_PT, "Replayed packet from 0x%02X (code=%u expected>%u)",
                     msg.from, code, expected);
            return;
        }
        expected = code;
        len -= 4;
    }

    uint8_t type = data[0];
    if (len < 2)
        return;

    switch (type) {
        case PKT_PING:
            for (auto &cb : ping_cbs_) cb(msg.from);
            break;

        case PKT_SENSOR: {
            if (len < 7) return;
            uint8_t name_len = data[1];
            if (len < (uint8_t)(2 + name_len + 4)) return;
            std::string name((const char *)(data + 2), name_len);
            float value = loadf_le(data + 2 + name_len);
            for (auto &cb : sensor_cbs_) cb(name, value, msg.from);
            break;
        }

        case PKT_BINARY: {
            if (len < 4) return;
            uint8_t name_len = data[1];
            if (len < (uint8_t)(3 + name_len)) return;
            std::string name((const char *)(data + 2), name_len);
            bool state = data[2 + name_len] != 0;
            for (auto &cb : binary_cbs_) cb(name, state, msg.from);
            break;
        }

        case PKT_TEXT: {
            if (len < 4) return;
            uint8_t name_len = data[1];
            if (len < (uint8_t)(3 + name_len)) return;
            std::string name((const char *)(data + 2), name_len);
            uint8_t val_len = data[2 + name_len];
            if (len < (uint8_t)(3 + name_len + val_len)) return;
            std::string value((const char *)(data + 3 + name_len), val_len);
            for (auto &cb : text_cbs_) cb(name, value, msg.from);
            break;
        }

        default:
            ESP_LOGV(TAG_PT, "Unknown packet type 0x%02X from 0x%02X", type, msg.from);
            break;
    }
}

}  // namespace radiohead
}  // namespace esphome
