#pragma once

#include "esphome/core/component.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"
#include <vector>
#include <functional>
#include <cstdint>
#include <cstring>

namespace esphome {
namespace radiohead {

// ────────────────────────────────────────────────────────────────────────────
// Constants
// ────────────────────────────────────────────────────────────────────────────

static constexpr uint8_t RH_BROADCAST_ADDRESS = 0xFF;
static constexpr uint8_t RH_MANAGER_ADDRESS_INVALID = 0x00;
static constexpr uint8_t RH_MAX_PAYLOAD_LEN = 251;
static constexpr uint8_t RH_HEADER_LEN = 4;  // to, from, id, flags
static constexpr uint8_t RH_MAX_MESSAGE_LEN = RH_MAX_PAYLOAD_LEN + RH_HEADER_LEN;

// Message flag bits
static constexpr uint8_t RH_FLAGS_ACK = 0x80;     // Acknowledge
static constexpr uint8_t RH_FLAGS_RETRY = 0x40;   // Retransmission
static constexpr uint8_t RH_FLAGS_ENCRYPTED = 0x20;  // Payload is encrypted
static constexpr uint8_t RH_FLAGS_APP_MASK = 0x0F;   // Application-defined bits

// Preamble marker for framed transports
static constexpr uint32_t RH_PREAMBLE = 0xB38B6B2A;

// ────────────────────────────────────────────────────────────────────────────
// Message structure
// ────────────────────────────────────────────────────────────────────────────

struct RHMessage {
    uint8_t to{RH_BROADCAST_ADDRESS};
    uint8_t from{0x00};
    uint8_t id{0x00};
    uint8_t flags{0x00};
    uint8_t payload[RH_MAX_PAYLOAD_LEN]{};
    uint8_t payload_len{0};
    int8_t rssi{0};   // RSSI in dBm (filled by drivers that support it)
    int8_t snr{0};    // SNR in dB (filled by LoRa drivers)
};

// ────────────────────────────────────────────────────────────────────────────
// Crypto provider interface
// ────────────────────────────────────────────────────────────────────────────

class RHCryptoProvider {
 public:
    virtual ~RHCryptoProvider() = default;

    // Encrypt `plain` into `cipher`. `nonce` must point to `nonce_len()` bytes.
    // Returns actual ciphertext length (including any auth tag), or 0 on error.
    virtual size_t encrypt(const uint8_t *plain, size_t plain_len,
                           uint8_t *cipher, size_t cipher_max,
                           const uint8_t *nonce) = 0;

    // Decrypt and verify `cipher` into `plain`. Returns decrypted length or 0.
    virtual size_t decrypt(const uint8_t *cipher, size_t cipher_len,
                           uint8_t *plain, size_t plain_max,
                           const uint8_t *nonce) = 0;

    // Additional data for AEAD (header bytes); default: none
    virtual void set_aad(const uint8_t * /*aad*/, size_t /*aad_len*/) {}

    // Overhead added by encryption (auth tag etc.)
    virtual size_t overhead() const = 0;

    // Required nonce length
    virtual size_t nonce_len() const = 0;

    // Cryptographically-secure random nonce generation (default: PRNG)
    virtual void generate_nonce(uint8_t *nonce);
};

// ────────────────────────────────────────────────────────────────────────────
// Base driver interface
// ────────────────────────────────────────────────────────────────────────────

class RHDriver {
 public:
    virtual ~RHDriver() = default;

    // Called once during setup
    virtual bool init() = 0;

    // Send raw bytes (headers already applied by RHComponent)
    virtual bool send_raw(const uint8_t *data, uint8_t len) = 0;

    // True if a complete frame is ready to read
    virtual bool available() = 0;

    // Read one frame into `buf`; returns actual length or 0 on error
    virtual uint8_t recv_raw(uint8_t *buf, uint8_t buf_len) = 0;

    // Optional: enter low-power modes
    virtual bool set_mode_idle() { return true; }
    virtual bool set_mode_rx() { return true; }
    virtual bool set_mode_sleep() { return true; }

    // Node address used at the driver level (framing)
    virtual void set_node_address(uint8_t addr) { node_address_ = addr; }
    virtual uint8_t get_node_address() const { return node_address_; }

    // Network/channel ID
    virtual void set_network_id(uint8_t id) { network_id_ = id; }
    virtual uint8_t get_network_id() const { return network_id_; }

    // Optional maximum transmission unit for the driver
    virtual uint8_t max_payload_len() const { return RH_MAX_PAYLOAD_LEN; }

 protected:
    uint8_t node_address_{0x01};
    uint8_t network_id_{100};
};

// ────────────────────────────────────────────────────────────────────────────
// Callback types
// ────────────────────────────────────────────────────────────────────────────

using RHReceiveCallback = std::function<void(const RHMessage &msg)>;
using RHSendCompleteCallback = std::function<void(bool success)>;

// ────────────────────────────────────────────────────────────────────────────
// Main RadioHead ESPHome Component
// ────────────────────────────────────────────────────────────────────────────

class RHComponent : public Component {
 public:
    // ── Component lifecycle ──────────────────────────────────────────────────
    void setup() override;
    void loop() override;
    void dump_config() override;
    float get_setup_priority() const override { return setup_priority::BUS; }

    // ── Configuration setters (called from generated code) ───────────────────
    void set_node_address(uint8_t addr) { node_address_ = addr; }
    void set_network_id(uint8_t id) { network_id_ = id; }
    void set_driver(RHDriver *driver) { driver_ = driver; }
    void set_crypto(RHCryptoProvider *crypto) { crypto_ = crypto; }

    // ── Getters ──────────────────────────────────────────────────────────────
    uint8_t get_node_address() const { return node_address_; }
    uint8_t get_network_id() const { return network_id_; }
    RHDriver *get_driver() { return driver_; }
    RHCryptoProvider *get_crypto() { return crypto_; }

    // ── Send API ─────────────────────────────────────────────────────────────
    bool send(const uint8_t *data, uint8_t len,
              uint8_t to = RH_BROADCAST_ADDRESS, uint8_t flags = 0x00);

    // ── Callback registration ────────────────────────────────────────────────
    void add_on_receive_callback(RHReceiveCallback callback) {
        receive_callbacks_.push_back(std::move(callback));
    }
    void add_on_send_complete_callback(RHSendCompleteCallback callback) {
        send_complete_callbacks_.push_back(std::move(callback));
    }

 protected:
    // Frame a message and hand it to the driver
    bool frame_and_send(const RHMessage &msg);
    // Parse a raw frame into a message
    bool parse_frame(const uint8_t *buf, uint8_t len, RHMessage &msg);
    // Fire all receive callbacks
    void dispatch_receive(const RHMessage &msg);

    uint8_t node_address_{0x01};
    uint8_t network_id_{100};
    uint8_t msg_id_counter_{0};

    RHDriver *driver_{nullptr};
    RHCryptoProvider *crypto_{nullptr};

    std::vector<RHReceiveCallback> receive_callbacks_;
    std::vector<RHSendCompleteCallback> send_complete_callbacks_;

    // Scratch buffers to avoid heap allocation in hot path
    uint8_t tx_buf_[RH_MAX_MESSAGE_LEN + 12]{};  // +12 for nonce prefix
    uint8_t rx_buf_[RH_MAX_MESSAGE_LEN + 12]{};
};

}  // namespace radiohead
}  // namespace esphome
