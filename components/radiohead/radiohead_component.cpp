#include "radiohead_component.h"

#ifdef CONFIG_IDF_TARGET_ESP32
#include "esp_random.h"
#endif

namespace esphome {
namespace radiohead {

static const char *const TAG = "radiohead";

// ────────────────────────────────────────────────────────────────────────────
// RHCryptoProvider default nonce generator
// ────────────────────────────────────────────────────────────────────────────

void RHCryptoProvider::generate_nonce(uint8_t *nonce) {
    size_t len = nonce_len();
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S3) || \
    defined(CONFIG_IDF_TARGET_ESP32C3) || defined(CONFIG_IDF_TARGET_ESP32S2)
    // ESP32 hardware true-random number generator
    for (size_t i = 0; i < len; i += 4) {
        uint32_t rnd = esp_random();
        size_t copy = std::min((size_t)4, len - i);
        memcpy(nonce + i, &rnd, copy);
    }
#else
    // Fall back to pseudo-random (seeded at startup)
    for (size_t i = 0; i < len; i++) {
        nonce[i] = (uint8_t)(random() & 0xFF);
    }
#endif
}

// ────────────────────────────────────────────────────────────────────────────
// RHComponent lifecycle
// ────────────────────────────────────────────────────────────────────────────

void RHComponent::setup() {
    if (driver_ == nullptr) {
        ESP_LOGE(TAG, "No driver configured!");
        mark_failed();
        return;
    }
    if (!driver_->init()) {
        ESP_LOGE(TAG, "Driver init failed");
        mark_failed();
        return;
    }
    driver_->set_node_address(node_address_);
    driver_->set_network_id(network_id_);
    ESP_LOGI(TAG, "RadioHead ready – node 0x%02X, network %u", node_address_, network_id_);
}

void RHComponent::loop() {
    if (driver_ == nullptr || is_failed())
        return;
    if (!driver_->available())
        return;

    uint8_t len = driver_->recv_raw(rx_buf_, sizeof(rx_buf_));
    if (len == 0)
        return;

    RHMessage msg;
    if (!parse_frame(rx_buf_, len, msg)) {
        ESP_LOGV(TAG, "Frame parse error (len=%u)", len);
        return;
    }
    // Accept broadcast or messages addressed to us
    if (msg.to != RH_BROADCAST_ADDRESS && msg.to != node_address_)
        return;

    // Decrypt if needed
    if ((msg.flags & RH_FLAGS_ENCRYPTED) && crypto_ != nullptr) {
        const size_t nlen = crypto_->nonce_len();
        if (msg.payload_len < nlen) {
            ESP_LOGW(TAG, "Encrypted frame too short");
            return;
        }
        const uint8_t *nonce = msg.payload;
        const uint8_t *cipher = msg.payload + nlen;
        size_t cipher_len = msg.payload_len - nlen;
        uint8_t plain[RH_MAX_PAYLOAD_LEN];
        // Use header bytes as AAD for AEAD schemes
        uint8_t aad[4] = {msg.to, msg.from, msg.id, msg.flags};
        crypto_->set_aad(aad, sizeof(aad));
        size_t plain_len = crypto_->decrypt(cipher, cipher_len, plain, sizeof(plain), nonce);
        if (plain_len == 0) {
            ESP_LOGW(TAG, "Decryption / authentication failed");
            return;
        }
        memcpy(msg.payload, plain, plain_len);
        msg.payload_len = (uint8_t)plain_len;
        msg.flags &= ~RH_FLAGS_ENCRYPTED;
    }

    dispatch_receive(msg);
}

void RHComponent::dump_config() {
    ESP_LOGCONFIG(TAG, "RadioHead:");
    ESP_LOGCONFIG(TAG, "  Node address : 0x%02X (%u)", node_address_, node_address_);
    ESP_LOGCONFIG(TAG, "  Network ID   : %u", network_id_);
    if (crypto_ != nullptr)
        ESP_LOGCONFIG(TAG, "  Encryption   : enabled (overhead=%u B)", (unsigned)crypto_->overhead());
    else
        ESP_LOGCONFIG(TAG, "  Encryption   : disabled");
}

// ────────────────────────────────────────────────────────────────────────────
// Send
// ────────────────────────────────────────────────────────────────────────────

bool RHComponent::send(const uint8_t *data, uint8_t len, uint8_t to, uint8_t flags) {
    if (driver_ == nullptr || is_failed())
        return false;
    if (len > driver_->max_payload_len()) {
        ESP_LOGW(TAG, "Payload too large (%u > %u)", len, driver_->max_payload_len());
        return false;
    }

    RHMessage msg;
    msg.to = to;
    msg.from = node_address_;
    msg.id = ++msg_id_counter_;
    msg.flags = flags & RH_FLAGS_APP_MASK;

    if (crypto_ != nullptr) {
        // Prepend nonce then ciphertext in payload
        const size_t nlen = crypto_->nonce_len();
        const size_t overhead = crypto_->overhead();
        if (nlen + len + overhead > RH_MAX_PAYLOAD_LEN) {
            ESP_LOGW(TAG, "Payload too large after encryption");
            return false;
        }
        uint8_t *nonce_dst = msg.payload;
        uint8_t *cipher_dst = msg.payload + nlen;
        crypto_->generate_nonce(nonce_dst);
        uint8_t aad[4] = {msg.to, msg.from, msg.id, (uint8_t)(msg.flags | RH_FLAGS_ENCRYPTED)};
        crypto_->set_aad(aad, sizeof(aad));
        size_t cipher_len = crypto_->encrypt(data, len, cipher_dst,
                                             RH_MAX_PAYLOAD_LEN - nlen, nonce_dst);
        if (cipher_len == 0) {
            ESP_LOGE(TAG, "Encryption failed");
            return false;
        }
        msg.payload_len = (uint8_t)(nlen + cipher_len);
        msg.flags |= RH_FLAGS_ENCRYPTED;
    } else {
        memcpy(msg.payload, data, len);
        msg.payload_len = len;
    }

    bool ok = frame_and_send(msg);
    for (auto &cb : send_complete_callbacks_)
        cb(ok);
    return ok;
}

// ────────────────────────────────────────────────────────────────────────────
// Internal framing
//
// Wire format (all bytes):
//   [0..3]  preamble = 0xB3 0x8B 0x6B 0x2A (little-endian 0x2A6B8BB3)
//   [4]     length   = number of bytes that follow (header + payload)
//   [5]     to       – destination address
//   [6]     from     – source address
//   [7]     id       – message counter
//   [8]     flags    – control bits
//   [9..N]  payload
//   [N+1..N+2] CRC-16 (CCITT) over bytes [5..N] (header + payload)
// ────────────────────────────────────────────────────────────────────────────

static uint16_t crc16_ccitt(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000)
                crc = (crc << 1) ^ 0x1021;
            else
                crc <<= 1;
        }
    }
    return crc;
}

