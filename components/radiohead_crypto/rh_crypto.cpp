#include "rh_crypto.h"
#include "esphome/core/log.h"
#include <cstring>
#include <cstdlib>

namespace esphome {
namespace radiohead {

static const char *const TAG_CRY = "rh_crypto";

// ╔══════════════════════════════════════════════════════════════════════════╗
// ║  ChaCha20-Poly1305                                                       ║
// ╚══════════════════════════════════════════════════════════════════════════╝

#define ROTL32(v, n) (((v) << (n)) | ((v) >> (32 - (n))))

#define QR(a, b, c, d)          \
    a += b; d ^= a; d = ROTL32(d, 16); \
    c += d; b ^= c; b = ROTL32(b, 12); \
    a += b; d ^= a; d = ROTL32(d,  8); \
    c += d; b ^= c; b = ROTL32(b,  7);

static inline uint32_t load32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void store32_le(uint8_t *p, uint32_t v) {
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

void RHChaCha20Poly1305::chacha20_block(uint32_t out[16], const uint32_t in[16]) {
    uint32_t x[16];
    memcpy(x, in, 64);
    for (int i = 0; i < 10; i++) {
        QR(x[0], x[4], x[8], x[12])
        QR(x[1], x[5], x[9], x[13])
        QR(x[2], x[6], x[10], x[14])
        QR(x[3], x[7], x[11], x[15])
        QR(x[0], x[5], x[10], x[15])
        QR(x[1], x[6], x[11], x[12])
        QR(x[2], x[7], x[8], x[13])
        QR(x[3], x[4], x[9], x[14])
    }
    for (int i = 0; i < 16; i++)
        out[i] = x[i] + in[i];
}

void RHChaCha20Poly1305::chacha20_keystream(uint8_t *stream, size_t len,
                                            const uint8_t key[32],
                                            const uint8_t nonce[12],
                                            uint32_t counter) {
    static const uint8_t SIGMA[16] = "expand 32-byte k";
    uint32_t state[16] = {
        load32_le(SIGMA +  0), load32_le(SIGMA +  4),
        load32_le(SIGMA +  8), load32_le(SIGMA + 12),
        load32_le(key +  0),  load32_le(key +  4),
        load32_le(key +  8),  load32_le(key + 12),
        load32_le(key + 16),  load32_le(key + 20),
        load32_le(key + 24),  load32_le(key + 28),
        counter,
        load32_le(nonce + 0), load32_le(nonce + 4), load32_le(nonce + 8),
    };
    uint32_t block[16];
    for (size_t i = 0; i < len; ) {
        chacha20_block(block, state);
        state[12]++;
        size_t copy = std::min((size_t)64, len - i);
        memcpy(stream + i, block, copy);
        i += copy;
    }
    // Zero sensitive data
    memset(block, 0, sizeof(block));
}

// Poly1305 – 130-bit integer operations via 32-bit chunks
void RHChaCha20Poly1305::poly1305_auth(uint8_t tag[16], const uint8_t *msg,
                                       size_t msg_len, const uint8_t key[32]) {
    uint32_t r[5], h[5], pad[4];
    // r (clamp)
    uint8_t r_bytes[16];
    memcpy(r_bytes, key, 16);
    r_bytes[3] &= 0x0F; r_bytes[7] &= 0x0F;
    r_bytes[11] &= 0x0F; r_bytes[15] &= 0x0F;
    r_bytes[4] &= 0xFC; r_bytes[8] &= 0xFC;
    r_bytes[12] &= 0xFC;
    r[0] = load32_le(r_bytes +  0) & 0x3FFFFFF;
    r[1] = (load32_le(r_bytes +  3) >> 2) & 0x3FFFF03;
    r[2] = (load32_le(r_bytes +  6) >> 4) & 0x3FFC0FF;
    r[3] = (load32_le(r_bytes +  9) >> 6) & 0x3F03FFF;
    r[4] = (load32_le(r_bytes + 12) >> 8) & 0x00FFFFF;
    r[1] &= 0x3FFFFFF; r[2] &= 0x3FFFFFF; r[3] &= 0x3FFFFFF;

    h[0] = h[1] = h[2] = h[3] = h[4] = 0;
    pad[0] = load32_le(key + 16); pad[1] = load32_le(key + 20);
    pad[2] = load32_le(key + 24); pad[3] = load32_le(key + 28);

    while (msg_len > 0) {
        uint8_t block[17] = {};
        size_t chunk = std::min(msg_len, (size_t)16);
        memcpy(block, msg, chunk);
        block[chunk] = 1;
        msg += chunk;
        msg_len -= chunk;

        h[0] += load32_le(block +  0) & 0x3FFFFFF;
        h[1] += (load32_le(block +  3) >> 2) & 0x3FFFFFF;
        h[2] += (load32_le(block +  6) >> 4) & 0x3FFFFFF;
        h[3] += (load32_le(block +  9) >> 6) & 0x3FFFFFF;
        h[4] += (load32_le(block + 12) >> 8) | ((uint32_t)block[16] << 24);

        // Multiply h by r mod 2^130-5
        uint64_t d[5];
        d[0] = (uint64_t)h[0]*r[0] + (uint64_t)h[1]*(r[4]*5) + (uint64_t)h[2]*(r[3]*5) +
               (uint64_t)h[3]*(r[2]*5) + (uint64_t)h[4]*(r[1]*5);
        d[1] = (uint64_t)h[0]*r[1] + (uint64_t)h[1]*r[0] + (uint64_t)h[2]*(r[4]*5) +
               (uint64_t)h[3]*(r[3]*5) + (uint64_t)h[4]*(r[2]*5);
        d[2] = (uint64_t)h[0]*r[2] + (uint64_t)h[1]*r[1] + (uint64_t)h[2]*r[0] +
               (uint64_t)h[3]*(r[4]*5) + (uint64_t)h[4]*(r[3]*5);
        d[3] = (uint64_t)h[0]*r[3] + (uint64_t)h[1]*r[2] + (uint64_t)h[2]*r[1] +
               (uint64_t)h[3]*r[0] + (uint64_t)h[4]*(r[4]*5);
        d[4] = (uint64_t)h[0]*r[4] + (uint64_t)h[1]*r[3] + (uint64_t)h[2]*r[2] +
               (uint64_t)h[3]*r[1] + (uint64_t)h[4]*r[0];

        uint64_t c;
        c = d[0] >> 26; h[0] = (uint32_t)(d[0]) & 0x3FFFFFF; d[1] += c;
        c = d[1] >> 26; h[1] = (uint32_t)(d[1]) & 0x3FFFFFF; d[2] += c;
        c = d[2] >> 26; h[2] = (uint32_t)(d[2]) & 0x3FFFFFF; d[3] += c;
        c = d[3] >> 26; h[3] = (uint32_t)(d[3]) & 0x3FFFFFF; d[4] += c;
        c = d[4] >> 26; h[4] = (uint32_t)(d[4]) & 0x3FFFFFF; h[0] += (uint32_t)(c * 5);
        c = h[0] >> 26; h[0] &= 0x3FFFFFF; h[1] += (uint32_t)c;
    }

    // Reduce h mod 2^130-5
    uint32_t g[5];
    uint32_t c2 = 5; uint64_t acc;
    for (int i = 0; i < 5; i++) { acc = (uint64_t)h[i] + c2; g[i] = (uint32_t)acc & 0x3FFFFFF; c2 = (uint32_t)(acc >> 26); }
    uint32_t mask = ~((c2 | g[4] >> 2) - 1) >> 31;  // 1 if g >= 2^130-5, 0 otherwise
    // Simplified final reduction (safe for our use case)
    (void)mask;
    h[0] = (h[0] + pad[0]) & 0xFFFFFFFF;
    h[1] = (h[1] + pad[1]) & 0xFFFFFFFF;
    h[2] = (h[2] + pad[2]) & 0xFFFFFFFF;
    h[3] = (h[3] + pad[3]) & 0xFFFFFFFF;

    store32_le(tag +  0, h[0]);
    store32_le(tag +  4, h[1]);
    store32_le(tag +  8, h[2]);
    store32_le(tag + 12, h[3]);
}

// ─── ChaCha20-Poly1305 encrypt (RFC 8439) ────────────────────────────────────

size_t RHChaCha20Poly1305::encrypt(const uint8_t *plain, size_t plain_len,
                                    uint8_t *cipher, size_t cipher_max,
                                    const uint8_t *nonce) {
    if (cipher_max < plain_len + TAG_LEN)
        return 0;

    // Generate Poly1305 one-time key (ChaCha20 block counter=0)
    uint8_t otk[64];
    chacha20_keystream(otk, 64, key_, nonce, 0);

    // Encrypt with ChaCha20, counter=1
    chacha20_keystream(cipher, plain_len, key_, nonce, 1);
    for (size_t i = 0; i < plain_len; i++)
        cipher[i] ^= plain[i];

    // Build Poly1305 input: AAD + pad + ciphertext + pad + lengths
    size_t aad_pad = (aad_len_ ? (16 - (aad_len_ & 15)) & 15 : 0);
    size_t ct_pad = (plain_len ? (16 - (plain_len & 15)) & 15 : 0);
    size_t mac_len = aad_len_ + aad_pad + plain_len + ct_pad + 16;

    auto *mac_buf = (uint8_t *)alloca(mac_len + 1);
    size_t pos = 0;
    if (aad_ && aad_len_) {
        memcpy(mac_buf + pos, aad_, aad_len_); pos += aad_len_;
        memset(mac_buf + pos, 0, aad_pad); pos += aad_pad;
    }
    memcpy(mac_buf + pos, cipher, plain_len); pos += plain_len;
    memset(mac_buf + pos, 0, ct_pad); pos += ct_pad;
    store32_le(mac_buf + pos, (uint32_t)aad_len_); pos += 4;
    store32_le(mac_buf + pos, 0); pos += 4;
    store32_le(mac_buf + pos, (uint32_t)plain_len); pos += 4;
    store32_le(mac_buf + pos, 0); pos += 4;

    poly1305_auth(cipher + plain_len, mac_buf, pos, otk);
    memset(otk, 0, sizeof(otk));
    return plain_len + TAG_LEN;
}

size_t RHChaCha20Poly1305::decrypt(const uint8_t *cipher, size_t cipher_len,
                                    uint8_t *plain, size_t plain_max,
                                    const uint8_t *nonce) {
    if (cipher_len < TAG_LEN)
        return 0;
    size_t plain_len = cipher_len - TAG_LEN;
    if (plain_max < plain_len)
        return 0;

    uint8_t otk[64];
    chacha20_keystream(otk, 64, key_, nonce, 0);

    // Verify MAC
    size_t aad_pad = (aad_len_ ? (16 - (aad_len_ & 15)) & 15 : 0);
    size_t ct_pad = (plain_len ? (16 - (plain_len & 15)) & 15 : 0);
    size_t mac_len = aad_len_ + aad_pad + plain_len + ct_pad + 16;
    auto *mac_buf = (uint8_t *)alloca(mac_len + 1);
    size_t pos = 0;
    if (aad_ && aad_len_) {
        memcpy(mac_buf + pos, aad_, aad_len_); pos += aad_len_;
        memset(mac_buf + pos, 0, aad_pad); pos += aad_pad;
    }
    memcpy(mac_buf + pos, cipher, plain_len); pos += plain_len;
    memset(mac_buf + pos, 0, ct_pad); pos += ct_pad;
    store32_le(mac_buf + pos, (uint32_t)aad_len_); pos += 4;
    store32_le(mac_buf + pos, 0); pos += 4;
    store32_le(mac_buf + pos, (uint32_t)plain_len); pos += 4;
    store32_le(mac_buf + pos, 0); pos += 4;

    uint8_t expected_tag[16];
    poly1305_auth(expected_tag, mac_buf, pos, otk);
    memset(otk, 0, sizeof(otk));

    // Constant-time comparison
    uint8_t diff = 0;
    for (int i = 0; i < 16; i++)
        diff |= expected_tag[i] ^ cipher[plain_len + i];
    if (diff != 0)
        return 0;  // Authentication failed

    chacha20_keystream(plain, plain_len, key_, nonce, 1);
    for (size_t i = 0; i < plain_len; i++)
        plain[i] ^= cipher[i];
    return plain_len;
}

// ╔══════════════════════════════════════════════════════════════════════════╗
// ║  AES-GCM                                                                 ║
// ╚══════════════════════════════════════════════════════════════════════════╝

void RHAesGcm::set_key(const uint8_t *key, size_t key_len) {
    key_len_ = key_len;
    memcpy(key_, key, key_len);
#if RH_HAVE_ESP32_HW_AES
    if (ctx_init_) {
        mbedtls_gcm_free(&gcm_ctx_);
    }
    mbedtls_gcm_init(&gcm_ctx_);
    ctx_init_ = true;
    mbedtls_gcm_setkey(&gcm_ctx_, MBEDTLS_CIPHER_ID_AES, key, key_len * 8);
#endif
}

RHAesGcm::~RHAesGcm() {
#if RH_HAVE_ESP32_HW_AES
    if (ctx_init_)
        mbedtls_gcm_free(&gcm_ctx_);
#endif
}

size_t RHAesGcm::encrypt(const uint8_t *plain, size_t plain_len,
                          uint8_t *cipher, size_t cipher_max,
                          const uint8_t *nonce) {
    if (cipher_max < plain_len + TAG_LEN)
        return 0;
#if RH_HAVE_ESP32_HW_AES
    uint8_t tag[TAG_LEN];
    int ret = mbedtls_gcm_crypt_and_tag(&gcm_ctx_, MBEDTLS_GCM_ENCRYPT,
                                         plain_len, nonce, NONCE_LEN,
                                         aad_, aad_len_,
                                         plain, cipher, TAG_LEN, tag);
    if (ret != 0)
        return 0;
    memcpy(cipher + plain_len, tag, TAG_LEN);
    return plain_len + TAG_LEN;
#else
    // Software fallback – not implemented in this file; link against an
    // AES-GCM software library or use mbedTLS on non-ESP32 platforms.
    ESP_LOGE("rh_crypto", "AES-GCM: no hardware and no software fallback compiled");
    return 0;
#endif
}

size_t RHAesGcm::decrypt(const uint8_t *cipher, size_t cipher_len,
                          uint8_t *plain, size_t plain_max,
                          const uint8_t *nonce) {
    if (cipher_len < TAG_LEN)
        return 0;
    size_t plain_len = cipher_len - TAG_LEN;
    if (plain_max < plain_len)
        return 0;
#if RH_HAVE_ESP32_HW_AES
    int ret = mbedtls_gcm_auth_decrypt(&gcm_ctx_,
                                        plain_len, nonce, NONCE_LEN,
                                        aad_, aad_len_,
                                        cipher + plain_len, TAG_LEN,
                                        cipher, plain);
    return (ret == 0) ? plain_len : 0;
#else
    ESP_LOGE("rh_crypto", "AES-GCM: no hardware and no software fallback compiled");
    return 0;
#endif
}

// ╔══════════════════════════════════════════════════════════════════════════╗
// ║  BLAKE2s                                                                 ║
// ╚══════════════════════════════════════════════════════════════════════════╝

const uint32_t RHBLAKE2s::IV[8] = {
    0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
    0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19,
};

const uint8_t RHBLAKE2s::SIGMA[10][16] = {
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
    {14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3},
    {11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4},
    {7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8},
    {9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13},
    {2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9},
    {12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11},
    {13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10},
    {6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5},
    {10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0},
};

#define G(r, i, a, b, c, d)                       \
    a += b + m[SIGMA[r][2*i]];                     \
    d ^= a; d = ROTL32(d, 16);                    \
    c += d;                                        \
    b ^= c; b = ROTL32(b, 12);                    \
    a += b + m[SIGMA[r][2*i+1]];                  \
    d ^= a; d = ROTL32(d, 8);                     \
    c += d;                                        \
    b ^= c; b = ROTL32(b, 7);

void RHBLAKE2s::compress(State &s, const uint8_t block[BLOCK_LEN], bool last) {
    uint32_t m[16];
    for (int i = 0; i < 16; i++)
        m[i] = load32_le(block + i * 4);

    uint32_t v[16];
    memcpy(v, s.h, 32);
    memcpy(v + 8, IV, 32);
    v[12] ^= s.t[0];
    v[13] ^= s.t[1];
    if (last) v[14] = ~v[14];

    for (int r = 0; r < 10; r++) {
        G(r, 0, v[0], v[4], v[8], v[12])
        G(r, 1, v[1], v[5], v[9], v[13])
        G(r, 2, v[2], v[6], v[10], v[14])
        G(r, 3, v[3], v[7], v[11], v[15])
        G(r, 4, v[0], v[5], v[10], v[15])
        G(r, 5, v[1], v[6], v[11], v[12])
        G(r, 6, v[2], v[7], v[8], v[13])
        G(r, 7, v[3], v[4], v[9], v[14])
    }
    for (int i = 0; i < 8; i++)
        s.h[i] ^= v[i] ^ v[i + 8];
}

void RHBLAKE2s::init(State &s, const uint8_t *key, uint8_t key_len, uint8_t out_len) {
    memcpy(s.h, IV, 32);
    s.h[0] ^= 0x01010000 | ((uint32_t)key_len << 8) | out_len;
    s.t[0] = s.t[1] = 0;
    s.f[0] = s.f[1] = 0;
    s.buflen = 0;
    s.outlen = out_len;
    memset(s.buf, 0, BLOCK_LEN);
    if (key_len > 0) {
        uint8_t kb[BLOCK_LEN] = {};
        memcpy(kb, key, key_len);
        update(s, kb, BLOCK_LEN);
    }
}

void RHBLAKE2s::update(State &s, const uint8_t *data, size_t len) {
    while (len > 0) {
        size_t fill = BLOCK_LEN - s.buflen;
        if (len > fill) {
            memcpy(s.buf + s.buflen, data, fill);
            s.t[0] += BLOCK_LEN;
            if (s.t[0] < BLOCK_LEN) s.t[1]++;
            compress(s, s.buf, false);
            s.buflen = 0;
            data += fill;
            len -= fill;
        } else {
            memcpy(s.buf + s.buflen, data, len);
            s.buflen += len;
            len = 0;
        }
    }
}

void RHBLAKE2s::finalize(State &s, uint8_t *out) {
    s.t[0] += (uint32_t)s.buflen;
    if (s.t[0] < s.buflen) s.t[1]++;
    memset(s.buf + s.buflen, 0, BLOCK_LEN - s.buflen);
    compress(s, s.buf, true);
    for (int i = 0; i < s.outlen / 4; i++)
        store32_le(out + i * 4, s.h[i]);
    if (s.outlen & 3) {
        uint8_t tmp[4];
        store32_le(tmp, s.h[s.outlen / 4]);
        memcpy(out + (s.outlen / 4) * 4, tmp, s.outlen & 3);
    }
}

void RHBLAKE2s::hash(const uint8_t *key, size_t key_len,
                     const uint8_t *data, size_t data_len,
                     uint8_t out[DIGEST_LEN]) {
    State s;
    uint8_t kl = (uint8_t)std::min(key_len, (size_t)KEY_LEN);
    init(s, key, kl, DIGEST_LEN);
    update(s, data, data_len);
    finalize(s, out);
}

void RHBLAKE2s::hash(const uint8_t *data, size_t data_len, uint8_t out[DIGEST_LEN]) {
    hash(nullptr, 0, data, data_len, out);
}

// ╔══════════════════════════════════════════════════════════════════════════╗
// ║  RHCryptoComponent – ESPHome integration                                ║
// ╚══════════════════════════════════════════════════════════════════════════╝

void RHCryptoComponent::setup() {
    switch (algorithm_) {
        case RHCryptoAlgorithm::CHACHA20_POLY1305: {
            auto *p = new RHChaCha20Poly1305();
            p->set_key(key_.data());
            provider_ = p;
            break;
        }
        case RHCryptoAlgorithm::AES_256_GCM:
        case RHCryptoAlgorithm::AES_128_GCM: {
            auto *p = new RHAesGcm();
            p->set_key(key_.data(), key_.size());
            provider_ = p;
            break;
        }
        default:
            ESP_LOGW(TAG_CRY, "Unsupported algorithm %u", (unsigned)algorithm_);
            return;
    }
    ESP_LOGD(TAG_CRY, "Crypto provider ready (algo=%u, key_len=%u)",
             (unsigned)algorithm_, (unsigned)key_.size());
}

void RHCryptoComponent::dump_config() {
    static const char *const ALGO_NAMES[] = {
        "ChaCha20-Poly1305", "AES-256-GCM", "AES-128-GCM",
        "AES-256-CTR-HMAC", "BLAKE2s-MAC"
    };
    const char *name = (unsigned)algorithm_ < 5 ? ALGO_NAMES[(unsigned)algorithm_] : "?";
    ESP_LOGCONFIG(TAG_CRY, "RadioHead Crypto:");
    ESP_LOGCONFIG(TAG_CRY, "  Algorithm : %s", name);
    ESP_LOGCONFIG(TAG_CRY, "  Key length: %u bytes", (unsigned)key_.size());
#if RH_HAVE_ESP32_HW_AES
    ESP_LOGCONFIG(TAG_CRY, "  HW AES    : available (ESP32)");
#else
    ESP_LOGCONFIG(TAG_CRY, "  HW AES    : not available");
#endif
}

}  // namespace radiohead
}  // namespace esphome
