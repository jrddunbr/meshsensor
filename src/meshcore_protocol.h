#pragma once

#include <Arduino.h>

namespace meshcore {

static const uint8_t kPreamble[2] = {0x4D, 0x43}; // "MC"
static const uint8_t kMaxPayload = 64;

enum MessageType : uint8_t {
  kMsgSensorRequest = 0x01,
  kMsgSensorResponse = 0x02,
  kMsgPing = 0x03,
  kMsgPong = 0x04,
};

enum Flags : uint8_t {
  kFlagAckRequest = 0x01,
  kFlagAckResponse = 0x02,
};

struct Frame {
  uint8_t version = 0;
  uint8_t flags = 0;
  uint16_t src = 0;
  uint16_t dest = 0;
  uint8_t msgType = 0;
  uint8_t seq = 0;
  uint8_t payloadLen = 0;
  uint8_t payload[kMaxPayload] = {0};
};

class Protocol {
 public:
  explicit Protocol(uint16_t nodeId);

  size_t Encode(uint16_t dest,
                uint8_t msgType,
                const uint8_t* payload,
                uint8_t payloadLen,
                uint8_t* out,
                size_t outMax);

  bool Decode(const uint8_t* data, size_t len, Frame& out) const;

  uint16_t node_id() const { return nodeId_; }
  uint8_t next_seq();

 private:
  uint16_t crc16_ccitt(const uint8_t* data, size_t len) const;

  uint16_t nodeId_;
  uint8_t seq_ = 0;
};

}  // namespace meshcore
