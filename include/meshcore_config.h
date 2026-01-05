#pragma once

#include <Arduino.h>

#include "meshcore_telemetry.h"

namespace meshcore {

struct Config {
  uint16_t node_id = 0;
  const char* node_name = nullptr;
  bool enable_adverts = false;
  uint32_t advert_interval_ms = 0;
  bool debug = false;
  bool print_keys = false;
  Stream* log = nullptr;
  struct LoraConfig {
    long frequency = 0;
    int tx_power = 0;
    uint8_t spreading_factor = 7;
    long signal_bandwidth = 0;
    uint8_t coding_rate4 = 5;
    int cs_pin = -1;
    int rst_pin = -1;
    int irq_pin = -1;
    int sck_pin = -1;
    int miso_pin = -1;
    int mosi_pin = -1;
  } lora;
};

struct Hooks {
  void* ctx = nullptr;
  void (*fill_telemetry)(void* ctx, TelemetryBuilder& builder) = nullptr;
};

}  // namespace meshcore
