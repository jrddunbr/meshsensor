# MeshCore Sensor Node (RP2040 + RFM95)

Minimal MeshCore-compatible sensor node that answers discovery and telemetry
requests over LoRa using an SHT4x sensor.

## Hardware

- Adafruit Feather RP2040 RFM95
- SHT4x sensor on I2C

Default pins are defined in
`examples/feather_rp2040_rfm/src/config.h`. Adjust if your wiring differs.

## Library Layout

- `include` public MeshCore headers
- `src` MeshCore implementation + Ed25519 sources
- `examples/feather_rp2040_rfm` example project for Feather RP2040 RFM95

## MeshCore Behavior

- Uses the MeshCore sync word (`0x12`) and the US LoRa defaults set in
  `examples/feather_rp2040_rfm/src/config.h`.
- Responds to `DISCOVER_REQ` control packets with `DISCOVER_RESP` (sensor type).
- Learns peers from adverts, derives a shared secret, and decrypts REQ/RESP/TXT.
- Telemetry requests (`REQ` type `0x03`) return Cayenne LPP temp/humidity.
- Adverts are disabled by default; enable with `MC_ENABLE_ADVERTS`.
- This node does not send discovery requests (it is a responder/advertiser).

On boot, the node can print its MeshCore public/private keys in base64 if
`MC_DEBUG` and `MC_PRINT_KEYS` are enabled.
Keys are derived deterministically from the RP2040 unique ID plus `MC_NODE_ID`,
so reflashing does not change them unless the node ID or board changes.
`meshcore_node.begin()` will automatically load the RP2040 unique ID when
available; on other boards you can call `set_unique_id()` to keep keys stable.

Telemetry payloads are built via `meshcore::TelemetryBuilder`, so your callback
can call helpers like `addTemperatureC()` and `addHumidity()` instead of manually
packing bytes.
For packet details, see `packets.md`.

## Configuration

Edit `examples/feather_rp2040_rfm/src/config.h` to change:

- MeshCore identity (`MC_NODE_ID`, `MC_NODE_NAME`)
- Adverts (`MC_ENABLE_ADVERTS`, `MC_ADVERT_INTERVAL_MS`)
- Logging (`MC_DEBUG`, `MC_PRINT_KEYS`)
- LoRa parameters and pin mappings

## Build

From the example directory:

```
pio run -t upload -d examples/feather_rp2040_rfm
```

Use the serial monitor for logs:

```
pio device monitor -b 115200 -d examples/feather_rp2040_rfm
```

## Tests

```
pio test -e native
```
