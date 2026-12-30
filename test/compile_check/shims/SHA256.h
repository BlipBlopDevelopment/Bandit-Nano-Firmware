#pragma once
#include <stdint.h>
#include <stddef.h>
struct SHA256 {
  void reset() {}
  void update(const void*, size_t) {}
  void finalize(void*, size_t) {}
};
