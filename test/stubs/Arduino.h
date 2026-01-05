#pragma once

#ifndef BIN
#define BIN 2
#endif
#ifndef OCT
#define OCT 8
#endif
#ifndef DEC
#define DEC 10
#endif
#ifndef HEX
#define HEX 16
#endif

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <type_traits>

class Stream {
 public:
  virtual ~Stream() = default;
  virtual size_t write(uint8_t) { return 0; }
  virtual size_t write(const uint8_t*, size_t) { return 0; }

  size_t print(const char*) { return 0; }
  size_t println(const char* = nullptr) { return 0; }

  template <typename T,
            typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
  size_t print(T, int = DEC) {
    return 0;
  }

  template <typename T,
            typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
  size_t println(T, int = DEC) {
    return 0;
  }
};

using byte = uint8_t;
