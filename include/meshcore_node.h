#pragma once

#include <Arduino.h>

#include "meshcore_config.h"
#include "meshcore_lora.h"

namespace meshcore {

class Node {
 public:
  Node();

  bool begin(const Config& config, const Hooks& hooks);
  bool setup_rp2040_unique_id();
  void set_unique_id(const uint8_t* unique_id, size_t unique_id_len);
#ifdef MESHCORE_TEST
  LoraRadio& test_radio();
#endif

  void handle_packet(const uint8_t* data, size_t len, int rssi, float snr);
  void loop(uint32_t now_ms);

 private:
  void init_keys();
  void log_keys();
  void log_rx_packet(const uint8_t* data, size_t len, int rssi, float snr);

  bool handle_meshcore_packet(const uint8_t* data, size_t len);
  bool handle_control_payload(const uint8_t* payload, size_t payload_len);
  bool handle_advert_payload(const uint8_t* payload, size_t payload_len);
  bool handle_data_payload(uint8_t payload_type,
                           const uint8_t* payload,
                           size_t payload_len);

  void send_advert(uint32_t now_ms);
  void send_telemetry_response(uint8_t dest_hash, const uint8_t* shared_secret,
                               uint32_t tag);

  Config config_ = {};
  Hooks hooks_ = {};
  LoraRadio lora_radio_;
  bool radio_ready_ = false;
  bool keys_ready_ = false;
  int8_t last_snr_x4_ = 0;
  uint32_t last_advert_ms_ = 0;
  uint8_t pub_key_[32] = {0};
  uint8_t prv_key_[64] = {0};
  uint8_t unique_id_[16] = {0};
  size_t unique_id_len_ = 0;

  struct Peer {
    bool valid = false;
    uint8_t pub_key[32] = {0};
    uint8_t shared_secret[32] = {0};
    uint32_t last_advert_ts = 0;
    uint8_t type = 0;
    char name[33] = {0};
  };

  static constexpr size_t kMaxPeers = 8;
  Peer peers_[kMaxPeers];

  Peer* find_peer_by_hash(uint8_t hash);
  Peer* upsert_peer(const uint8_t* pub_key);
  bool debug_enabled() const;
  Stream* log_stream() const;
};

}  // namespace meshcore
