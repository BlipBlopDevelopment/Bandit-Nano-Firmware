#pragma once
#include <stdint.h>
#include <stddef.h>
namespace fs {
  struct File {
    operator bool() const { return false; }
    size_t read(uint8_t*, size_t) { return 0; }
    size_t write(const uint8_t*, size_t) { return 0; }
    void close() {}
  };
  struct FS {
    bool mkdir(const char*) { return true; }
    bool exists(const char*) { return false; }
    bool remove(const char*) { return true; }
    File open(const char*, const char* = "r") { return File{}; }
  };
}
using File = fs::File;
using FS = fs::FS;
#define FILESYSTEM fs::FS
