#pragma once

#include "esphome/core/component.h"
#include "esphome/components/radiohead/radiohead_component.h"
#include <vector>
#include <functional>

namespace esphome {
namespace radiohead {

/**
 * RHRadioFrequencyComponent
 *
 * Emulates the ESPHome `radio_frequency` component over RadioHead.
 * Supports sending and receiving raw RF data, RC-switch codes, etc.
 *
 * Wire format (payload):
 *   [0]    protocol (0=raw, 1=rc_switch, 2=x10, 3=abi_sensor)
 *   [1..N] protocol-specific data
 *
 * RC-switch (protocol=1):
 *   [1..4]  code (uint32_t little-endian)
 *   [5]     bit_length
 *   [6]     protocol_id
 */
class RHRadioFrequencyComponent : public Component {
 public:
    static constexpr uint8_t PROTO_RAW = 0;
    static constexpr uint8_t PROTO_RC_SWITCH = 1;
    static constexpr uint8_t PROTO_X10 = 2;

    // ── Configuration ─────────────────────────────────────────────────────────
    void set_rh_component(RHComponent *rh) { rh_ = rh; }
    void set_protocol(uint8_t proto) { default_proto_ = proto; }

    // ── Component lifecycle ───────────────────────────────────────────────────
    void setup() override;
    void loop() override {}
    void dump_config() override;

    // ── Transmit API ──────────────────────────────────────────────────────────
    void send_raw(const uint8_t *data, uint8_t len, uint8_t to = RH_BROADCAST_ADDRESS);
    void send_rc_switch_code(uint32_t code, uint8_t bit_len, uint8_t proto_id = 1,
                             uint8_t to = RH_BROADCAST_ADDRESS);

    // ── Receive callbacks ─────────────────────────────────────────────────────
    using RawCallback = std::function<void(const uint8_t *data, uint8_t len, uint8_t from)>;
    using RcSwitchCallback = std::function<void(uint32_t code, uint8_t bit_len, uint8_t from)>;

    void add_raw_callback(RawCallback cb) { raw_cbs_.push_back(std::move(cb)); }
    void add_rc_switch_callback(RcSwitchCallback cb) { rc_cbs_.push_back(std::move(cb)); }

 protected:
    void on_receive(const RHMessage &msg);

    RHComponent *rh_{nullptr};
    uint8_t default_proto_{PROTO_RAW};
    std::vector<RawCallback> raw_cbs_;
    std::vector<RcSwitchCallback> rc_cbs_;
};

}  // namespace radiohead
}  // namespace esphome
