#pragma once

#include <stddef.h>
#include <stdint.h>

class Stream {
 public:
  virtual ~Stream() = default;
  virtual size_t write(const uint8_t* data, size_t size) = 0;
  virtual int available() = 0;
  virtual int read() = 0;
};
