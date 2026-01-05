#pragma once

#include <Arduino.h>

#include "meshcore_config.h"

namespace meshcore {

class LoraRadio {
 public:
  bool begin(const Config::LoraConfig& config, Stream* log, bool debug);
  int poll(uint8_t* buffer, size_t max_len, int* rssi, float* snr);
  void send(const uint8_t* data, size_t len);
#ifdef MESHCORE_TEST
  void inject_rx(const uint8_t* data, size_t len, int rssi, float snr);
  bool take_tx(uint8_t* out, size_t max_len, size_t* out_len);
#endif

 private:
  Stream* log_ = nullptr;
  bool debug_ = false;
  Config::LoraConfig config_ = {};
#ifdef MESHCORE_TEST
  uint8_t rx_buf_[255] = {0};
  size_t rx_len_ = 0;
  int rx_rssi_ = 0;
  float rx_snr_ = 0.0f;
  bool rx_ready_ = false;
  uint8_t tx_buf_[255] = {0};
  size_t tx_len_ = 0;
  bool tx_ready_ = false;
#endif
};

}  // namespace meshcore
