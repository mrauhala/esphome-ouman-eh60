#pragma once

// Parsing of the Ouman EH-60's text messages (Finnish language, the default).
// No ESPHome dependencies, so it can be unit-tested on a desktop.

#include <optional>
#include <string>

namespace esphome {
namespace ouman_eh60 {

/// What one message from the EH-60 told us. Fields stay empty when the message did not say.
struct Report {
  std::optional<bool> home;              // M1 K-P kytkimen tila: Kotona (true) / Poissa (false)
  std::optional<bool> on_off[10];        // ON/OFF channels: M2 (bypass), M3, M4, M7, M8, M9
  std::optional<float> temperature[10];  // M5, M6 in °C, as reported (-50 = open, 130 = short)
  std::optional<float> home_setpoint;    // ASETUSARVOT TERMO: PÄIVÄASARVO
  std::optional<float> away_setpoint;    // YÖASARVO
  std::optional<float> hysteresis;       // EROALUE
  std::optional<float> frost_limit;      // ASETUSARVOT JÄÄTV: ALARAJAHÄL, the frost alarm limit
  std::optional<float> frost_delay;      // HÄL.VIIVE, seconds below the limit before the alarm
  std::optional<std::string> clock;      // KELLONAIKA "dd.mm.yyyy hh:mm"

  bool alarm{false};          // an alarm (EH01 HÄLYTYS!: ...), to be acknowledged by sending it back
  bool history_entry{false};  // an entry of the alarm history (EH01 HÄLYTYKSET: ...)
  bool unacknowledged{false};  // history entry still waiting for acknowledgement
  std::string alarm_id;       // "42" from "(# 42)"
  std::string alarm_summary;  // the alarm text without the acknowledgement instructions
};

Report parse_report(const std::string &utf8);

/// "M6 Huonelämpötila=-50.0C" style temperatures: open (-50) and shorted (130) inputs mean no sensor.
inline bool temperature_is_valid(float t) { return t > -49.95f && t < 129.95f; }

}  // namespace ouman_eh60
}  // namespace esphome
