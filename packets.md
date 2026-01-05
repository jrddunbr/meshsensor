# MeshCore Packet Notes (This Project)

This document describes the subset of MeshCore packet formats implemented by
this project. It reflects how the current firmware encodes/decodes packets on
the air, not the entire MeshCore protocol.

## Radio Settings

Fixed MeshCore defaults used by the library:

- Sync word: `0x12`
- Preamble length: `16`
- CRC: enabled

Configurable per `examples/feather_rp2040_rfm/src/config.h`:

- Frequency (`MC_LORA_FREQUENCY`)
- Spreading factor (`MC_LORA_SPREADING_FACTOR`)
- Bandwidth (`MC_LORA_SIGNAL_BANDWIDTH`)
- Coding rate (`MC_LORA_CODING_RATE`)
- TX power (`MC_LORA_TX_POWER`)
- Pins (`MC_LORA_CS`, `MC_LORA_RST`, `MC_LORA_IRQ`, `MC_LORA_SCK`,
  `MC_LORA_MISO`, `MC_LORA_MOSI`)

## Packet Header

Byte 0: `route | payload_type | version`

- Bits 0-1: route type
  - `0` transport flood
  - `1` flood
  - `2` direct
  - `3` transport direct
- Bits 2-5: payload type
  - `0x0` REQ
  - `0x1` RESP
  - `0x2` TXT
  - `0x4` ADVERT
  - `0xB` CONTROL
- Bits 6-7: version (ignored by this node)

If the route type is `transport flood` or `transport direct`, the next 4 bytes
are an opaque transport header (ignored by this node).

Next byte: path length (number of routing instruction bytes that follow).
The routing path bytes are skipped by this node; direct packets typically use
`0`.

Payload starts immediately after the path bytes.

All multi-byte fields are little-endian.

## Control Payload (Type `0xB`)

Minimum length: 6 bytes.

Byte 0: flags

- Upper nibble: subtype
  - `0x80` DISCOVER_REQ
  - `0x90` DISCOVER_RESP
- Bit 0: prefix-only (only used on DISCOVER_REQ)
- Low nibble may contain the advert type for DISCOVER_RESP (this node uses
  `0x04` for sensor).

Byte 1:

- DISCOVER_REQ: filter bitmask
- DISCOVER_RESP: `snr_x4` (SNR * 4, signed int8)

Bytes 2-5: tag (random u32 for response matching).

Bytes 6+:

- DISCOVER_REQ: optional `since` timestamp (u32) if present.
- DISCOVER_RESP: public key material.
  - If prefix-only, 8 bytes of pubkey prefix.
  - Otherwise, full 32-byte Ed25519 public key.

## Advert Payload (Type `0x4`)

```
[pubkey 32][timestamp u32][signature 64][app_data...]
```

- `pubkey`: Ed25519 public key.
- `timestamp`: u32 seconds since `1700000000` (fixed base).
- `signature`: Ed25519 signature over `pubkey || timestamp || app_data`.
- `app_data`:
  - Byte 0 flags:
    - Low nibble: advert type (this node uses `0x04` = sensor)
    - Bit 4: location present (8 bytes)
    - Bit 5: feature1 present (2 bytes)
    - Bit 6: feature2 present (2 bytes)
    - Bit 7: name present (remaining bytes)
  - This node only emits name, and treats other fields as opaque when parsing.

## Data Payloads (REQ/RESP/TXT)

```
[dest_hash][src_hash][mac 2][ciphertext...]
```

- `dest_hash`: first byte of destination public key.
- `src_hash`: first byte of source public key.

Encryption and MAC:

- Shared secret: `ed25519_key_exchange()` using peer pubkey and local private key.
- Cipher: AES-128 (ECB) with zero padding to 16-byte blocks.
  - Key = `shared_secret[0..15]`.
- MAC: HMAC-SHA256 over ciphertext using key = `shared_secret` (32 bytes),
  truncated to 2 bytes (prefix).
- The encrypted blob is `[mac 2][ciphertext...]`.

Plaintext formats:

- REQ:
  - `[tag u32][req_type u8][optional body...]`
  - Telemetry request uses `req_type = 0x03`.
- RESP:
  - `[tag u32][payload...]`
  - Telemetry response uses Cayenne LPP as `payload`.
- TXT:
  - `[ts u32][flags u8][message bytes...]`

## Telemetry (Cayenne LPP)

This node builds LPP payloads using `meshcore::TelemetryBuilder` with a
32-byte maximum:

- Temperature (type `0x67`): signed int16, value * 10.
- Humidity (type `0x68`): u8, value / 0.5.
- Barometer (type `0x73`): u16, value * 10.
- Analog input (type `0x02`): signed int16, value * 100.

The telemetry response is a `RESP` packet with:

```
[tag u32][lpp payload...]
```

## Hash/Identity Notes

- Node hash is the first byte of the Ed25519 public key.
- Keys are deterministic: derived from RP2040 unique ID + `MC_NODE_ID`.
