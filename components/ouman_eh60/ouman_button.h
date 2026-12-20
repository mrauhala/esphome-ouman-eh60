#pragma once

#include "esphome/core/defines.h"
#ifdef USE_BUTTON

#include "esphome/components/button/button.h"
#include "ouman_eh60.h"

namespace esphome {
namespace ouman_eh60 {

enum ButtonType : uint8_t { BUTTON_ARM, BUTTON_REFRESH, BUTTON_SYNC_CLOCK, BUTTON_LOOPBACK_TEST };

class OumanButton : public button::Button, public Component, public Parented<OumanEH60> {
 public:
  void set_type(ButtonType type) { this->type_ = type; }
  void dump_config() override;

 protected:
  void press_action() override;
  ButtonType type_{BUTTON_REFRESH};
};

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_BUTTON
