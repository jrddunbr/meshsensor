# MeshCore Sensor Node (RP2040 + RFM95)

Minimal Meshcore-style protocol stack that answers sensor data requests over LoRa.

## Hardware

- Adafruit Feather RP2040 LoRa (RFM95)
- SHT4x sensor on I2C

Default pins are defined in `src/config.h`. Adjust if your wiring differs.

## Protocol

Frame layout:

```
[0x4D 0x43][ver][flags][src L][src H][dst L][dst H][type][seq][len][payload...][crc L][crc H]
```

- CRC16-CCITT (poly 0x1021, init 0xFFFF)
- `dst` can be `0xFFFF` for broadcast

Message types:

- `0x01` Sensor request
- `0x02` Sensor response
- `0x03` Ping
- `0x04` Pong

Sensor request payload:

```
[sensor_id][request_id]
```

Sensor response payload:

```
[sensor_id][request_id][status][tempC_x100 L][tempC_x100 H][rh_x100 L][rh_x100 H]
```

- `sensor_id` = `0x01` for SHT4x
- `status` = `0x00` success, `0x01` error
- temperature and humidity are scaled by 100

## MeshCore Discover Nodes

This node also replies to MeshCore `DISCOVER_REQ` control packets with a `DISCOVER_RESP`
so it shows up in "Discover Nodes" lists as a sensor. The response uses a stable
RP2040 unique ID as a pseudo pubkey prefix and expands it to 32 bytes for compatibility.
It is not a full MeshCore identity or encrypted session implementation.

MeshCore uses the private LoRa sync word (`0x12`), so this project sets `LORA_SYNC_WORD`
accordingly.

The firmware can send a zero-hop MeshCore advert with a deterministic Ed25519 key
derived from the RP2040 unique ID (not meant for security, only for interoperability).
Adverts are disabled by default; see `MC_ENABLE_ADVERTS` in `src/config.h`.

On boot the node prints its MeshCore public/private keys in base64, and it can
decode MeshCore encrypted request/response packets after learning peer keys from
their adverts.

If no peer advert has been heard yet, the node periodically sends a MeshCore
`DISCOVER_REQ` to solicit full public keys for decryption. The interval is controlled
by `MC_DISCOVER_INTERVAL_MS` in `src/config.h`.

When a telemetry request (`REQ` type `0x03`) is received and decrypted, the node
responds with a MeshCore `RESPONSE` containing Cayenne LPP temperature/humidity.

## Build

```
pio run -t upload
```

Use the serial monitor for basic logs:

```
pio device monitor -b 115200
```
