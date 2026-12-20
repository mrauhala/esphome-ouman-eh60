#include "ouman_climate.h"

#ifdef USE_CLIMATE

#include <cmath>

#include "esphome/core/log.h"

namespace esphome {
namespace ouman_eh60 {

static const char *const TAG = "ouman_eh60.climate";

void OumanClimate::setup() {
  this->mode = climate::CLIMATE_MODE_HEAT;
  this->parent_->add_on_state_callback([this]() { this->refresh_(); });
  this->refresh_();
}

void OumanClimate::dump_config() {
  LOG_CLIMATE("", "Ouman EH-60 thermostat", this);
  ESP_LOGCONFIG(TAG, "  Room temperature from M%d", this->temperature_channel_);
}

climate::ClimateTraits OumanClimate::traits() {
  climate::ClimateTraits t;
  t.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE);
  t.set_supported_modes({climate::CLIMATE_MODE_HEAT});  // the default set has OFF, which the EH-60 lacks
  t.add_supported_preset(climate::CLIMATE_PRESET_HOME);
  t.add_supported_preset(climate::CLIMATE_PRESET_AWAY);
  t.set_visual_min_temperature(5.0f);
  t.set_visual_max_temperature(30.0f);
  t.set_visual_target_temperature_step(0.5f);
  t.set_visual_current_temperature_step(0.1f);
  return t;
}

void OumanClimate::control(const climate::ClimateCall &call) {
  const std::optional<bool> known = this->parent_->home();
  bool home = !known.has_value() || *known;
  if (call.get_preset().has_value()) {
    home = *call.get_preset() != climate::CLIMATE_PRESET_AWAY;
    if (!known.has_value() || *known != home)
      this->parent_->set_home(home);
  }
  if (call.get_target_temperature().has_value())
    this->parent_->set_setpoint(home, *call.get_target_temperature());
  this->refresh_();
}

void OumanClimate::refresh_() {
  const std::optional<bool> home = this->parent_->home();
  if (home.has_value())
    this->preset = *home ? climate::CLIMATE_PRESET_HOME : climate::CLIMATE_PRESET_AWAY;
  const std::optional<float> target = this->parent_->setpoint(!home.has_value() || *home);
  this->target_temperature = target.has_value() ? *target : NAN;
  const std::optional<float> room = this->parent_->temperature(this->temperature_channel_);
  this->current_temperature = room.has_value() ? *room : NAN;
  this->publish_state();
}

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_CLIMATE
