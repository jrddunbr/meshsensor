#include "meshcore_crypto.h"

#ifndef MESHCORE_TEST
#include <AES.h>
#include <SHA256.h>
#endif

namespace meshcore_crypto {

#ifndef MESHCORE_TEST
int decrypt(const uint8_t* shared_secret, uint8_t* dest, const uint8_t* src,
            int src_len) {
  AES128 aes;
  uint8_t* dp = dest;
  const uint8_t* sp = src;

  aes.setKey(shared_secret, kCipherKeySize);
  while (sp - src < src_len) {
    aes.decryptBlock(dp, sp);
    dp += 16;
    sp += 16;
  }

  return sp - src;
}

int encrypt(const uint8_t* shared_secret, uint8_t* dest, const uint8_t* src,
            int src_len) {
  AES128 aes;
  uint8_t* dp = dest;

  aes.setKey(shared_secret, kCipherKeySize);
  while (src_len >= 16) {
    aes.encryptBlock(dp, src);
    dp += 16;
    src += 16;
    src_len -= 16;
  }
  if (src_len > 0) {
    uint8_t tmp[16] = {0};
    memcpy(tmp, src, src_len);
    aes.encryptBlock(dp, tmp);
    dp += 16;
  }
  return dp - dest;
}

int encrypt_then_mac(const uint8_t* shared_secret, uint8_t* dest,
                     const uint8_t* src, int src_len) {
  const int enc_len =
      encrypt(shared_secret, dest + kCipherMacSize, src, src_len);

  SHA256 sha;
  sha.resetHMAC(shared_secret, kPubKeySize);
  sha.update(dest + kCipherMacSize, enc_len);
  sha.finalizeHMAC(shared_secret, kPubKeySize, dest, kCipherMacSize);

  return kCipherMacSize + enc_len;
}

static bool hmac_matches(const uint8_t* shared_secret, const uint8_t* src,
                         int src_len) {
  uint8_t hmac[kCipherMacSize] = {0};
  SHA256 sha;
  sha.resetHMAC(shared_secret, kPubKeySize);
  sha.update(src + kCipherMacSize, src_len - kCipherMacSize);
  sha.finalizeHMAC(shared_secret, kPubKeySize, hmac, kCipherMacSize);
  return memcmp(hmac, src, kCipherMacSize) == 0;
}

int mac_then_decrypt(const uint8_t* shared_secret, uint8_t* dest,
                     const uint8_t* src, int src_len) {
  if (src_len <= static_cast<int>(kCipherMacSize)) {
    return 0;
  }
  if (!hmac_matches(shared_secret, src, src_len)) {
    return 0;
  }
  return decrypt(shared_secret, dest, src + kCipherMacSize,
                 src_len - kCipherMacSize);
}
#else
int decrypt(const uint8_t* shared_secret, uint8_t* dest, const uint8_t* src,
            int src_len) {
  (void)shared_secret;
  (void)dest;
  (void)src;
  (void)src_len;
  return 0;
}

int encrypt(const uint8_t* shared_secret, uint8_t* dest, const uint8_t* src,
            int src_len) {
  (void)shared_secret;
  (void)dest;
  (void)src;
  (void)src_len;
  return 0;
}

int encrypt_then_mac(const uint8_t* shared_secret, uint8_t* dest,
                     const uint8_t* src, int src_len) {
  (void)shared_secret;
  (void)dest;
  (void)src;
  (void)src_len;
  return 0;
}

int mac_then_decrypt(const uint8_t* shared_secret, uint8_t* dest,
                     const uint8_t* src, int src_len) {
  (void)shared_secret;
  (void)dest;
  (void)src;
  (void)src_len;
  return 0;
}
#endif

size_t base64_encode(const uint8_t* data, size_t len, char* out,
                     size_t out_max) {
  static const char kB64[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const size_t encoded_len = 4 * ((len + 2) / 3);
  if (out_max < encoded_len + 1) {
    return 0;
  }

  size_t i = 0;
  size_t o = 0;
  while (i + 2 < len) {
    const uint32_t triple =
        (static_cast<uint32_t>(data[i]) << 16) |
        (static_cast<uint32_t>(data[i + 1]) << 8) | data[i + 2];
    out[o++] = kB64[(triple >> 18) & 0x3F];
    out[o++] = kB64[(triple >> 12) & 0x3F];
    out[o++] = kB64[(triple >> 6) & 0x3F];
    out[o++] = kB64[triple & 0x3F];
    i += 3;
  }

  if (i < len) {
    const uint32_t triple =
        (static_cast<uint32_t>(data[i]) << 16) |
        ((i + 1 < len) ? (static_cast<uint32_t>(data[i + 1]) << 8) : 0);
    out[o++] = kB64[(triple >> 18) & 0x3F];
    out[o++] = kB64[(triple >> 12) & 0x3F];
    out[o++] = (i + 1 < len) ? kB64[(triple >> 6) & 0x3F] : '=';
    out[o++] = '=';
  }

  out[o] = '\0';
  return o;
}

}  // namespace meshcore_crypto
