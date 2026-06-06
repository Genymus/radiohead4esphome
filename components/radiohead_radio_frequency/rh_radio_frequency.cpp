#include "rh_radio_frequency.h"
#include "esphome/core/log.h"
#include <cstring>

namespace esphome {
namespace radiohead {

static const char *const TAG_RF = "rh_radio_frequency";

void RHRadioFrequencyComponent::setup() {
    if (rh_ == nullptr) {
        mark_failed();
        return;
    }
    rh_->add_on_receive_callback([this](const RHMessage &msg) { on_receive(msg); });
    ESP_LOGD(TAG_RF, "Radio frequency component ready");
}

void RHRadioFrequencyComponent::dump_config() {
    ESP_LOGCONFIG(TAG_RF, "Radio Frequency:");
    ESP_LOGCONFIG(TAG_RF, "  Protocol : %u", default_proto_);
}

void RHRadioFrequencyComponent::send_raw(const uint8_t *data, uint8_t len, uint8_t to) {
    uint8_t buf[252];
    buf[0] = PROTO_RAW;
    uint8_t copy = std::min(len, (uint8_t)251);
    memcpy(buf + 1, data, copy);
    rh_->send(buf, (uint8_t)(1 + copy), to);
}

void RHRadioFrequencyComponent::send_rc_switch_code(uint32_t code, uint8_t bit_len,
                                                     uint8_t proto_id, uint8_t to) {
    uint8_t buf[7];
    buf[0] = PROTO_RC_SWITCH;
    buf[1] = (uint8_t)(code);
    buf[2] = (uint8_t)(code >> 8);
    buf[3] = (uint8_t)(code >> 16);
    buf[4] = (uint8_t)(code >> 24);
    buf[5] = bit_len;
    buf[6] = proto_id;
    rh_->send(buf, 7, to);
}

void RHRadioFrequencyComponent::on_receive(const RHMessage &msg) {
    if (msg.payload_len < 1)
        return;
    uint8_t proto = msg.payload[0];

    if (proto == PROTO_RAW) {
        for (auto &cb : raw_cbs_)
            cb(msg.payload + 1, msg.payload_len - 1, msg.from);
    } else if (proto == PROTO_RC_SWITCH) {
        if (msg.payload_len < 7) return;
        uint32_t code = (uint32_t)msg.payload[1] | ((uint32_t)msg.payload[2] << 8) |
                        ((uint32_t)msg.payload[3] << 16) | ((uint32_t)msg.payload[4] << 24);
        uint8_t bit_len = msg.payload[5];
        for (auto &cb : rc_cbs_)
            cb(code, bit_len, msg.from);
    }
}

}  // namespace radiohead
}  // namespace esphome
