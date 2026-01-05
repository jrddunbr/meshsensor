#pragma once

#include <Arduino.h>

namespace meshcore_crypto {

constexpr size_t kPubKeySize = 32;
constexpr size_t kCipherKeySize = 16;
constexpr size_t kCipherMacSize = 2;

int encrypt(const uint8_t* shared_secret, uint8_t* dest, const uint8_t* src,
            int src_len);
int decrypt(const uint8_t* shared_secret, uint8_t* dest, const uint8_t* src,
            int src_len);
int encrypt_then_mac(const uint8_t* shared_secret, uint8_t* dest,
                     const uint8_t* src, int src_len);
int mac_then_decrypt(const uint8_t* shared_secret, uint8_t* dest,
                     const uint8_t* src, int src_len);

size_t base64_encode(const uint8_t* data, size_t len, char* out,
                     size_t out_max);

}  // namespace meshcore_crypto
