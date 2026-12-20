#pragma once

#include "esphome/core/defines.h"
#ifdef USE_CLIMATE

#include "esphome/components/climate/climate.h"
#include "ouman_eh60.h"

namespace esphome {
namespace ouman_eh60 {

/// The EH-60's room thermostat (TERMO): presets home and away pick between its two setpoints
/// (PÄIVÄASARVO and YÖASARVO) and switch the EH-60 between KOTONA and POISSA.
class OumanClimate : public climate::Climate, public Component, public Parented<OumanEH60> {
 public:
  void setup() override;
  void dump_config() override;
  void set_temperature_channel(int channel) { this->temperature_channel_ = channel; }

 protected:
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;
  void refresh_();

  int temperature_channel_{6};
};

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_CLIMATE
