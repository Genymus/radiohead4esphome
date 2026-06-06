#pragma once

#include "esphome/core/component.h"
#include "esphome/components/radiohead/radiohead_component.h"
#include <array>
#include <cstring>

// ────────────────────────────────────────────────────────────────────────────
// ESP32 hardware crypto support
// ────────────────────────────────────────────────────────────────────────────
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S3) || \
    defined(CONFIG_IDF_TARGET_ESP32C3)
  #define RH_HAVE_ESP32_HW_AES 1
  #include "mbedtls/gcm.h"
  #include "mbedtls/aes.h"
  #include "mbedtls/sha256.h"
#else
  #define RH_HAVE_ESP32_HW_AES 0
#endif

namespace esphome {
namespace radiohead {

// ────────────────────────────────────────────────────────────────────────────
// Algorithm IDs (must match Python enum in __init__.py)
// ────────────────────────────────────────────────────────────────────────────
enum class RHCryptoAlgorithm : uint8_t {
    CHACHA20_POLY1305 = 0,
    AES_256_GCM = 1,
    AES_128_GCM = 2,
    AES_256_CTR_HMAC = 3,
    BLAKE2S_MAC = 4,
};

// ────────────────────────────────────────────────────────────────────────────
// ChaCha20-Poly1305 AEAD
// ────────────────────────────────────────────────────────────────────────────

class RHChaCha20Poly1305 : public RHCryptoProvider {
 public:
    static constexpr size_t KEY_LEN = 32;
    static constexpr size_t NONCE_LEN = 12;
    static constexpr size_t TAG_LEN = 16;

    void set_key(const uint8_t *key) { memcpy(key_, key, KEY_LEN); }

    size_t encrypt(const uint8_t *plain, size_t plain_len,
                   uint8_t *cipher, size_t cipher_max,
                   const uint8_t *nonce) override;

    size_t decrypt(const uint8_t *cipher, size_t cipher_len,
                   uint8_t *plain, size_t plain_max,
                   const uint8_t *nonce) override;

    void set_aad(const uint8_t *aad, size_t aad_len) override {
        aad_ = aad;
        aad_len_ = aad_len;
    }

    size_t overhead() const override { return TAG_LEN; }
    size_t nonce_len() const override { return NONCE_LEN; }

 protected:
    uint8_t key_[KEY_LEN]{};
    const uint8_t *aad_{nullptr};
    size_t aad_len_{0};

    // Internal helpers
    static void chacha20_block(uint32_t out[16], const uint32_t state[16]);
    static void chacha20_keystream(uint8_t *stream, size_t len,
                                   const uint8_t key[32], const uint8_t nonce[12],
                                   uint32_t counter);
    static void poly1305_auth(uint8_t tag[16], const uint8_t *msg, size_t msg_len,
                              const uint8_t key[32]);
};

// ────────────────────────────────────────────────────────────────────────────
// AES-GCM (uses mbedTLS / ESP32 hardware acceleration where available)
// ────────────────────────────────────────────────────────────────────────────

class RHAesGcm : public RHCryptoProvider {
 public:
    static constexpr size_t NONCE_LEN = 12;
    static constexpr size_t TAG_LEN = 16;

    void set_key(const uint8_t *key, size_t key_len);

    size_t encrypt(const uint8_t *plain, size_t plain_len,
                   uint8_t *cipher, size_t cipher_max,
                   const uint8_t *nonce) override;

    size_t decrypt(const uint8_t *cipher, size_t cipher_len,
                   uint8_t *plain, size_t plain_max,
                   const uint8_t *nonce) override;

    void set_aad(const uint8_t *aad, size_t aad_len) override {
        aad_ = aad;
        aad_len_ = aad_len;
    }

    size_t overhead() const override { return TAG_LEN; }
    size_t nonce_len() const override { return NONCE_LEN; }

    ~RHAesGcm();

