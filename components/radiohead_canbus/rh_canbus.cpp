#include "rh_canbus.h"
#include "esphome/core/log.h"
#include <cstring>

namespace esphome {
namespace radiohead {

static const char *const TAG_CAN = "rh_canbus";

void RHCanBusComponent::setup() {
    if (rh_ == nullptr) {
        mark_failed();
        return;
    }
    rh_->add_on_receive_callback([this](const RHMessage &msg) { on_receive(msg); });
    ESP_LOGD(TAG_CAN, "CAN bus component ready (bit_rate=%u)", bit_rate_);
}

void RHCanBusComponent::dump_config() {
    ESP_LOGCONFIG(TAG_CAN, "CAN Bus (over RadioHead):");
    ESP_LOGCONFIG(TAG_CAN, "  Self CAN ID : 0x%03X %s", self_can_id_, extended_ ? "(ext)" : "");
    ESP_LOGCONFIG(TAG_CAN, "  Bit rate    : %u bps", bit_rate_);
}

bool RHCanBusComponent::send_frame(const CanFrame &frame, uint8_t to) {
    uint8_t buf[13];
    uint32_t id_word = frame.can_id & 0x1FFFFFFF;
    if (frame.extended) id_word |= 0x80000000;
    if (frame.rtr) id_word |= 0x40000000;
    buf[0] = (uint8_t)(id_word);
    buf[1] = (uint8_t)(id_word >> 8);
    buf[2] = (uint8_t)(id_word >> 16);
    buf[3] = (uint8_t)(id_word >> 24);
    buf[4] = frame.dlc & 0x0F;
    uint8_t dlc = std::min(frame.dlc, (uint8_t)8);
    memcpy(buf + 5, frame.data, dlc);
    return rh_->send(buf, (uint8_t)(5 + dlc), to);
}

void RHCanBusComponent::on_receive(const RHMessage &msg) {
    if (msg.payload_len < 5) return;
    uint32_t id_word = (uint32_t)msg.payload[0] | ((uint32_t)msg.payload[1] << 8) |
                       ((uint32_t)msg.payload[2] << 16) | ((uint32_t)msg.payload[3] << 24);
    CanFrame frame{};
    frame.can_id = id_word & 0x1FFFFFFF;
    frame.extended = (id_word & 0x80000000) != 0;
    frame.rtr = (id_word & 0x40000000) != 0;
    frame.dlc = msg.payload[4] & 0x0F;
    uint8_t dlc = std::min(frame.dlc, (uint8_t)8);
    if (msg.payload_len < (uint8_t)(5 + dlc)) return;
    memcpy(frame.data, msg.payload + 5, dlc);
    for (auto &cb : callbacks_)
        cb(frame, msg.from);
}

}  // namespace radiohead
}  // namespace esphome
