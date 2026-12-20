#include "ouman_button.h"

#ifdef USE_BUTTON

#include "esphome/core/log.h"

namespace esphome {
namespace ouman_eh60 {

static const char *const TAG = "ouman_eh60.button";

void OumanButton::dump_config() { LOG_BUTTON("", "Ouman EH-60 button", this); }

void OumanButton::press_action() {
  switch (this->type_) {
    case BUTTON_ARM:
      this->parent_->arm();
      break;
    case BUTTON_REFRESH:
      this->parent_->request_measurements();
      this->parent_->request_settings();
      break;
    case BUTTON_SYNC_CLOCK:
      this->parent_->sync_clock();
      break;
    case BUTTON_LOOPBACK_TEST:
      this->parent_->loopback_test();
      break;
  }
}

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_BUTTON
