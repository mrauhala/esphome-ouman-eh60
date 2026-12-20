#include "ouman_switch.h"

#ifdef USE_SWITCH

#include "esphome/core/log.h"

namespace esphome {
namespace ouman_eh60 {

static const char *const TAG = "ouman_eh60.switch";

void OumanHomeSwitch::dump_config() { LOG_SWITCH("", "Ouman EH-60 home/away", this); }

}  // namespace ouman_eh60
}  // namespace esphome

#endif  // USE_SWITCH
