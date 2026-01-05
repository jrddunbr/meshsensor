#include "meshcore_lora.h"

#ifdef MESHCORE_TEST

#include <string.h>

namespace meshcore {

bool LoraRadio::begin(const Config::LoraConfig& config,
                      Stream* log,
                      bool debug) {
  config_ = config;
  log_ = log;
  debug_ = debug;
  return true;
}

void LoraRadio::send(const uint8_t* data, size_t len) {
  const size_t copy_len = (len > sizeof(tx_buf_)) ? sizeof(tx_buf_) : len;
  memcpy(tx_buf_, data, copy_len);
  tx_len_ = copy_len;
  tx_ready_ = true;
}

int LoraRadio::poll(uint8_t* buffer, size_t max_len, int* rssi, float* snr) {
  if (!rx_ready_) {
    return 0;
  }
  const size_t copy_len = (rx_len_ > max_len) ? max_len : rx_len_;
  memcpy(buffer, rx_buf_, copy_len);
  if (rssi != nullptr) {
    *rssi = rx_rssi_;
  }
  if (snr != nullptr) {
    *snr = rx_snr_;
  }
  rx_ready_ = false;
  return static_cast<int>(copy_len);
}

void LoraRadio::inject_rx(const uint8_t* data,
                          size_t len,
                          int rssi,
                          float snr) {
  const size_t copy_len = (len > sizeof(rx_buf_)) ? sizeof(rx_buf_) : len;
  memcpy(rx_buf_, data, copy_len);
  rx_len_ = copy_len;
  rx_rssi_ = rssi;
  rx_snr_ = snr;
  rx_ready_ = true;
}

bool LoraRadio::take_tx(uint8_t* out, size_t max_len, size_t* out_len) {
  if (!tx_ready_) {
    return false;
  }
  const size_t copy_len = (tx_len_ > max_len) ? max_len : tx_len_;
  memcpy(out, tx_buf_, copy_len);
  if (out_len != nullptr) {
    *out_len = copy_len;
  }
  tx_ready_ = false;
  return true;
}

}  // namespace meshcore

#else

#include <SPI.h>
#include <LoRa.h>

namespace meshcore {

namespace {
constexpr uint8_t kMeshcoreSyncWord = 0x12;
constexpr uint16_t kMeshcorePreambleLength = 16;
constexpr bool kMeshcoreCrcEnabled = true;
}  // namespace

bool LoraRadio::begin(const Config::LoraConfig& config,
                      Stream* log,
                      bool debug) {
  config_ = config;
  log_ = log;
  debug_ = debug;

  if (debug_ && log_) {
    log_->println("LoRa init: reset + SPI setup");
  }

  if (config_.rst_pin >= 0) {
    pinMode(config_.rst_pin, OUTPUT);
    digitalWrite(config_.rst_pin, HIGH);
  }

#if defined(ARDUINO_ARCH_RP2040)
  if (config_.sck_pin >= 0) {
    SPI.setSCK(config_.sck_pin);
  }
  if (config_.mosi_pin >= 0) {
    SPI.setTX(config_.mosi_pin);
  }
  if (config_.miso_pin >= 0) {
    SPI.setRX(config_.miso_pin);
  }
#endif
  SPI.begin();

  LoRa.setSPI(SPI);
  LoRa.setPins(config_.cs_pin, config_.rst_pin, config_.irq_pin);

  if (debug_ && log_) {
    log_->print("LoRa pins CS=");
    log_->print(config_.cs_pin);
    log_->print(" RST=");
    log_->print(config_.rst_pin);
    log_->print(" IRQ=");
    log_->println(config_.irq_pin);
    log_->print("LoRa freq=");
    log_->println(config_.frequency);
    log_->print("LoRa SPI pins SCK=");
    log_->print(config_.sck_pin);
    log_->print(" MOSI=");
    log_->print(config_.mosi_pin);
    log_->print(" MISO=");
    log_->println(config_.miso_pin);
  }

  if (!LoRa.begin(config_.frequency)) {
    if (debug_ && log_) {
      log_->println("LoRa init failed");
    }
    return false;
  }

  LoRa.setSyncWord(kMeshcoreSyncWord);
  LoRa.setTxPower(config_.tx_power);
  LoRa.setSpreadingFactor(config_.spreading_factor);
  LoRa.setSignalBandwidth(config_.signal_bandwidth);
  LoRa.setCodingRate4(config_.coding_rate4);
  LoRa.setPreambleLength(kMeshcorePreambleLength);
  if (kMeshcoreCrcEnabled) {
    LoRa.enableCrc();
  } else {
    LoRa.disableCrc();
  }
  LoRa.receive();

  if (debug_ && log_) {
    log_->print("LoRa sync word=0x");
    log_->println(kMeshcoreSyncWord, HEX);
    log_->print("LoRa power=");
    log_->print(config_.tx_power);
    log_->print(" sf=");
    log_->print(config_.spreading_factor);
    log_->print(" bw=");
    log_->print(config_.signal_bandwidth);
    log_->print(" cr4=");
    log_->print(config_.coding_rate4);
    log_->print(" preamble=");
    log_->print(kMeshcorePreambleLength);
    log_->print(" crc=");
    log_->println(kMeshcoreCrcEnabled ? 1 : 0);
    log_->println("LoRa init OK");
  }

  return true;
}

void LoraRadio::send(const uint8_t* data, size_t len) {
  LoRa.beginPacket();
  LoRa.write(data, len);
  LoRa.endPacket(false);
  LoRa.receive();
}

int LoraRadio::poll(uint8_t* buffer, size_t max_len, int* rssi, float* snr) {
  const int packet_size = LoRa.parsePacket();
  if (packet_size <= 0) {
    return 0;
  }

  size_t length = 0;
  while (LoRa.available()) {
    const int byte_in = LoRa.read();
    if (byte_in < 0) {
      break;
    }
    if (length < max_len) {
      buffer[length++] = static_cast<uint8_t>(byte_in);
    }
  }

  if (rssi != nullptr) {
    *rssi = LoRa.packetRssi();
  }
  if (snr != nullptr) {
    *snr = LoRa.packetSnr();
  }

  return static_cast<int>(length);
}

}  // namespace meshcore

#endif
