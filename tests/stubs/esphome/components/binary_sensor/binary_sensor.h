#pragma once
#include <string>
namespace esphome { namespace binary_sensor { class BinarySensor { public: bool state{false}; int n{0};
  std::string get_name() const { return "b"; } void publish_state(bool s) { state = s; n++; } }; } }
