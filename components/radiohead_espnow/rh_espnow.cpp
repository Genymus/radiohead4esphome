#include "rh_espnow.h"

#if defined(USE_ESP32) || defined(CONFIG_IDF_TARGET_ESP32) || \
    defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3) || \
    defined(CONFIG_IDF_TARGET_ESP32S2)

#include "esphome/core/log.h"
#include <cstring>

namespace esphome {
namespace radiohead {

static const char *const TAG_EN = "rh_espnow";

RHEspNowDriver *RHEspNowDriver::instance_ = nullptr;

// ────────────────────────────────────────────────────────────────────────────
// Static receive callback (registered with ESP-NOW)
// ────────────────────────────────────────────────────────────────────────────

void RHEspNowDriver::espnow_recv_cb(const esp_now_recv_info_t *info,
                                    const uint8_t *data, int len) {
    if (instance_ != nullptr)
        instance_->on_recv(data, len);
}

void RHEspNowDriver::on_recv(const uint8_t *data, int len) {
    if (len <= 0 || (size_t)len > MAX_PKT)
        return;
    uint8_t next = (rx_head_ + 1) % RX_QUEUE_DEPTH;
    if (next == rx_tail_)
        return;  // queue full, drop
    memcpy(rx_queue_[rx_head_].data, data, len);
    rx_queue_[rx_head_].len = (uint8_t)len;
    rx_head_ = next;
}

// ────────────────────────────────────────────────────────────────────────────
// Init
// ────────────────────────────────────────────────────────────────────────────

bool RHEspNowDriver::init() {
    instance_ = this;

    // Ensure Wi-Fi is initialised in station mode (required for ESP-NOW)
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK && err != ESP_ERR_WIFI_INIT_STATE) {
        ESP_LOGE(TAG_EN, "esp_wifi_init failed: %d", err);
        return false;
    }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();
    esp_wifi_set_channel(channel_, WIFI_SECOND_CHAN_NONE);

    err = esp_now_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG_EN, "esp_now_init failed: %d", err);
        return false;
    }

    err = esp_now_register_recv_cb(espnow_recv_cb);
    if (err != ESP_OK) {
        ESP_LOGE(TAG_EN, "register recv cb failed: %d", err);
        return false;
    }

    // Add broadcast peer
    esp_now_peer_info_t peer{};
    memset(peer.peer_addr, 0xFF, 6);
    peer.channel = channel_;
    peer.encrypt = false;
    err = esp_now_add_peer(&peer);
    if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) {
        ESP_LOGE(TAG_EN, "add_peer failed: %d", err);
        return false;
    }

    ESP_LOGD(TAG_EN, "ESP-NOW driver ready on channel %u", channel_);
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Driver interface
// ────────────────────────────────────────────────────────────────────────────

bool RHEspNowDriver::available() {
    return rx_head_ != rx_tail_;
}

uint8_t RHEspNowDriver::recv_raw(uint8_t *buf, uint8_t buf_len) {
    if (rx_head_ == rx_tail_)
        return 0;
    Packet &pkt = rx_queue_[rx_tail_];
    uint8_t copy = (pkt.len < buf_len) ? pkt.len : buf_len;
    memcpy(buf, pkt.data, copy);
    rx_tail_ = (rx_tail_ + 1) % RX_QUEUE_DEPTH;
    return copy;
}

bool RHEspNowDriver::send_raw(const uint8_t *data, uint8_t len) {
    static const uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    esp_err_t err = esp_now_send(broadcast, data, len);
    if (err != ESP_OK) {
        ESP_LOGW(TAG_EN, "send failed: %d", err);
        return false;
    }
    return true;
}

void RHEspNowDriver::dump_config() {
    ESP_LOGCONFIG(TAG_EN, "  Transport : ESP-NOW (channel %u)", channel_);
}

}  // namespace radiohead
}  // namespace esphome

#endif  // USE_ESP32 / CONFIG_IDF_TARGET_ESP32*
