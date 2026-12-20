#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <functional>
#include <map>
namespace esphome {
inline uint32_t &fake_ms() { static uint32_t m = 1000; return m; }
inline uint32_t millis() { return fake_ms(); }
namespace setup_priority { const float DATA = 600; }
class Component { public:
  std::map<std::string, std::function<void()>> timers;
  virtual void setup() {} virtual void loop() {} virtual void dump_config() {} virtual float get_setup_priority() const { return 0; }
  void set_interval(const char *n, uint32_t, std::function<void()> &&f) { timers[n] = std::move(f); }
  void set_timeout(const char *n, uint32_t, std::function<void()> &&f) { timers[n] = std::move(f); } };
}
#define YESNO(b) ((b) ? "YES" : "NO")
