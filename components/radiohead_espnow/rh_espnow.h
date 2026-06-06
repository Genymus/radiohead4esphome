#pragma once

#include "esphome/core/component.h"
#include "esphome/components/radiohead/radiohead_component.h"

#if defined(USE_ESP32) || defined(CONFIG_IDF_TARGET_ESP32) || \
    defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3) || \
    defined(CONFIG_IDF_TARGET_ESP32S2)

#include "esp_now.h"
#include "esp_wifi.h"

namespace esphome {
namespace radiohead {

/**
 * ESP-NOW transport driver for RadioHead.
 *
 * Broadcasts raw frames using ESP-NOW to the Wi-Fi broadcast MAC address.
 * All peers on the same Wi-Fi channel and PMK receive and process the frames;
 * address filtering is handled at the RHComponent level.
 *
 * Maximum payload: 250 bytes (ESP-NOW limit is 250 B; we use 1 byte for length).
 */
class RHEspNowDriver : public RHDriver, public Component {
 public:
    void set_channel(uint8_t ch) { channel_ = ch; }

    // ── RHDriver interface ────────────────────────────────────────────────────
    bool init() override;
    bool send_raw(const uint8_t *data, uint8_t len) override;
    bool available() override;
    uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) override;
    uint8_t max_payload_len() const override { return 250; }

    // ── Component ─────────────────────────────────────────────────────────────
    void setup() override {}
    void loop() override {}
    void dump_config() override;

    // Called by the static ESP-NOW receive callback
    void on_recv(const uint8_t *data, int len);

 protected:
    static constexpr size_t RX_QUEUE_DEPTH = 4;
    static constexpr size_t MAX_PKT = 250;

    uint8_t channel_{1};

    struct Packet {
        uint8_t data[MAX_PKT];
        uint8_t len;
    };

    Packet rx_queue_[RX_QUEUE_DEPTH]{};
    volatile uint8_t rx_head_{0};
    volatile uint8_t rx_tail_{0};

    static RHEspNowDriver *instance_;  // singleton for static callback
    static void espnow_recv_cb(const esp_now_recv_info_t *info,
                               const uint8_t *data, int len);
};

}  // namespace radiohead
}  // namespace esphome

#endif  // USE_ESP32 / CONFIG_IDF_TARGET_ESP32*
