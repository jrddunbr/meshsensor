#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <math.h>

#include <Adafruit_SHT4x.h>
#include <LoRa.h>
#include <ed_25519.h>

#if defined(ARDUINO_ARCH_RP2040)
  #include <pico/unique_id.h>
#endif

#include "config.h"
#include "meshcore_crypto.h"
#include "meshcore_protocol.h"

namespace {

constexpr uint8_t kSensorIdSht4x = 0x01;
constexpr uint8_t kSensorStatusOk = 0x00;
constexpr uint8_t kSensorStatusError = 0x01;

constexpr uint8_t kMeshcoreRouteMask = 0x03;
constexpr uint8_t kMeshcoreTypeShift = 2;
constexpr uint8_t kMeshcoreTypeMask = 0x0F;
constexpr uint8_t kMeshcoreRouteTransportFlood = 0x00;
constexpr uint8_t kMeshcoreRouteFlood = 0x01;
constexpr uint8_t kMeshcoreRouteDirect = 0x02;
constexpr uint8_t kMeshcoreRouteTransportDirect = 0x03;
constexpr uint8_t kMeshcorePayloadReq = 0x00;
constexpr uint8_t kMeshcorePayloadResponse = 0x01;
constexpr uint8_t kMeshcorePayloadTxt = 0x02;
constexpr uint8_t kMeshcorePayloadAdvert = 0x04;
constexpr uint8_t kMeshcorePayloadControl = 0x0B;

constexpr uint8_t kMeshcoreCtlDiscoverReq = 0x80;
constexpr uint8_t kMeshcoreCtlDiscoverResp = 0x90;
constexpr uint8_t kMeshcoreAdvTypeSensor = 0x04;
constexpr uint8_t kMeshcoreDiscoverFilterSensor = (1 << kMeshcoreAdvTypeSensor);
constexpr uint8_t kMeshcorePubKeySize = 32;
constexpr uint8_t kMeshcorePubKeyPrefixSize = 8;
constexpr uint8_t kMeshcoreHashSize = 1;
constexpr uint8_t kMeshcoreReqTelemetry = 0x03;
constexpr uint8_t kMeshcoreAdvFlagHasLocation = 0x10;
constexpr uint8_t kMeshcoreAdvFlagHasFeature1 = 0x20;
constexpr uint8_t kMeshcoreAdvFlagHasFeature2 = 0x40;
constexpr uint8_t kMeshcoreAdvFlagHasName = 0x80;
constexpr uint32_t kAdvertIntervalMs = MC_ADVERT_INTERVAL_MS;
constexpr uint32_t kDiscoverIntervalMs = MC_DISCOVER_INTERVAL_MS;
constexpr uint32_t kAdvertEpochBase = 1700000000UL;

constexpr uint8_t kLppChannelSelf = 0x01;
constexpr uint8_t kLppTypeTemperature = 103;
constexpr uint8_t kLppTypeHumidity = 104;

meshcore::Protocol protocol(MC_NODE_ID);
Adafruit_SHT4x sht4 = Adafruit_SHT4x();

int8_t last_snr_x4 = 0;
uint32_t last_advert_ms = 0;
bool meshcore_keys_ready = false;
uint8_t meshcore_pub_key[kMeshcorePubKeySize] = {0};
uint8_t meshcore_prv_key[64] = {0};

struct MeshcorePeer {
  bool valid = false;
  uint8_t pub_key[kMeshcorePubKeySize] = {0};
  uint8_t shared_secret[meshcore_crypto::kPubKeySize] = {0};
  uint32_t last_advert_ts = 0;
  uint8_t type = 0;
  char name[33] = {0};
};

constexpr size_t kMaxPeers = 8;
MeshcorePeer peers[kMaxPeers];
uint32_t last_discover_ms = 0;

bool read_sensor(int16_t& tempC_x100, uint16_t& rh_x100);

size_t build_lpp_telemetry(uint8_t* out, size_t out_max) {
  int16_t temp_x10 = 0;
  uint8_t hum_x2 = 0;

  int16_t temp_x100 = 0;
  uint16_t rh_x100 = 0;
  if (!read_sensor(temp_x100, rh_x100)) {
    return 0;
  }

  temp_x10 = static_cast<int16_t>(lroundf(temp_x100 / 10.0f));
  const uint32_t hum_scaled = static_cast<uint32_t>(lroundf(rh_x100 / 50.0f));
  hum_x2 = static_cast<uint8_t>((hum_scaled > 255) ? 255 : hum_scaled);

  if (out_max < 7) {
    return 0;
  }

  size_t idx = 0;
  out[idx++] = kLppChannelSelf;
  out[idx++] = kLppTypeTemperature;
  out[idx++] = static_cast<uint8_t>((temp_x10 >> 8) & 0xFF);
  out[idx++] = static_cast<uint8_t>(temp_x10 & 0xFF);
  out[idx++] = kLppChannelSelf;
  out[idx++] = kLppTypeHumidity;
  out[idx++] = hum_x2;
  return idx;
}

void init_meshcore_keys();

void log_rx_packet(const uint8_t* data, size_t len, int rssi, float snr) {
  Serial.print("RX len=");
  Serial.print(len);
  Serial.print(" rssi=");
  Serial.print(rssi);
  Serial.print(" snr=");
  Serial.println(snr, 2);
  for (size_t i = 0; i < len; ++i) {
    if (i % 16 == 0) {
      Serial.print("  ");
    }
    if (data[i] < 0x10) {
      Serial.print('0');
    }
    Serial.print(data[i], HEX);
    if (i % 16 == 15 || i == len - 1) {
      Serial.println();
    } else {
      Serial.print(' ');
    }
  }
}

MeshcorePeer* find_peer_by_hash(uint8_t hash) {
  for (size_t i = 0; i < kMaxPeers; ++i) {
    if (peers[i].valid && peers[i].pub_key[0] == hash) {
      return &peers[i];
    }
  }
  return nullptr;
}

bool has_known_peer() {
  for (size_t i = 0; i < kMaxPeers; ++i) {
    if (peers[i].valid) {
      return true;
    }
  }
  return false;
}

MeshcorePeer* upsert_peer(const uint8_t* pub_key) {
  MeshcorePeer* slot = find_peer_by_hash(pub_key[0]);
  if (slot != nullptr) {
    return slot;
  }

  for (size_t i = 0; i < kMaxPeers; ++i) {
    if (!peers[i].valid) {
      return &peers[i];
    }
  }

  return &peers[0];
}

void log_meshcore_keys() {
  init_meshcore_keys();
  char b64[128] = {0};
  const size_t pub_len =
      meshcore_crypto::base64_encode(meshcore_pub_key, kMeshcorePubKeySize,
                                     b64, sizeof(b64));
  Serial.print("MeshCore pubkey (b64): ");
  Serial.println(pub_len > 0 ? b64 : "<err>");

  const size_t prv_len =
      meshcore_crypto::base64_encode(meshcore_prv_key, sizeof(meshcore_prv_key),
                                     b64, sizeof(b64));
  Serial.print("MeshCore prvkey (b64): ");
  Serial.println(prv_len > 0 ? b64 : "<err>");

  Serial.print("MeshCore node hash: 0x");
  Serial.println(meshcore_pub_key[0], HEX);
}

void fill_unique_id(uint8_t out8[kMeshcorePubKeyPrefixSize]) {
  memset(out8, 0, kMeshcorePubKeyPrefixSize);
#if defined(ARDUINO_ARCH_RP2040)
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  memcpy(out8, id.id, sizeof(id.id));
#else
  out8[0] = static_cast<uint8_t>(MC_NODE_ID & 0xFF);
  out8[1] = static_cast<uint8_t>((MC_NODE_ID >> 8) & 0xFF);
#endif
}

void init_meshcore_keys() {
  if (meshcore_keys_ready) {
    return;
  }

  uint8_t seed[32] = {0};
  uint8_t id8[kMeshcorePubKeyPrefixSize] = {0};
  fill_unique_id(id8);
  const uint8_t node_lo = static_cast<uint8_t>(MC_NODE_ID & 0xFF);
  const uint8_t node_hi = static_cast<uint8_t>((MC_NODE_ID >> 8) & 0xFF);
  for (size_t i = 0; i < sizeof(seed); ++i) {
    seed[i] = static_cast<uint8_t>(id8[i % kMeshcorePubKeyPrefixSize] ^
                                   ((i & 1u) ? node_hi : node_lo) ^
                                   (0xA5u + static_cast<uint8_t>(i * 7u)));
  }

  ed25519_create_keypair(meshcore_pub_key, meshcore_prv_key, seed);
  meshcore_keys_ready = true;
}

void get_meshcore_pubkey(uint8_t out32[kMeshcorePubKeySize]) {
  init_meshcore_keys();
  memcpy(out32, meshcore_pub_key, kMeshcorePubKeySize);
}

void send_meshcore_advert() {
  init_meshcore_keys();

  static const char kNodeName[] = "Meshcore Sensor";
  const size_t nameLen = strlen(kNodeName);
  const size_t appLen = 1 + nameLen;
  if (appLen > 32) {
    return;
  }

  uint8_t appData[32] = {0};
  appData[0] = static_cast<uint8_t>(kMeshcoreAdvTypeSensor | kMeshcoreAdvFlagHasName);
  memcpy(appData + 1, kNodeName, nameLen);

  const uint32_t timestamp =
      kAdvertEpochBase + static_cast<uint32_t>(millis() / 1000UL);

  uint8_t message[kMeshcorePubKeySize + 4 + 32] = {0};
  size_t msgLen = 0;
  memcpy(message + msgLen, meshcore_pub_key, kMeshcorePubKeySize);
  msgLen += kMeshcorePubKeySize;
  memcpy(message + msgLen, &timestamp, sizeof(timestamp));
  msgLen += sizeof(timestamp);
  memcpy(message + msgLen, appData, appLen);
  msgLen += appLen;

  uint8_t signature[64] = {0};
  ed25519_sign(signature, message, msgLen, meshcore_pub_key, meshcore_prv_key);

  uint8_t packet[2 + kMeshcorePubKeySize + 4 + 64 + 32] = {0};
  size_t offset = 0;
  packet[offset++] = static_cast<uint8_t>((kMeshcorePayloadAdvert << kMeshcoreTypeShift) |
                                          kMeshcoreRouteDirect);
  packet[offset++] = 0x00; // path_len
  memcpy(packet + offset, meshcore_pub_key, kMeshcorePubKeySize);
  offset += kMeshcorePubKeySize;
  memcpy(packet + offset, &timestamp, sizeof(timestamp));
  offset += sizeof(timestamp);
  memcpy(packet + offset, signature, sizeof(signature));
  offset += sizeof(signature);
  memcpy(packet + offset, appData, appLen);
  offset += appLen;

  Serial.println("MeshCore advert sent");
  LoRa.beginPacket();
  LoRa.write(packet, offset);
  LoRa.endPacket(false);
  LoRa.receive();
}

void send_meshcore_discover_req() {
  init_meshcore_keys();

  uint8_t payload[10] = {0};
  payload[0] = kMeshcoreCtlDiscoverReq;
  payload[1] = kMeshcoreDiscoverFilterSensor;
  const uint32_t tag =
      static_cast<uint32_t>(millis()) ^
      (static_cast<uint32_t>(meshcore_pub_key[0]) << 24) ^ 0xA5A5A5A5UL;
  memcpy(payload + 2, &tag, sizeof(tag));
  const uint32_t since = 0;
  memcpy(payload + 6, &since, sizeof(since));

  uint8_t packet[2 + sizeof(payload)] = {0};
  size_t offset = 0;
  packet[offset++] =
      static_cast<uint8_t>((kMeshcorePayloadControl << kMeshcoreTypeShift) |
                           kMeshcoreRouteDirect);
  packet[offset++] = 0x00;
  memcpy(packet + offset, payload, sizeof(payload));
  offset += sizeof(payload);

  Serial.print("MeshCore discover req sent tag=0x");
  Serial.println(tag, HEX);
  LoRa.beginPacket();
  LoRa.write(packet, offset);
  LoRa.endPacket(false);
  LoRa.receive();
}

void send_meshcore_telemetry_response(MeshcorePeer* peer, uint32_t tag) {
  uint8_t lpp[32] = {0};
  const size_t lppLen = build_lpp_telemetry(lpp, sizeof(lpp));
  if (lppLen == 0) {
    Serial.println("MeshCore telemetry: no data");
    return;
  }

  uint8_t plain[4 + 32] = {0};
  memcpy(plain, &tag, sizeof(tag));
  memcpy(plain + 4, lpp, lppLen);
  const int plainLen = static_cast<int>(4 + lppLen);

  uint8_t enc[2 + 64] = {0};
  const int encLen = meshcore_crypto::encrypt_then_mac(
      peer->shared_secret, enc, plain, plainLen);
  if (encLen <= 0) {
    Serial.println("MeshCore telemetry: encrypt failed");
    return;
  }

  uint8_t packet[2 + 2 + 2 + 64] = {0};
  size_t offset = 0;
  packet[offset++] = static_cast<uint8_t>((kMeshcorePayloadResponse << kMeshcoreTypeShift) |
                                          kMeshcoreRouteFlood);
  packet[offset++] = 0x00;
  packet[offset++] = peer->pub_key[0];
  packet[offset++] = meshcore_pub_key[0];
  memcpy(packet + offset, enc, encLen);
  offset += static_cast<size_t>(encLen);

  Serial.println("MeshCore telemetry response sent");
  LoRa.beginPacket();
  LoRa.write(packet, offset);
  LoRa.endPacket(false);
  LoRa.receive();
}

bool handle_meshcore_control_payload(const uint8_t* payload, size_t payloadLen) {
  if (payloadLen < 6) {
    return false;
  }

  const uint8_t flags = payload[0];
  const uint8_t subType = flags & 0xF0;
  if (subType == kMeshcoreCtlDiscoverResp) {
    const int8_t respSnr = static_cast<int8_t>(payload[1]);
    uint32_t tag = 0;
    memcpy(&tag, payload + 2, sizeof(tag));
    const size_t pubLen = payloadLen - 6;
    if (pubLen < kMeshcorePubKeyPrefixSize) {
      return true;
    }

    Serial.print("MeshCore discover resp tag=0x");
    Serial.print(tag, HEX);
    Serial.print(" snr_x4=");
    Serial.println(respSnr);

    if (pubLen < kMeshcorePubKeySize) {
      Serial.println("MeshCore discover resp: prefix only");
      return true;
    }

    MeshcorePeer* peer = upsert_peer(payload + 6);
    peer->valid = true;
    memcpy(peer->pub_key, payload + 6, kMeshcorePubKeySize);
    ed25519_key_exchange(peer->shared_secret, peer->pub_key, meshcore_prv_key);
    Serial.print("MeshCore peer learned hash=0x");
    Serial.println(peer->pub_key[0], HEX);
    return true;
  }

  if (subType != kMeshcoreCtlDiscoverReq) {
    return false;
  }

  const uint8_t filter = payload[1];
  uint32_t tag = 0;
  memcpy(&tag, payload + 2, sizeof(tag));
  uint32_t since = 0;
  if (payloadLen >= 10) {
    memcpy(&since, payload + 6, sizeof(since));
  }

  Serial.print("MeshCore discover req: filter=0x");
  Serial.print(filter, HEX);
  Serial.print(" prefix=");
  Serial.print((flags & 0x01) ? 1 : 0);
  Serial.print(" since=");
  Serial.print(since);
  Serial.print(" snr_x4=");
  Serial.println(last_snr_x4);

  if ((filter & kMeshcoreDiscoverFilterSensor) == 0) {
    return true;
  }

  const bool prefixOnly = (flags & 0x01) != 0;
  uint8_t pubkey[kMeshcorePubKeySize] = {0};
  get_meshcore_pubkey(pubkey);

  const size_t respPayloadLen = prefixOnly
                                    ? 6 + kMeshcorePubKeyPrefixSize
                                    : 6 + kMeshcorePubKeySize;
  uint8_t resp[2 + 4 + 6 + kMeshcorePubKeySize] = {0};
  size_t respOffset = 0;
  resp[respOffset++] =
      static_cast<uint8_t>((kMeshcorePayloadControl << kMeshcoreTypeShift) |
                           kMeshcoreRouteDirect);
  resp[respOffset++] = 0x00;

  resp[respOffset++] =
      static_cast<uint8_t>(kMeshcoreCtlDiscoverResp | kMeshcoreAdvTypeSensor);
  resp[respOffset++] = static_cast<uint8_t>(last_snr_x4);
  memcpy(resp + respOffset, &tag, sizeof(tag));
  respOffset += sizeof(tag);
  memcpy(resp + respOffset, pubkey, respPayloadLen - 6);
  respOffset += respPayloadLen - 6;

  Serial.println("MeshCore discover response sent");
  LoRa.beginPacket();
  LoRa.write(resp, respOffset);
  LoRa.endPacket(false);
  LoRa.receive();
  return true;
}

bool handle_meshcore_advert_payload(const uint8_t* payload, size_t payloadLen) {
  init_meshcore_keys();
  if (payloadLen < kMeshcorePubKeySize + 4 + 64) {
    return false;
  }

  size_t offset = 0;
  const uint8_t* pub_key = payload + offset;
  offset += kMeshcorePubKeySize;

  uint32_t timestamp = 0;
  memcpy(&timestamp, payload + offset, sizeof(timestamp));
  offset += sizeof(timestamp);

  const uint8_t* signature = payload + offset;
  offset += 64;

  size_t appLen = (payloadLen > offset) ? (payloadLen - offset) : 0;
  if (appLen > 32) {
    appLen = 32;
  }

  uint8_t message[kMeshcorePubKeySize + 4 + 32] = {0};
  size_t msgLen = 0;
  memcpy(message + msgLen, pub_key, kMeshcorePubKeySize);
  msgLen += kMeshcorePubKeySize;
  memcpy(message + msgLen, &timestamp, sizeof(timestamp));
  msgLen += sizeof(timestamp);
  if (appLen > 0) {
    memcpy(message + msgLen, payload + offset, appLen);
    msgLen += appLen;
  }

  if (!ed25519_verify(signature, message, msgLen, pub_key)) {
    Serial.println("MeshCore advert signature invalid");
    return true;
  }

  MeshcorePeer* peer = upsert_peer(pub_key);
  peer->valid = true;
  memcpy(peer->pub_key, pub_key, kMeshcorePubKeySize);
  ed25519_key_exchange(peer->shared_secret, pub_key, meshcore_prv_key);
  peer->last_advert_ts = timestamp;
  peer->type = 0;
  peer->name[0] = '\0';

  if (appLen > 0) {
    const uint8_t flags = payload[offset];
    peer->type = flags & 0x0F;

    size_t idx = 1;
    if (flags & kMeshcoreAdvFlagHasLocation) {
      idx += 8;
    }
    if (flags & kMeshcoreAdvFlagHasFeature1) {
      idx += 2;
    }
    if (flags & kMeshcoreAdvFlagHasFeature2) {
      idx += 2;
    }
    if (flags & kMeshcoreAdvFlagHasName) {
      const size_t nameLen =
          (idx < appLen) ? (appLen - idx) : 0;
      const size_t copyLen =
          (nameLen >= sizeof(peer->name)) ? sizeof(peer->name) - 1 : nameLen;
      if (copyLen > 0) {
        memcpy(peer->name, payload + offset + idx, copyLen);
        peer->name[copyLen] = '\0';
      }
    }
  }

  Serial.print("MeshCore advert ok: hash=0x");
  Serial.print(peer->pub_key[0], HEX);
  Serial.print(" type=");
  Serial.print(peer->type);
  if (peer->name[0] != '\0') {
    Serial.print(" name=");
    Serial.print(peer->name);
  }
  Serial.println();
  return true;
}

bool handle_meshcore_data_payload(uint8_t payloadType, const uint8_t* payload,
                                  size_t payloadLen) {
  init_meshcore_keys();
  if (payloadLen < kMeshcoreHashSize * 2 + meshcore_crypto::kCipherMacSize) {
    return false;
  }

  const uint8_t dest_hash = payload[0];
  const uint8_t src_hash = payload[1];
  if (dest_hash != meshcore_pub_key[0]) {
    Serial.print("MeshCore data: dest hash 0x");
    Serial.print(dest_hash, HEX);
    Serial.print(" != ours 0x");
    Serial.println(meshcore_pub_key[0], HEX);
    return true;
  }

  MeshcorePeer* peer = find_peer_by_hash(src_hash);
  if (peer == nullptr) {
    Serial.print("MeshCore data: unknown src hash 0x");
    Serial.println(src_hash, HEX);
    return true;
  }

  const uint8_t* cipher = payload + 2;
  const int cipherLen = static_cast<int>(payloadLen - 2);
  uint8_t plain[192] = {0};
  const int plainLen =
      meshcore_crypto::mac_then_decrypt(peer->shared_secret, plain, cipher,
                                        cipherLen);
  if (plainLen <= 0) {
    Serial.println("MeshCore data: MAC check failed");
    return true;
  }

  if (payloadType == kMeshcorePayloadReq && plainLen >= 5) {
    uint32_t ts = 0;
    memcpy(&ts, plain, sizeof(ts));
    const uint8_t reqType = plain[4];
    Serial.print("MeshCore REQ from 0x");
    Serial.print(src_hash, HEX);
    Serial.print(" type=0x");
    Serial.print(reqType, HEX);
    Serial.print(" ts=");
    Serial.println(ts);
    if (reqType == kMeshcoreReqTelemetry) {
      send_meshcore_telemetry_response(peer, ts);
    }
  } else if (payloadType == kMeshcorePayloadResponse && plainLen >= 4) {
    uint32_t tag = 0;
    memcpy(&tag, plain, sizeof(tag));
    Serial.print("MeshCore RESP from 0x");
    Serial.print(src_hash, HEX);
    Serial.print(" tag=0x");
    Serial.println(tag, HEX);
  } else if (payloadType == kMeshcorePayloadTxt && plainLen >= 5) {
    uint32_t ts = 0;
    memcpy(&ts, plain, sizeof(ts));
    const uint8_t flags = plain[4];
    const int msgLen = plainLen - 5;
    char msg[129] = {0};
    const int copyLen =
        (msgLen >= static_cast<int>(sizeof(msg))) ? sizeof(msg) - 1 : msgLen;
    if (copyLen > 0) {
      memcpy(msg, plain + 5, copyLen);
      msg[copyLen] = '\0';
    }
    Serial.print("MeshCore TXT from 0x");
    Serial.print(src_hash, HEX);
    Serial.print(" flags=0x");
    Serial.print(flags, HEX);
    Serial.print(" ts=");
    Serial.print(ts);
    Serial.print(" msg=");
    Serial.println(msg);
  } else {
    Serial.print("MeshCore data type 0x");
    Serial.print(payloadType, HEX);
    Serial.print(" len=");
    Serial.println(plainLen);
  }

  return true;
}

bool handle_meshcore_packet(const uint8_t* data, size_t len) {
  if (len < 2) {
    return false;
  }

  const uint8_t header = data[0];
  const uint8_t route = header & kMeshcoreRouteMask;
  const uint8_t payloadType = (header >> kMeshcoreTypeShift) & kMeshcoreTypeMask;

  size_t offset = 1;
  if (route == kMeshcoreRouteTransportDirect ||
      route == kMeshcoreRouteTransportFlood) {
    if (len < offset + 4 + 1) {
      return false;
    }
    offset += 4;
  }

  if (len < offset + 1) {
    return false;
  }

  const uint8_t pathLen = data[offset++];
  if (len < offset + pathLen) {
    return false;
  }

  const uint8_t* payload = data + offset + pathLen;
  const size_t payloadLen = len - (offset + pathLen);

  if (payloadType == kMeshcorePayloadControl) {
    return handle_meshcore_control_payload(payload, payloadLen);
  }
  if (payloadType == kMeshcorePayloadAdvert) {
    return handle_meshcore_advert_payload(payload, payloadLen);
  }
  if (payloadType == kMeshcorePayloadReq ||
      payloadType == kMeshcorePayloadResponse ||
      payloadType == kMeshcorePayloadTxt) {
    return handle_meshcore_data_payload(payloadType, payload, payloadLen);
  }

  return false;
}

void setup_lora() {
  Serial.println("LoRa init: reset + SPI setup");
  pinMode(LORA_RST, OUTPUT);
  digitalWrite(LORA_RST, HIGH);

  SPI.setSCK(LORA_SCK);
  SPI.setTX(LORA_MOSI);
  SPI.setRX(LORA_MISO);
  SPI.begin();

  Serial.print("LoRa pins CS=");
  Serial.print(LORA_CS);
  Serial.print(" RST=");
  Serial.print(LORA_RST);
  Serial.print(" IRQ=");
  Serial.println(LORA_IRQ);
  Serial.print("LoRa freq=");
  Serial.println(LORA_FREQUENCY, 0);

  Serial.print("LoRa SPI pins SCK=");
  Serial.print(LORA_SCK);
  Serial.print(" MOSI=");
  Serial.print(LORA_MOSI);
  Serial.print(" MISO=");
  Serial.println(LORA_MISO);

  LoRa.setSPI(SPI);
  LoRa.setPins(LORA_CS, LORA_RST, LORA_IRQ);

  if (!LoRa.begin(LORA_FREQUENCY)) {
    Serial.println("LoRa init failed");
    while (true) {
      delay(100);
    }
  }

  LoRa.setSyncWord(LORA_SYNC_WORD);
  LoRa.setTxPower(LORA_TX_POWER);
  LoRa.setSpreadingFactor(LORA_SPREADING_FACTOR);
  LoRa.setSignalBandwidth(LORA_SIGNAL_BANDWIDTH);
  LoRa.setCodingRate4(LORA_CODING_RATE);
  LoRa.setPreambleLength(16);
  LoRa.enableCrc();
  LoRa.receive();

  Serial.print("LoRa sync word=0x");
  Serial.println(LORA_SYNC_WORD, HEX);
  Serial.print("LoRa power=");
  Serial.print(LORA_TX_POWER);
  Serial.print(" sf=");
  Serial.print(LORA_SPREADING_FACTOR);
  Serial.print(" bw=");
  Serial.print(LORA_SIGNAL_BANDWIDTH, 0);
  Serial.print(" cr4=");
  Serial.print(LORA_CODING_RATE);
  Serial.print(" preamble=");
  Serial.print(16);
  Serial.print(" crc=");
  Serial.println(1);
  Serial.println("LoRa init OK");
}

void setup_sht4x() {
  if (!sht4.begin()) {
    Serial.println("SHT4x not found");
    while (true) {
      delay(100);
    }
  }
  sht4.setPrecision(SHT4X_HIGH_PRECISION);
  sht4.setHeater(SHT4X_NO_HEATER);
}

bool read_sensor(int16_t& tempC_x100, uint16_t& rh_x100) {
  sensors_event_t humidity;
  sensors_event_t temp;
  if (!sht4.getEvent(&humidity, &temp)) {
    return false;
  }

  tempC_x100 = static_cast<int16_t>(lroundf(temp.temperature * 100.0f));
  rh_x100 = static_cast<uint16_t>(lroundf(humidity.relative_humidity * 100.0f));
  return true;
}

void send_sensor_response(uint16_t dest, uint8_t requestId, uint8_t status) {
  uint8_t payload[8] = {0};
  size_t payloadLen = 0;

  payload[payloadLen++] = kSensorIdSht4x;
  payload[payloadLen++] = requestId;

  int16_t tempC_x100 = 0;
  uint16_t rh_x100 = 0;
  if (status == kSensorStatusOk && !read_sensor(tempC_x100, rh_x100)) {
    status = kSensorStatusError;
  }

  payload[payloadLen++] = status;

  if (status == kSensorStatusOk) {
    payload[payloadLen++] = static_cast<uint8_t>(tempC_x100 & 0xFF);
    payload[payloadLen++] = static_cast<uint8_t>((tempC_x100 >> 8) & 0xFF);
    payload[payloadLen++] = static_cast<uint8_t>(rh_x100 & 0xFF);
    payload[payloadLen++] = static_cast<uint8_t>((rh_x100 >> 8) & 0xFF);
  } else {
    payload[payloadLen++] = 0;
    payload[payloadLen++] = 0;
    payload[payloadLen++] = 0;
    payload[payloadLen++] = 0;
  }

  uint8_t frame[96] = {0};
  const size_t frameLen =
      protocol.Encode(dest, meshcore::kMsgSensorResponse, payload, payloadLen,
                      frame, sizeof(frame));
  if (frameLen == 0) {
    return;
  }

  LoRa.beginPacket();
  LoRa.write(frame, frameLen);
  LoRa.endPacket(false);
  LoRa.receive();
}

void handle_frame(const meshcore::Frame& frame) {
  if (frame.msgType == meshcore::kMsgSensorRequest && frame.payloadLen >= 2) {
    const uint8_t sensorId = frame.payload[0];
    const uint8_t requestId = frame.payload[1];
    if (sensorId == kSensorIdSht4x) {
      send_sensor_response(frame.src, requestId, kSensorStatusOk);
    } else {
      send_sensor_response(frame.src, requestId, kSensorStatusError);
    }
  } else if (frame.msgType == meshcore::kMsgPing) {
    if (frame.src == MC_BROADCAST_ID) {
      return;
    }

    uint8_t frameOut[96] = {0};
    const size_t frameLen =
        protocol.Encode(frame.src, meshcore::kMsgPong, nullptr, 0, frameOut,
                        sizeof(frameOut));
    if (frameLen > 0) {
      LoRa.beginPacket();
      LoRa.write(frameOut, frameLen);
      LoRa.endPacket(false);
      LoRa.receive();
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  while (!Serial) {
    delay(10);
  }

  Serial.println("Waiting 5s for serial attach...");
  delay(5000);

  log_meshcore_keys();

  Wire.begin();
  setup_sht4x();
  setup_lora();

  Serial.println("Meshcore sensor node ready");
}

void loop() {
  const int packetSize = LoRa.parsePacket();
  if (packetSize > 0) {
    last_snr_x4 = static_cast<int8_t>(lroundf(LoRa.packetSnr() * 4.0f));

    uint8_t buffer[255] = {0};
    size_t length = 0;
    while (LoRa.available()) {
      const int byteIn = LoRa.read();
      if (byteIn < 0) {
        break;
      }
      if (length < sizeof(buffer)) {
        buffer[length++] = static_cast<uint8_t>(byteIn);
      }
    }

    log_rx_packet(buffer, length, LoRa.packetRssi(), LoRa.packetSnr());

    meshcore::Frame frame;
    if (!protocol.Decode(buffer, length, frame)) {
      handle_meshcore_packet(buffer, length);
    } else if (frame.dest == MC_NODE_ID || frame.dest == MC_BROADCAST_ID) {
      handle_frame(frame);
    }
  }

  const uint32_t now = millis();
  if (MC_ENABLE_ADVERTS && now - last_advert_ms >= kAdvertIntervalMs) {
    last_advert_ms = now;
    send_meshcore_advert();
  }

  if (!has_known_peer() && now - last_discover_ms >= kDiscoverIntervalMs) {
    last_discover_ms = now;
    send_meshcore_discover_req();
  }

  delay(10);
}
