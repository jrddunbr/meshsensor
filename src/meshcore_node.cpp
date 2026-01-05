#include "meshcore_node.h"

#include <math.h>
#include <string.h>

#if defined(ARDUINO_ARCH_RP2040)
  #include <pico/unique_id.h>
#endif

#include <ed_25519.h>

#include "meshcore_crypto.h"

namespace meshcore {

namespace {

constexpr uint8_t kRouteMask = 0x03;
constexpr uint8_t kTypeShift = 2;
constexpr uint8_t kTypeMask = 0x0F;

constexpr uint8_t kRouteTransportFlood = 0x00;
constexpr uint8_t kRouteFlood = 0x01;
constexpr uint8_t kRouteDirect = 0x02;
constexpr uint8_t kRouteTransportDirect = 0x03;

constexpr uint8_t kPayloadReq = 0x00;
constexpr uint8_t kPayloadResponse = 0x01;
constexpr uint8_t kPayloadTxt = 0x02;
constexpr uint8_t kPayloadAdvert = 0x04;
constexpr uint8_t kPayloadControl = 0x0B;

constexpr uint8_t kCtlDiscoverReq = 0x80;
constexpr uint8_t kCtlDiscoverResp = 0x90;

constexpr uint8_t kAdvTypeSensor = 0x04;
constexpr uint8_t kDiscoverFilterSensor = (1 << kAdvTypeSensor);
constexpr uint8_t kPubKeyPrefixSize = 8;
constexpr uint8_t kHashSize = 1;

constexpr uint8_t kAdvFlagHasLocation = 0x10;
constexpr uint8_t kAdvFlagHasFeature1 = 0x20;
constexpr uint8_t kAdvFlagHasFeature2 = 0x40;
constexpr uint8_t kAdvFlagHasName = 0x80;

constexpr uint32_t kAdvertEpochBase = 1700000000UL;
constexpr uint8_t kReqTelemetry = 0x03;

const char* kDefaultNodeName = "Meshcore Sensor";

}  // namespace

Node::Node() = default;

bool Node::begin(const Config& config, const Hooks& hooks) {
  config_ = config;
  hooks_ = hooks;
  if (unique_id_len_ == 0) {
    setup_rp2040_unique_id();
  }
  init_keys();
  if (config_.print_keys) {
    log_keys();
  }
  radio_ready_ =
      lora_radio_.begin(config_.lora, config_.log, config_.debug);
  if (!radio_ready_ && debug_enabled()) {
    log_stream()->println("MeshCore radio init failed");
  }
  return radio_ready_;
}

#ifdef MESHCORE_TEST
LoraRadio& Node::test_radio() {
  return lora_radio_;
}
#endif

bool Node::setup_rp2040_unique_id() {
#if defined(ARDUINO_ARCH_RP2040)
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  set_unique_id(id.id, sizeof(id.id));
  return true;
#else
  return false;
#endif
}

void Node::set_unique_id(const uint8_t* unique_id, size_t unique_id_len) {
  if (unique_id == nullptr || unique_id_len == 0) {
    unique_id_len_ = 0;
    return;
  }
  const size_t copy_len =
      (unique_id_len > sizeof(unique_id_)) ? sizeof(unique_id_) : unique_id_len;
  memcpy(unique_id_, unique_id, copy_len);
  unique_id_len_ = copy_len;
}

void Node::loop(uint32_t now_ms) {
  if (radio_ready_) {
    uint8_t buffer[255] = {0};
    int rssi = 0;
    float snr = 0.0f;
    const int length = lora_radio_.poll(buffer, sizeof(buffer), &rssi, &snr);
    if (length > 0) {
      handle_packet(buffer, static_cast<size_t>(length), rssi, snr);
    }
  }
  if (config_.enable_adverts &&
      now_ms - last_advert_ms_ >= config_.advert_interval_ms) {
    last_advert_ms_ = now_ms;
    send_advert(now_ms);
  }
}

void Node::handle_packet(const uint8_t* data, size_t len, int rssi, float snr) {
  last_snr_x4_ = static_cast<int8_t>(lroundf(snr * 4.0f));
  if (debug_enabled()) {
    log_rx_packet(data, len, rssi, snr);
  }
  handle_meshcore_packet(data, len);
}

void Node::init_keys() {
  if (keys_ready_) {
    return;
  }

  uint8_t seed[32] = {0};
  const uint8_t node_lo = static_cast<uint8_t>(config_.node_id & 0xFF);
  const uint8_t node_hi = static_cast<uint8_t>((config_.node_id >> 8) & 0xFF);
  for (size_t i = 0; i < sizeof(seed); ++i) {
    uint8_t basis = node_lo;
    if (unique_id_len_ > 0) {
      basis = unique_id_[i % unique_id_len_];
    }
    seed[i] = static_cast<uint8_t>(basis ^
                                   ((i & 1u) ? node_hi : node_lo) ^
                                   (0xA5u + static_cast<uint8_t>(i * 7u)));
  }

  ed25519_create_keypair(pub_key_, prv_key_, seed);
  keys_ready_ = true;
}

void Node::log_keys() {
  if (!debug_enabled()) {
    return;
  }

  char b64[128] = {0};
  const size_t pub_len = meshcore_crypto::base64_encode(
      pub_key_, sizeof(pub_key_), b64, sizeof(b64));
  log_stream()->print("MeshCore pubkey (b64): ");
  log_stream()->println(pub_len > 0 ? b64 : "<err>");

  const size_t prv_len = meshcore_crypto::base64_encode(
      prv_key_, sizeof(prv_key_), b64, sizeof(b64));
  log_stream()->print("MeshCore prvkey (b64): ");
  log_stream()->println(prv_len > 0 ? b64 : "<err>");

  log_stream()->print("MeshCore node hash: 0x");
  log_stream()->println(pub_key_[0], HEX);
}

void Node::log_rx_packet(const uint8_t* data, size_t len, int rssi, float snr) {
  if (!debug_enabled()) {
    return;
  }
  log_stream()->print("RX len=");
  log_stream()->print(len);
  log_stream()->print(" rssi=");
  log_stream()->print(rssi);
  log_stream()->print(" snr=");
  log_stream()->println(snr, 2);
  for (size_t i = 0; i < len; ++i) {
    if (i % 16 == 0) {
      log_stream()->print("  ");
    }
    if (data[i] < 0x10) {
      log_stream()->print('0');
    }
    log_stream()->print(data[i], HEX);
    if (i % 16 == 15 || i == len - 1) {
      log_stream()->println();
    } else {
      log_stream()->print(' ');
    }
  }
}

bool Node::handle_meshcore_packet(const uint8_t* data, size_t len) {
  if (len < 2) {
    return false;
  }

  const uint8_t header = data[0];
  const uint8_t route = header & kRouteMask;
  const uint8_t payload_type = (header >> kTypeShift) & kTypeMask;

  size_t offset = 1;
  if (route == kRouteTransportDirect || route == kRouteTransportFlood) {
    if (len < offset + 4 + 1) {
      return false;
    }
    offset += 4;
  }

  if (len < offset + 1) {
    return false;
  }

  const uint8_t path_len = data[offset++];
  if (len < offset + path_len) {
    return false;
  }

  const uint8_t* payload = data + offset + path_len;
  const size_t payload_len = len - (offset + path_len);

  if (payload_type == kPayloadControl) {
    return handle_control_payload(payload, payload_len);
  }
  if (payload_type == kPayloadAdvert) {
    return handle_advert_payload(payload, payload_len);
  }
  if (payload_type == kPayloadReq || payload_type == kPayloadResponse ||
      payload_type == kPayloadTxt) {
    return handle_data_payload(payload_type, payload, payload_len);
  }

  return false;
}

bool Node::handle_control_payload(const uint8_t* payload, size_t payload_len) {
  if (payload_len < 6) {
    return false;
  }

  const uint8_t flags = payload[0];
  const uint8_t sub_type = flags & 0xF0;

  if (sub_type == kCtlDiscoverResp) {
    const int8_t resp_snr = static_cast<int8_t>(payload[1]);
    uint32_t tag = 0;
    memcpy(&tag, payload + 2, sizeof(tag));
    const size_t pub_len = payload_len - 6;
    if (pub_len < kPubKeyPrefixSize) {
      return true;
    }

    if (debug_enabled()) {
      log_stream()->print("MeshCore discover resp tag=0x");
      log_stream()->print(tag, HEX);
      log_stream()->print(" snr_x4=");
      log_stream()->println(resp_snr);
    }

    if (pub_len < meshcore_crypto::kPubKeySize) {
      if (debug_enabled()) {
        log_stream()->println("MeshCore discover resp: prefix only");
      }
      return true;
    }

    Peer* peer = upsert_peer(payload + 6);
    peer->valid = true;
    memcpy(peer->pub_key, payload + 6, meshcore_crypto::kPubKeySize);
    ed25519_key_exchange(peer->shared_secret, peer->pub_key, prv_key_);
    if (debug_enabled()) {
      log_stream()->print("MeshCore peer learned hash=0x");
      log_stream()->println(peer->pub_key[0], HEX);
    }
    return true;
  }

  if (sub_type != kCtlDiscoverReq) {
    return false;
  }

  const uint8_t filter = payload[1];
  uint32_t tag = 0;
  memcpy(&tag, payload + 2, sizeof(tag));
  uint32_t since = 0;
  if (payload_len >= 10) {
    memcpy(&since, payload + 6, sizeof(since));
  }

  if (debug_enabled()) {
    log_stream()->print("MeshCore discover req: filter=0x");
    log_stream()->print(filter, HEX);
    log_stream()->print(" prefix=");
    log_stream()->print((flags & 0x01) ? 1 : 0);
    log_stream()->print(" since=");
    log_stream()->print(since);
    log_stream()->print(" snr_x4=");
    log_stream()->println(last_snr_x4_);
  }

  if ((filter & kDiscoverFilterSensor) == 0) {
    return true;
  }

  const bool prefix_only = (flags & 0x01) != 0;
  const size_t resp_payload_len =
      prefix_only ? 6 + kPubKeyPrefixSize : 6 + meshcore_crypto::kPubKeySize;
  uint8_t resp[2 + 4 + 6 + meshcore_crypto::kPubKeySize] = {0};
  size_t resp_offset = 0;
  resp[resp_offset++] =
      static_cast<uint8_t>((kPayloadControl << kTypeShift) | kRouteDirect);
  resp[resp_offset++] = 0x00;

  resp[resp_offset++] = static_cast<uint8_t>(kCtlDiscoverResp | kAdvTypeSensor);
  resp[resp_offset++] = static_cast<uint8_t>(last_snr_x4_);
  memcpy(resp + resp_offset, &tag, sizeof(tag));
  resp_offset += sizeof(tag);
  memcpy(resp + resp_offset, pub_key_, resp_payload_len - 6);
  resp_offset += resp_payload_len - 6;

  if (debug_enabled()) {
    log_stream()->println("MeshCore discover response sent");
  }
  if (radio_ready_) {
    lora_radio_.send(resp, resp_offset);
  }
  return true;
}

bool Node::handle_advert_payload(const uint8_t* payload, size_t payload_len) {
  if (payload_len < meshcore_crypto::kPubKeySize + 4 + 64) {
    return false;
  }

  size_t offset = 0;
  const uint8_t* pub_key = payload + offset;
  offset += meshcore_crypto::kPubKeySize;

  uint32_t timestamp = 0;
  memcpy(&timestamp, payload + offset, sizeof(timestamp));
  offset += sizeof(timestamp);

  const uint8_t* signature = payload + offset;
  offset += 64;

  size_t app_len = (payload_len > offset) ? (payload_len - offset) : 0;
  if (app_len > 32) {
    app_len = 32;
  }

  uint8_t message[meshcore_crypto::kPubKeySize + 4 + 32] = {0};
  size_t msg_len = 0;
  memcpy(message + msg_len, pub_key, meshcore_crypto::kPubKeySize);
  msg_len += meshcore_crypto::kPubKeySize;
  memcpy(message + msg_len, &timestamp, sizeof(timestamp));
  msg_len += sizeof(timestamp);
  if (app_len > 0) {
    memcpy(message + msg_len, payload + offset, app_len);
    msg_len += app_len;
  }

  if (!ed25519_verify(signature, message, msg_len, pub_key)) {
    if (debug_enabled()) {
      log_stream()->println("MeshCore advert signature invalid");
    }
    return true;
  }

  Peer* peer = upsert_peer(pub_key);
  peer->valid = true;
  memcpy(peer->pub_key, pub_key, meshcore_crypto::kPubKeySize);
  ed25519_key_exchange(peer->shared_secret, pub_key, prv_key_);
  peer->last_advert_ts = timestamp;
  peer->type = 0;
  peer->name[0] = '\0';

  if (app_len > 0) {
    const uint8_t flags = payload[offset];
    peer->type = flags & 0x0F;

    size_t idx = 1;
    if (flags & kAdvFlagHasLocation) {
      idx += 8;
    }
    if (flags & kAdvFlagHasFeature1) {
      idx += 2;
    }
    if (flags & kAdvFlagHasFeature2) {
      idx += 2;
    }
    if (flags & kAdvFlagHasName) {
      const size_t name_len = (idx < app_len) ? (app_len - idx) : 0;
      const size_t copy_len =
          (name_len >= sizeof(peer->name)) ? sizeof(peer->name) - 1 : name_len;
      if (copy_len > 0) {
        memcpy(peer->name, payload + offset + idx, copy_len);
        peer->name[copy_len] = '\0';
      }
    }
  }

  if (debug_enabled()) {
    log_stream()->print("MeshCore advert ok: hash=0x");
    log_stream()->print(peer->pub_key[0], HEX);
    log_stream()->print(" type=");
    log_stream()->print(peer->type);
    if (peer->name[0] != '\0') {
      log_stream()->print(" name=");
      log_stream()->print(peer->name);
    }
    log_stream()->println();
  }
  return true;
}

bool Node::handle_data_payload(uint8_t payload_type,
                               const uint8_t* payload,
                               size_t payload_len) {
  if (payload_len < kHashSize * 2 + meshcore_crypto::kCipherMacSize) {
    return false;
  }

  const uint8_t dest_hash = payload[0];
  const uint8_t src_hash = payload[1];
  if (dest_hash != pub_key_[0]) {
    if (debug_enabled()) {
      log_stream()->print("MeshCore data: dest hash 0x");
      log_stream()->print(dest_hash, HEX);
      log_stream()->print(" != ours 0x");
      log_stream()->println(pub_key_[0], HEX);
    }
    return true;
  }

  Peer* peer = find_peer_by_hash(src_hash);
  if (peer == nullptr) {
    if (debug_enabled()) {
      log_stream()->print("MeshCore data: unknown src hash 0x");
      log_stream()->println(src_hash, HEX);
    }
    return true;
  }

  const uint8_t* cipher = payload + 2;
  const int cipher_len = static_cast<int>(payload_len - 2);
  uint8_t plain[192] = {0};
  const int plain_len = meshcore_crypto::mac_then_decrypt(
      peer->shared_secret, plain, cipher, cipher_len);
  if (plain_len <= 0) {
    if (debug_enabled()) {
      log_stream()->println("MeshCore data: MAC check failed");
    }
    return true;
  }

  if (payload_type == kPayloadReq && plain_len >= 5) {
    uint32_t ts = 0;
    memcpy(&ts, plain, sizeof(ts));
    const uint8_t req_type = plain[4];
    if (debug_enabled()) {
      log_stream()->print("MeshCore REQ from 0x");
      log_stream()->print(src_hash, HEX);
      log_stream()->print(" type=0x");
      log_stream()->print(req_type, HEX);
      log_stream()->print(" ts=");
      log_stream()->println(ts);
    }
    if (req_type == kReqTelemetry) {
      send_telemetry_response(src_hash, peer->shared_secret, ts);
    }
  } else if (payload_type == kPayloadResponse && plain_len >= 4) {
    uint32_t tag = 0;
    memcpy(&tag, plain, sizeof(tag));
    if (debug_enabled()) {
      log_stream()->print("MeshCore RESP from 0x");
      log_stream()->print(src_hash, HEX);
      log_stream()->print(" tag=0x");
      log_stream()->println(tag, HEX);
    }
  } else if (payload_type == kPayloadTxt && plain_len >= 5) {
    uint32_t ts = 0;
    memcpy(&ts, plain, sizeof(ts));
    const uint8_t flags = plain[4];
    const int msg_len = plain_len - 5;
    char msg[129] = {0};
    const int copy_len =
        (msg_len >= static_cast<int>(sizeof(msg))) ? sizeof(msg) - 1 : msg_len;
    if (copy_len > 0) {
      memcpy(msg, plain + 5, copy_len);
      msg[copy_len] = '\0';
    }
    if (debug_enabled()) {
      log_stream()->print("MeshCore TXT from 0x");
      log_stream()->print(src_hash, HEX);
      log_stream()->print(" flags=0x");
      log_stream()->print(flags, HEX);
      log_stream()->print(" ts=");
      log_stream()->print(ts);
      log_stream()->print(" msg=");
      log_stream()->println(msg);
    }
  } else {
    if (debug_enabled()) {
      log_stream()->print("MeshCore data type 0x");
      log_stream()->print(payload_type, HEX);
      log_stream()->print(" len=");
      log_stream()->println(plain_len);
    }
  }

  return true;
}

void Node::send_advert(uint32_t now_ms) {
  const char* name = config_.node_name;
  if (name == nullptr || name[0] == '\0') {
    name = kDefaultNodeName;
  }
  size_t name_len = strlen(name);
  if (name_len > 31) {
    name_len = 31;
  }

  const size_t app_len = 1 + name_len;
  uint8_t app_data[32] = {0};
  app_data[0] = static_cast<uint8_t>(kAdvTypeSensor | kAdvFlagHasName);
  memcpy(app_data + 1, name, name_len);

  const uint32_t timestamp = kAdvertEpochBase + (now_ms / 1000UL);

  uint8_t message[meshcore_crypto::kPubKeySize + 4 + 32] = {0};
  size_t msg_len = 0;
  memcpy(message + msg_len, pub_key_, meshcore_crypto::kPubKeySize);
  msg_len += meshcore_crypto::kPubKeySize;
  memcpy(message + msg_len, &timestamp, sizeof(timestamp));
  msg_len += sizeof(timestamp);
  memcpy(message + msg_len, app_data, app_len);
  msg_len += app_len;

  uint8_t signature[64] = {0};
  ed25519_sign(signature, message, msg_len, pub_key_, prv_key_);

  uint8_t packet[2 + meshcore_crypto::kPubKeySize + 4 + 64 + 32] = {0};
  size_t offset = 0;
  packet[offset++] =
      static_cast<uint8_t>((kPayloadAdvert << kTypeShift) | kRouteDirect);
  packet[offset++] = 0x00;
  memcpy(packet + offset, pub_key_, meshcore_crypto::kPubKeySize);
  offset += meshcore_crypto::kPubKeySize;
  memcpy(packet + offset, &timestamp, sizeof(timestamp));
  offset += sizeof(timestamp);
  memcpy(packet + offset, signature, sizeof(signature));
  offset += sizeof(signature);
  memcpy(packet + offset, app_data, app_len);
  offset += app_len;

  if (debug_enabled()) {
    log_stream()->println("MeshCore advert sent");
  }
  if (radio_ready_) {
    lora_radio_.send(packet, offset);
  }
}


void Node::send_telemetry_response(uint8_t dest_hash,
                                   const uint8_t* shared_secret,
                                   uint32_t tag) {
  if (hooks_.fill_telemetry == nullptr) {
    if (debug_enabled()) {
      log_stream()->println("MeshCore telemetry: no provider");
    }
    return;
  }

  TelemetryBuilder builder;
  hooks_.fill_telemetry(hooks_.ctx, builder);
  const size_t lpp_len = builder.size();
  if (lpp_len == 0) {
    if (debug_enabled()) {
      log_stream()->println("MeshCore telemetry: no data");
    }
    return;
  }

  uint8_t plain[4 + 32] = {0};
  memcpy(plain, &tag, sizeof(tag));
  memcpy(plain + 4, builder.data(), lpp_len);
  const int plain_len = static_cast<int>(4 + lpp_len);

  uint8_t enc[2 + 64] = {0};
  const int enc_len =
      meshcore_crypto::encrypt_then_mac(shared_secret, enc, plain, plain_len);
  if (enc_len <= 0) {
    if (debug_enabled()) {
      log_stream()->println("MeshCore telemetry: encrypt failed");
    }
    return;
  }

  uint8_t packet[2 + 2 + 2 + 64] = {0};
  size_t offset = 0;
  packet[offset++] =
      static_cast<uint8_t>((kPayloadResponse << kTypeShift) | kRouteFlood);
  packet[offset++] = 0x00;
  packet[offset++] = dest_hash;
  packet[offset++] = pub_key_[0];
  memcpy(packet + offset, enc, enc_len);
  offset += static_cast<size_t>(enc_len);

  if (debug_enabled()) {
    log_stream()->println("MeshCore telemetry response sent");
  }
  if (radio_ready_) {
    lora_radio_.send(packet, offset);
  }
}

Node::Peer* Node::find_peer_by_hash(uint8_t hash) {
  for (size_t i = 0; i < kMaxPeers; ++i) {
    if (peers_[i].valid && peers_[i].pub_key[0] == hash) {
      return &peers_[i];
    }
  }
  return nullptr;
}

Node::Peer* Node::upsert_peer(const uint8_t* pub_key) {
  Peer* slot = find_peer_by_hash(pub_key[0]);
  if (slot != nullptr) {
    return slot;
  }
  for (size_t i = 0; i < kMaxPeers; ++i) {
    if (!peers_[i].valid) {
      return &peers_[i];
    }
  }
  return &peers_[0];
}

bool Node::debug_enabled() const {
  return config_.debug && config_.log != nullptr;
}

Stream* Node::log_stream() const {
  return config_.log;
}

}  // namespace meshcore
