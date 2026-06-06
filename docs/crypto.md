# Cryptography Guide

## Overview

`radiohead4esphome` provides transparent end-to-end encryption through the
`radiohead_crypto` component. Once added, all messages sent and received by
`RHComponent` are automatically encrypted and authenticated.

---

## Algorithms

### ChaCha20-Poly1305 (Recommended)

- **Standard**: RFC 8439
- **Key**: 32 bytes
- **Nonce**: 12 bytes (auto-generated per message)
- **Auth tag**: 16 bytes (appended to ciphertext)
- **Overhead per message**: +28 bytes (nonce + tag)
- **Hardware acceleration**: Not required – pure software, fast on all CPUs
- **Security**: AEAD (Authenticated Encryption with Associated Data). Detects
  tampering of both payload and header (to/from/id/flags).

This is the **default and recommended** algorithm for embedded systems.
It is the same cipher used by WireGuard and TLS 1.3.

### AES-256-GCM / AES-128-GCM

- **Standard**: NIST SP 800-38D
- **Key**: 32 bytes (AES-256) or 16 bytes (AES-128)
- **Nonce**: 12 bytes
- **Auth tag**: 16 bytes
- **Overhead per message**: +28 bytes
- **Hardware acceleration**: **Yes** on ESP32, ESP32-S3, ESP32-C3 (via mbedTLS)
- **Security**: AEAD, same guarantees as ChaCha20-Poly1305

Use AES-GCM when interoperability with AES hardware is important, or when
processing large volumes of data on an ESP32 where the hardware AES block
provides significant throughput.

---

## Nonce Generation

A fresh random 12-byte nonce is generated for every message:

- **ESP32/ESP32-S3/ESP32-C3**: Uses `esp_random()` – the hardware
  True Random Number Generator (TRNG) seeded from thermal noise.
- **Other platforms**: Falls back to the C standard `random()` function.
  Ensure `randomSeed()` is called with a good entropy source.

**Never reuse a nonce with the same key.** The library generates a new nonce
per message automatically.

---

## BLAKE2s

BLAKE2s is a fast, secure 256-bit hash/MAC function.

Use cases in this library:
- Deriving a session key after Curve25519 ECDH:
  ```cpp
  uint8_t shared[32], session_key[32];
  RHCurve25519::shared_secret(my_priv, peer_pub, shared);
  RHBLAKE2s::hash(shared, 32, session_key);  // unkeyed hash
  ```
- Computing a MAC over arbitrary data:
  ```cpp
  uint8_t mac[32];
  RHBLAKE2s::hash(key, 32, data, data_len, mac);  // keyed hash
  ```

---

## Curve25519 (X25519 ECDH)

Provides Diffie-Hellman key exchange for forward secrecy.

### Usage

```cpp
// Node A
uint8_t priv_a[32], pub_a[32];
for (int i = 0; i < 32; i++) priv_a[i] = esp_random();
radiohead::RHCurve25519::generate_keypair(priv_a, pub_a);
// Send pub_a to peer (bootstrap message)

// Node A, after receiving pub_b:
uint8_t shared_a[32], session_key[32];
radiohead::RHCurve25519::shared_secret(priv_a, pub_b, shared_a);
radiohead::RHBLAKE2s::hash(shared_a, 32, session_key);
// Now use session_key as the ChaCha20-Poly1305 key
```

Both nodes derive the same `session_key` without transmitting the secret.

---

## Key Management

### Pre-shared keys

For simple deployments, use a static pre-shared key. Generate one with:

```bash
openssl rand -hex 32
# Example output: a3b4c5d6e7f80102030405060708091011121314151617181920212223242526
```

Use the hex string in your YAML:

```yaml
radiohead_crypto:
  radiohead_id: rh
  algorithm: chacha20_poly1305
  key: "a3b4c5d6e7f80102030405060708091011121314151617181920212223242526"
```

Store it in `secrets.yaml`:

```yaml
# secrets.yaml
rh_key: "a3b4c5d6e7f80102030405060708091011121314151617181920212223242526"
```

```yaml
# my_device.yaml
radiohead_crypto:
  radiohead_id: rh
  algorithm: chacha20_poly1305
  key: !secret rh_key
```

### Session keys with Curve25519

For sensitive deployments use ephemeral ECDH (see `examples/secure_channel.yaml`).
This provides forward secrecy: compromising the long-term key does not reveal
past sessions.

---

## Anti-Replay Protection

Enable rolling codes in `radiohead_packet_transport`:

```yaml
radiohead_packet_transport:
  rolling_code_enable: true
```

Each sender maintains a monotonically increasing 32-bit counter appended to
every packet. The receiver rejects packets with a counter ≤ the last seen value.
This prevents replayed packets even if an attacker captures valid ciphertext.

**Note**: Rolling codes are reset on device restart. Use NVS/flash storage for
persistent counters in high-security deployments.

---

## Security Considerations

1. **Rotate keys periodically** in long-lived deployments.
2. **Use ChaCha20-Poly1305** unless you have a specific reason to use AES-GCM.
3. **Enable rolling codes** for any safety-critical application.
4. **Use Curve25519** for networks where devices can be physically compromised
   (forward secrecy protects past traffic even after key extraction).
5. **Protect secrets.yaml** – never commit it to version control.
