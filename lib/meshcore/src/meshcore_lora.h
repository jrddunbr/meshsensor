#pragma once

#include <Arduino.h>

#include "meshcore_config.h"

namespace meshcore {

class LoraRadio {
 public:
  bool begin(const Config::LoraConfig& config, Stream* log, bool debug);
  int poll(uint8_t* buffer, size_t max_len, int* rssi, float* snr);
  void send(const uint8_t* data, size_t len);

 private:
  Stream* log_ = nullptr;
  bool debug_ = false;
  Config::LoraConfig config_ = {};
};

}  // namespace meshcore
