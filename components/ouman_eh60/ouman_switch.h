#pragma once

#include "esphome/core/defines.h"
#ifdef USE_SWITCH

#include "esphome/components/switch/switch.h"
#include "ouman_eh60.h"

namespace esphome {
namespace ouman_eh60 {

/// The EH-60's home/away state (M1): on = KOTONA (home), off = POISSA (away).
class OumanHomeSwitch : public switch_::Switch, public Component, public Parented<OumanEH60> {
 public:
  void setup() override {
    this->parent_->add_on_state_callback([this]() {
      const std::optional<bool> home = this->parent_->home();
      if (home.has_value())
        this->publish_state(*home);
    });
  }
  void dump_config() override;

 protected:
  void write_state(bool state) override {
    this->parent_->set_home(state);
    this->publish_state(state);
  }
};

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_SWITCH
