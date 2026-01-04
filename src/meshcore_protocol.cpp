#include "meshcore_protocol.h"

#include "config.h"

namespace meshcore {

namespace {
constexpr size_t kHeaderSize = 2 + 1 + 1 + 2 + 2 + 1 + 1 + 1;
constexpr size_t kCrcSize = 2;
}  // namespace

Protocol::Protocol(uint16_t nodeId) : nodeId_(nodeId) {}

uint8_t Protocol::next_seq() {
  return ++seq_;
}

size_t Protocol::Encode(uint16_t dest,
                        uint8_t msgType,
                        const uint8_t* payload,
                        uint8_t payloadLen,
                        uint8_t* out,
                        size_t outMax) {
  if (payloadLen > kMaxPayload) {
    return 0;
  }

  const size_t totalLen = kHeaderSize + payloadLen + kCrcSize;
  if (outMax < totalLen) {
    return 0;
  }

  size_t offset = 0;
  out[offset++] = kPreamble[0];
  out[offset++] = kPreamble[1];
  out[offset++] = MC_PROTOCOL_VERSION;
  out[offset++] = 0x00;
  out[offset++] = static_cast<uint8_t>(nodeId_ & 0xFF);
  out[offset++] = static_cast<uint8_t>((nodeId_ >> 8) & 0xFF);
  out[offset++] = static_cast<uint8_t>(dest & 0xFF);
  out[offset++] = static_cast<uint8_t>((dest >> 8) & 0xFF);
  out[offset++] = msgType;
  out[offset++] = next_seq();
  out[offset++] = payloadLen;

  if (payloadLen > 0 && payload != nullptr) {
    memcpy(out + offset, payload, payloadLen);
    offset += payloadLen;
  }

  const uint16_t crc = crc16_ccitt(out, offset);
  out[offset++] = static_cast<uint8_t>(crc & 0xFF);
  out[offset++] = static_cast<uint8_t>((crc >> 8) & 0xFF);

  return offset;
}

bool Protocol::Decode(const uint8_t* data, size_t len, Frame& out) const {
  if (len < kHeaderSize + kCrcSize) {
    return false;
  }

  if (data[0] != kPreamble[0] || data[1] != kPreamble[1]) {
    return false;
  }

  const uint16_t crcExpected =
      static_cast<uint16_t>(data[len - 2]) |
      static_cast<uint16_t>(data[len - 1] << 8);
  const uint16_t crcActual = crc16_ccitt(data, len - 2);
  if (crcExpected != crcActual) {
    return false;
  }

  size_t offset = 2;
  out.version = data[offset++];
  out.flags = data[offset++];
  out.src = static_cast<uint16_t>(data[offset++]);
  out.src |= static_cast<uint16_t>(data[offset++]) << 8;
  out.dest = static_cast<uint16_t>(data[offset++]);
  out.dest |= static_cast<uint16_t>(data[offset++]) << 8;
  out.msgType = data[offset++];
  out.seq = data[offset++];
  out.payloadLen = data[offset++];

  if (out.version != MC_PROTOCOL_VERSION) {
    return false;
  }

  if (out.payloadLen > kMaxPayload) {
    return false;
  }

  if (len != kHeaderSize + out.payloadLen + kCrcSize) {
    return false;
  }

  if (out.payloadLen > 0) {
    memcpy(out.payload, data + offset, out.payloadLen);
  }

  return true;
}

uint16_t Protocol::crc16_ccitt(const uint8_t* data, size_t len) const {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; ++bit) {
      if (crc & 0x8000) {
        crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
      } else {
        crc <<= 1;
      }
    }
  }
  return crc;
}

}  // namespace meshcore
