#include "meshcore_telemetry.h"

#include <math.h>

namespace meshcore {

namespace {
constexpr uint8_t kLppTypeAnalogInput = 0x02;
constexpr uint8_t kLppTypeTemperature = 0x67;
constexpr uint8_t kLppTypeHumidity = 0x68;
constexpr uint8_t kLppTypeBarometer = 0x73;
}  // namespace

TelemetryBuilder::TelemetryBuilder() {
  reset();
}

void TelemetryBuilder::reset() {
  length_ = 0;
}

size_t TelemetryBuilder::size() const {
  return length_;
}

const uint8_t* TelemetryBuilder::data() const {
  return buffer_;
}

bool TelemetryBuilder::addTemperatureC(float value, uint8_t channel) {
  const int16_t scaled = static_cast<int16_t>(lroundf(value * 10.0f));
  uint8_t payload[4] = {
      channel,
      kLppTypeTemperature,
      static_cast<uint8_t>((scaled >> 8) & 0xFF),
      static_cast<uint8_t>(scaled & 0xFF),
  };
  return append(payload, sizeof(payload));
}

bool TelemetryBuilder::addHumidity(float value, uint8_t channel) {
  const float clamped = (value < 0.0f) ? 0.0f : (value > 100.0f ? 100.0f : value);
  const uint8_t scaled =
      static_cast<uint8_t>(lroundf(clamped / 0.5f));
  uint8_t payload[3] = {
      channel,
      kLppTypeHumidity,
      scaled,
  };
  return append(payload, sizeof(payload));
}

bool TelemetryBuilder::addBarometerHpa(float value, uint8_t channel) {
  const uint16_t scaled =
      static_cast<uint16_t>(lroundf(value * 10.0f));
  uint8_t payload[4] = {
      channel,
      kLppTypeBarometer,
      static_cast<uint8_t>((scaled >> 8) & 0xFF),
      static_cast<uint8_t>(scaled & 0xFF),
  };
  return append(payload, sizeof(payload));
}

bool TelemetryBuilder::addAnalogInput(float value, uint8_t channel) {
  const int16_t scaled = static_cast<int16_t>(lroundf(value * 100.0f));
  uint8_t payload[4] = {
      channel,
      kLppTypeAnalogInput,
      static_cast<uint8_t>((scaled >> 8) & 0xFF),
      static_cast<uint8_t>(scaled & 0xFF),
  };
  return append(payload, sizeof(payload));
}

bool TelemetryBuilder::addLpp(uint8_t channel,
                              uint8_t type,
                              const uint8_t* payload,
                              size_t payload_len) {
  if (payload == nullptr && payload_len > 0) {
    return false;
  }
  if (length_ + 2 + payload_len > kMaxSize) {
    return false;
  }
  buffer_[length_++] = channel;
  buffer_[length_++] = type;
  if (payload_len > 0) {
    memcpy(buffer_ + length_, payload, payload_len);
    length_ += payload_len;
  }
  return true;
}

bool TelemetryBuilder::append(const uint8_t* data, size_t len) {
  if (length_ + len > kMaxSize) {
    return false;
  }
  memcpy(buffer_ + length_, data, len);
  length_ += len;
  return true;
}

}  // namespace meshcore
