#pragma once

#include "esphome/core/component.h"
#include "esphome/components/radiohead/radiohead_component.h"
#include <vector>
#include <functional>
#include <cstdint>

namespace esphome {
namespace radiohead {

/**
 * RHCanBusComponent
 *
 * Emulates the ESPHome CAN bus API over RadioHead.
 *
 * Wire format (payload inside RHMessage):
 *   [0..3]  CAN ID (uint32_t, little-endian, bit 31 set if extended)
 *   [4]     DLC (data length, 0–8)
 *   [5..12] CAN data bytes (up to 8 bytes)
 */
class RHCanBusComponent : public Component {
 public:
    struct CanFrame {
        uint32_t can_id;
        bool extended;
        bool rtr;
        uint8_t dlc;
        uint8_t data[8];
    };

    using CanReceiveCallback = std::function<void(const CanFrame &frame, uint8_t from)>;

    // ── Configuration ─────────────────────────────────────────────────────────
    void set_rh_component(RHComponent *rh) { rh_ = rh; }
    void set_can_id(uint32_t id) { self_can_id_ = id; }
    void set_extended_id(bool ext) { extended_ = ext; }
    void set_bit_rate(uint32_t bps) { bit_rate_ = bps; }

    // ── Component lifecycle ───────────────────────────────────────────────────
    void setup() override;
    void loop() override {}
    void dump_config() override;

    // ── Send ──────────────────────────────────────────────────────────────────
    bool send_frame(const CanFrame &frame, uint8_t to = RH_BROADCAST_ADDRESS);

    // ── Receive ───────────────────────────────────────────────────────────────
    void add_receive_callback(CanReceiveCallback cb) { callbacks_.push_back(std::move(cb)); }

 protected:
    void on_receive(const RHMessage &msg);

    RHComponent *rh_{nullptr};
    uint32_t self_can_id_{0};
    bool extended_{false};
    uint32_t bit_rate_{250000};
    std::vector<CanReceiveCallback> callbacks_;
};

}  // namespace radiohead
}  // namespace esphome
