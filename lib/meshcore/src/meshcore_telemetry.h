#pragma once

#include <Arduino.h>

namespace meshcore {

class TelemetryBuilder {
 public:
  static constexpr size_t kMaxSize = 32;

  TelemetryBuilder();

  void reset();
  size_t size() const;
  const uint8_t* data() const;

  bool addTemperatureC(float value, uint8_t channel = 1);
  bool addHumidity(float value, uint8_t channel = 1);
  bool addBarometerHpa(float value, uint8_t channel = 1);
  bool addAnalogInput(float value, uint8_t channel = 1);
  bool addLpp(uint8_t channel,
              uint8_t type,
              const uint8_t* payload,
              size_t payload_len);

 private:
  bool append(const uint8_t* data, size_t len);

  uint8_t buffer_[kMaxSize] = {0};
  size_t length_ = 0;
};

}  // namespace meshcore
