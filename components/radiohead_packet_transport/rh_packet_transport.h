#pragma once

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/radiohead/radiohead_component.h"
#include <vector>
#include <functional>
#include <map>

namespace esphome {
namespace radiohead {

/**
 * RHPacketTransportComponent
 *
 * Emulates the ESPHome `packet_transport` component API.
 * Handles:
 *   - Reliable delivery with optional rolling code anti-replay
 *   - Periodic ping / keepalive
 *   - Named binary sensors and sensors (forwarded via callbacks)
 *   - Compatible with the standard ESPHome packet_transport wire format
 *
 * Wire format (payload inside RHMessage):
 *   [0]   type (0x01=ping, 0x02=sensor_data, 0x03=binary_data, 0x04=pong)
 *   [1..] type-specific data
 *
 * Sensor data (type=0x02):
 *   [1]   name_len
 *   [2..2+name_len-1]  name
 *   [2+name_len .. 2+name_len+3]  float32 value (little-endian)
 *
 * Binary sensor data (type=0x03):
 *   [1]   name_len
 *   [2..2+name_len-1]  name
 *   [2+name_len]  state (0 or 1)
 */
class RHPacketTransportComponent : public Component {
 public:
    static constexpr uint8_t PKT_PING = 0x01;
    static constexpr uint8_t PKT_SENSOR = 0x02;
    static constexpr uint8_t PKT_BINARY = 0x03;
    static constexpr uint8_t PKT_PONG = 0x04;
    static constexpr uint8_t PKT_TEXT = 0x05;

    // ── Configuration ─────────────────────────────────────────────────────────
    void set_rh_component(RHComponent *rh) { rh_ = rh; }
    void set_rolling_code_enable(bool en) { rolling_code_ = en; }
    void set_ping_interval(uint32_t ms) { ping_interval_ms_ = ms; }

    // ── Component lifecycle ───────────────────────────────────────────────────
    void setup() override;
    void loop() override;
    void dump_config() override;

    // ── Provider API (sender side) ────────────────────────────────────────────
    void send_sensor(const std::string &name, float value,
                     uint8_t to = RH_BROADCAST_ADDRESS);
    void send_binary(const std::string &name, bool state,
                     uint8_t to = RH_BROADCAST_ADDRESS);
    void send_text(const std::string &name, const std::string &value,
                   uint8_t to = RH_BROADCAST_ADDRESS);
    void send_ping(uint8_t to = RH_BROADCAST_ADDRESS);

    // ── Consumer API (receiver side callbacks) ────────────────────────────────
    using SensorCallback = std::function<void(const std::string &name, float value, uint8_t from)>;
    using BinaryCallback = std::function<void(const std::string &name, bool state, uint8_t from)>;
    using TextCallback = std::function<void(const std::string &name, const std::string &value, uint8_t from)>;
    using PingCallback = std::function<void(uint8_t from)>;

    void add_sensor_callback(SensorCallback cb) { sensor_cbs_.push_back(std::move(cb)); }
    void add_binary_callback(BinaryCallback cb) { binary_cbs_.push_back(std::move(cb)); }
    void add_text_callback(TextCallback cb) { text_cbs_.push_back(std::move(cb)); }
    void add_ping_callback(PingCallback cb) { ping_cbs_.push_back(std::move(cb)); }

 protected:
    void on_receive(const RHMessage &msg);

    RHComponent *rh_{nullptr};
    bool rolling_code_{false};
    uint32_t ping_interval_ms_{60000};
    uint32_t last_ping_ms_{0};

    std::vector<SensorCallback> sensor_cbs_;
    std::vector<BinaryCallback> binary_cbs_;
    std::vector<TextCallback> text_cbs_;
    std::vector<PingCallback> ping_cbs_;

    // Rolling code (anti-replay)
    std::map<uint8_t, uint32_t> rolling_codes_;
    uint32_t my_rolling_code_{0};
};

}  // namespace radiohead
}  // namespace esphome