 protected:
    uint8_t key_[32]{};
    size_t key_len_{32};
    const uint8_t *aad_{nullptr};
    size_t aad_len_{0};

#if RH_HAVE_ESP32_HW_AES
    mbedtls_gcm_context gcm_ctx_{};
    bool ctx_init_{false};
#endif
};

// ────────────────────────────────────────────────────────────────────────────
// BLAKE2s (256-bit hash, used as MAC here)
// ────────────────────────────────────────────────────────────────────────────

class RHBLAKE2s {
 public:
    static constexpr size_t DIGEST_LEN = 32;
    static constexpr size_t BLOCK_LEN = 64;
    static constexpr size_t KEY_LEN = 32;

    // Keyed hash (MAC)
    static void hash(const uint8_t *key, size_t key_len,
                     const uint8_t *data, size_t data_len,
                     uint8_t out[DIGEST_LEN]);

    // Unkeyed hash
    static void hash(const uint8_t *data, size_t data_len,
                     uint8_t out[DIGEST_LEN]);

 protected:
    static const uint32_t IV[8];
    static const uint8_t SIGMA[10][16];

    struct State {
        uint32_t h[8];
        uint32_t t[2];
        uint32_t f[2];
        uint8_t buf[BLOCK_LEN];
        size_t buflen;
        uint8_t outlen;
    };

    static void init(State &s, const uint8_t *key, uint8_t key_len, uint8_t out_len);
    static void compress(State &s, const uint8_t block[BLOCK_LEN], bool last);
    static void update(State &s, const uint8_t *data, size_t len);
    static void finalize(State &s, uint8_t *out);
};

// ────────────────────────────────────────────────────────────────────────────
// Curve25519 Diffie-Hellman
// ────────────────────────────────────────────────────────────────────────────

class RHCurve25519 {
 public:
    // Generate a key pair.  private_key = 32 random bytes (will be clamped).
    static void generate_keypair(uint8_t private_key[32], uint8_t public_key[32]);

    // Compute shared secret from own private key and peer's public key.
    static bool shared_secret(const uint8_t private_key[32],
                               const uint8_t peer_public_key[32],
                               uint8_t shared[32]);

    // Low-level scalar multiplication on Curve25519 (X25519)
    static void x25519(const uint8_t scalar[32], const uint8_t point[32],
                       uint8_t result[32]);

 protected:
    // Field arithmetic mod 2^255 - 19 using 10 * 26/25-bit limbs
    using Fe = int32_t[10];
    static void fe_0(Fe h);
    static void fe_1(Fe h);
    static void fe_copy(Fe h, const Fe f);
    static void fe_add(Fe h, const Fe f, const Fe g);
    static void fe_sub(Fe h, const Fe f, const Fe g);
    static void fe_mul(Fe h, const Fe f, const Fe g);
    static void fe_sq(Fe h, const Fe f);
    static void fe_invert(Fe out, const Fe z);
    static void fe_frombytes(Fe h, const uint8_t *s);
    static void fe_tobytes(uint8_t *s, const Fe h);
    static void fe_cswap(Fe f, Fe g, uint32_t b);
    static void clamp(uint8_t k[32]);
};

// ────────────────────────────────────────────────────────────────────────────
// ESPHome component wrapping all crypto providers
// ────────────────────────────────────────────────────────────────────────────

class RHCryptoComponent : public Component {
 public:
    void set_algorithm(uint8_t algo) { algorithm_ = static_cast<RHCryptoAlgorithm>(algo); }
    void set_key(const std::vector<uint8_t> &key) { key_ = key; }

    void setup() override;
    void dump_config() override;

 protected:
    RHCryptoAlgorithm algorithm_{RHCryptoAlgorithm::CHACHA20_POLY1305};
    std::vector<uint8_t> key_;

    // Allocated provider (lifetime = component lifetime)
    RHCryptoProvider *provider_{nullptr};
};

}  // namespace radiohead
}  // namespace esphome
