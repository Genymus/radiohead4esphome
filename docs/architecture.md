# Architecture

## Design Principles

1. **Modularity** – Each transport driver and protocol layer is a separate ESPHome
   component. ESPHome only compiles the C++ files of components that appear in
   the user's YAML. Unused drivers occupy zero flash.

2. **Separation of concerns** – The base `radiohead` component owns the wire
   format and message dispatch. Transport drivers only implement the raw
   byte-transfer API (`send_raw`, `recv_raw`, `available`). High-level protocols
   (packet transport, Modbus, CAN) sit above the base component.

3. **Encryption is optional and transparent** – Adding `radiohead_crypto` to the
   YAML enables encryption for all messages without changing any other component.
   The crypto layer intercepts payloads before transmission and after reception.

---

## Layer Diagram

```
┌─────────────────────────────────────────────────────┐
│  Application layer (ESPHome automations / lambdas)  │
├────────────┬────────────┬────────────┬──────────────┤
│  Packet    │  Radio     │  CAN Bus   │  Modbus RTU  │
│  Transport │  Frequency │  Emulation │  Emulation   │
│ (rh_pt)   │ (rh_rf)   │ (rh_can)  │ (rh_mb)     │
├────────────┴────────────┴────────────┴──────────────┤
│           RHComponent  (radiohead)                  │
│  • Wire framing  • CRC-16  • Address filtering       │
│  • Message ID    • Encryption dispatch               │
├─────────────────────────────────────────────────────┤
│           RHCryptoProvider (radiohead_crypto)        │
│  • ChaCha20-Poly1305  • AES-256/128-GCM              │
│  • Nonce generation (ESP32 TRNG)                     │
├────────────┬────────────┬────────────┬──────────────┤
│  Serial    │  ESP-NOW   │  SX127x    │  SX126x      │
│  (HDLC)   │ (802.11)  │  LoRa SPI  │  LoRa SPI    │
├────────────┼────────────┼────────────┼──────────────┤
│  nRF24L01  │  RF433     │  CC1101    │  (future…)   │
│  2.4G SPI  │  OOK GPIO  │  Sub-G SPI │              │
└────────────┴────────────┴────────────┴──────────────┘
                  Physical transport medium
```

---

## Wire Format

All transports (except ESP-NOW which has its own framing) use this byte sequence:

```
Byte offset  Field          Size   Notes
──────────── ─────────────  ─────  ─────────────────────────────────────
0–3          Preamble       4 B    0xB3 0x8B 0x6B 0x2A
4            Body length    1 B    = 4 (header) + payload_len
5            To address     1 B    destination node; 0xFF = broadcast
6            From address   1 B    source node
7            Message ID     1 B    counter, wraps at 255
8            Flags          1 B    bit7=ACK, bit6=RETRY, bit5=ENCRYPTED
9 … 9+N-1   Payload        N B    0–251 bytes; encrypted if bit5 set
9+N … 9+N+1 CRC-16         2 B    CCITT over bytes [5 … 9+N-1]
```

For encrypted payloads the layout is:

```
Payload = nonce (12 B) || ciphertext (N B) || auth_tag (16 B)
```

The AAD fed to the AEAD cipher is the 4-byte header (to, from, id, flags).

---

## Serial Transport (HDLC byte stuffing)

The serial driver wraps the wire-format frame in HDLC framing:

```
0x7E  [byte-stuffed frame bytes]  0x7E
```

Bytes `0x7E` and `0x7D` inside the frame are escaped as `0x7D, byte ^ 0x20`.

---

## ESP-NOW Transport

ESP-NOW has a maximum payload of 250 bytes. The raw wire-format frame (preamble
included) is sent directly as the ESP-NOW data. Address filtering (to/from
fields in the header) is still performed by `RHComponent::loop()`.

All peers share the same Wi-Fi channel. The library registers a broadcast peer
(`FF:FF:FF:FF:FF:FF`) so no peer management is needed.

---

## Crypto Flow

```
send():
  1. Build RHMessage (to, from, id, flags)
  2. If crypto enabled:
     a. Generate 12-byte nonce (ESP32 TRNG or PRNG)
     b. Set AAD = {to, from, id, flags | ENCRYPTED}
     c. cipher = encrypt(plain, nonce)
     d. payload = nonce || cipher
     e. Set ENCRYPTED flag
  3. frame_and_send(msg)  →  driver.send_raw()

receive():
  1. driver.recv_raw() → raw bytes
  2. parse_frame() → validate preamble, length, CRC
  3. Check to == our_address || broadcast
  4. If ENCRYPTED flag:
     a. nonce = payload[0:12]
     b. cipher = payload[12:]
     c. plain = decrypt(cipher, nonce)  → fails if tag invalid
  5. Dispatch to callbacks
```
