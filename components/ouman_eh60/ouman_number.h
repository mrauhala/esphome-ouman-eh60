#pragma once

#include "esphome/core/defines.h"
#ifdef USE_NUMBER

#include "esphome/components/number/number.h"
#include "ouman_eh60.h"

namespace esphome {
namespace ouman_eh60 {

/// The frost alarm limit (JÄÄTV ALARAJAHÄL): read from the EH-60, and changed on it when set.
class OumanFrostLimitNumber : public number::Number, public Component, public Parented<OumanEH60> {
 public:
  void setup() override;
  void dump_config() override;

 protected:
  void control(float value) override;
};

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_NUMBER