bool RHComponent::frame_and_send(const RHMessage &msg) {
    uint8_t *p = tx_buf_;
    // Preamble
    p[0] = 0xB3; p[1] = 0x8B; p[2] = 0x6B; p[3] = 0x2A;
    // Length field = header(4) + payload
    uint8_t body_len = 4 + msg.payload_len;
    p[4] = body_len;
    // Header
    p[5] = msg.to;
    p[6] = msg.from;
    p[7] = msg.id;
    p[8] = msg.flags;
    // Payload
    memcpy(p + 9, msg.payload, msg.payload_len);
    // CRC over header + payload
    uint16_t crc = crc16_ccitt(p + 5, body_len);
    p[9 + msg.payload_len] = (uint8_t)(crc >> 8);
    p[10 + msg.payload_len] = (uint8_t)(crc & 0xFF);

    uint8_t total = 5 + body_len + 2;
    return driver_->send_raw(tx_buf_, total);
}

bool RHComponent::parse_frame(const uint8_t *buf, uint8_t len, RHMessage &msg) {
    // Minimum: preamble(4) + length(1) + header(4) + crc(2) = 11
    if (len < 11)
        return false;
    // Validate preamble
    if (buf[0] != 0xB3 || buf[1] != 0x8B || buf[2] != 0x6B || buf[3] != 0x2A)
        return false;
    uint8_t body_len = buf[4];
    if ((size_t)(5 + body_len + 2) > len)
        return false;
    // Validate CRC
    uint16_t expected = crc16_ccitt(buf + 5, body_len);
    uint16_t got = ((uint16_t)buf[5 + body_len] << 8) | buf[5 + body_len + 1];
    if (expected != got)
        return false;
    // Parse header
    msg.to = buf[5];
    msg.from = buf[6];
    msg.id = buf[7];
    msg.flags = buf[8];
    uint8_t payload_len = body_len - 4;
    if (payload_len > RH_MAX_PAYLOAD_LEN)
        return false;
    memcpy(msg.payload, buf + 9, payload_len);
    msg.payload_len = payload_len;
    return true;
}

// ────────────────────────────────────────────────────────────────────────────
// Dispatch
// ────────────────────────────────────────────────────────────────────────────

void RHComponent::dispatch_receive(const RHMessage &msg) {
    ESP_LOGD(TAG, "RX from=0x%02X id=%u len=%u rssi=%d", msg.from, msg.id, msg.payload_len, msg.rssi);
    for (auto &cb : receive_callbacks_)
        cb(msg);
}

}  // namespace radiohead
}  // namespace esphome
