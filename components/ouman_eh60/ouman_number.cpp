#include "ouman_number.h"

#ifdef USE_NUMBER

#include "esphome/core/log.h"

namespace esphome {
namespace ouman_eh60 {

static const char *const TAG = "ouman_eh60.number";

void OumanFrostLimitNumber::setup() {
  this->parent_->add_on_state_callback([this]() {
    const std::optional<float> limit = this->parent_->frost_limit();
    if (limit.has_value())
      this->publish_state(*limit);
  });
}

void OumanFrostLimitNumber::dump_config() { LOG_NUMBER("", "Ouman EH-60 frost alarm limit", this); }

void OumanFrostLimitNumber::control(float value) {
  if (this->parent_->set_frost_limit(value))
    this->publish_state(value);
}

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_NUMBER
