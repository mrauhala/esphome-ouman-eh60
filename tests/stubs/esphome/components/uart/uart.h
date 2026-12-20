#pragma once
#include <string>
#include <cstdint>
namespace esphome { namespace uart {
class UARTDevice { public:
  std::string rx, tx;
  bool available() { return !rx.empty(); }
  bool read_byte(uint8_t *c) { if (rx.empty()) return false; *c = (uint8_t) rx[0]; rx.erase(0, 1); return true; }
  void write_byte(uint8_t c) { tx += (char) c; }
  void write_array(const uint8_t *d, size_t n) { tx.append((const char *) d, n); } };
} }
