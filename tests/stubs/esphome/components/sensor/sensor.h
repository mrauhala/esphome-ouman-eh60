#pragma once
#include <string>
namespace esphome { namespace sensor { class Sensor { public: float state{-999}; int n{0};
  std::string get_name() const { return "s"; } void publish_state(float s) { state = s; n++; } }; } }
