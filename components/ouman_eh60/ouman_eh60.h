#pragma once

#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/uart/uart.h"

#include "ouman_parse.h"

namespace esphome {
namespace ouman_eh60 {

/// Stands in for the Ouman EH-60's GSM modem (GSM 07.07 / 07.05 AT commands, text-mode SMS) and
/// turns the EH-60's messages into entities. Messages for the EH-60 are queued and handed to it
/// one at a time, when it has been quiet for a while.
class OumanEH60 : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  // configuration
  void set_device_id(const std::string &s) { this->device_id_ = s; }
  void set_service_code(const std::string &s) { this->service_code_ = s; }
  void set_sender(const std::string &s) { this->sender_ = s; }
  void set_smsc(const std::string &s) { this->smsc_ = s; }
  void set_time(time::RealTimeClock *t) { this->time_ = t; }
  void set_poll_interval(uint32_t ms) { this->poll_interval_ = ms; }
  void set_settings_interval(uint32_t ms) { this->settings_interval_ = ms; }
  void set_clock_sync(bool on) { this->clock_sync_ = on; }
  void set_temperature_sensor(int channel, sensor::Sensor *s) { this->temperature_[channel] = s; }
  /// Channel 1 (home/away switch) is ON at home; channels 2-9 are ON/OFF inputs.
  void set_channel_sensor(int channel, binary_sensor::BinarySensor *s) { this->channel_[channel] = s; }
  void set_connected_sensor(binary_sensor::BinarySensor *s) { this->connected_ = s; }
  /// On while the burglar alarm is armed: the bypass (M2 Ohisulkija) is OFF.
  void set_armed_sensor(binary_sensor::BinarySensor *s) { this->armed_ = s; }
  void set_last_message_sensor(text_sensor::TextSensor *s) { this->last_message_ = s; }
  void set_last_command_sensor(text_sensor::TextSensor *s) { this->last_command_ = s; }
  void set_last_alarm_sensor(text_sensor::TextSensor *s) { this->last_alarm_ = s; }
  void add_on_message_callback(std::function<void(std::string, std::string)> &&cb) {
    this->message_callback_.add(std::move(cb));
  }
  void add_on_alarm_callback(std::function<void(std::string, std::string, std::string)> &&cb) {
    this->alarm_callback_.add(std::move(cb));
  }
  /// Called whenever home/away, a setpoint or a temperature changes (for the climate and switch).
  void add_on_state_callback(std::function<void()> &&cb) { this->state_callback_.add(std::move(cb)); }

  // actions
  /// Queue a text message for the EH-60, as if it came from `sender`. It replies to that number.
  void send_message(const std::string &utf8_text);
  void request_measurements();  // <id> MITTAUKSET
  void request_settings();      // <id> <code> ASETUSARVOT TERMO and JÄÄTV
  void sync_clock();            // <id> KELLONAIKA: <now>
  void set_home(bool home);     // <id> KOTONA / <id> POISSA
  /// Change the thermostat setpoint for home (true) or away (false). False if the current
  /// setpoints are not known yet: the EH-60 takes all three values in one message.
  bool set_setpoint(bool for_home, float celsius);
  /// Change the frost alarm limit (JÄÄTV ALARAJAHÄL). False if the settings are not known yet.
  bool set_frost_limit(float celsius);
  /// Arm the burglar alarm (<id> MURTO). The EH-60 cannot be disarmed by message: only on site.
  void arm();
  /// Acknowledge an alarm by sending its message back. False if the alarm is not known.
  bool acknowledge_alarm(const std::string &alarm_id);
  /// Installation aid: sends a marker that comes straight back when DB9 pins 2 and 3 are bridged.
  void loopback_test();

  // state
  std::optional<bool> home() const { return this->home_; }
  std::optional<float> temperature(int channel) const { return this->temperatures_[channel]; }
  std::optional<float> setpoint(bool for_home) const { return for_home ? this->home_setpoint_ : this->away_setpoint_; }
  std::optional<float> frost_limit() const { return this->frost_limit_; }
  /// millis() of the last thing heard from the EH-60 (0 = nothing yet).
  uint32_t last_activity() const { return this->last_rx_; }

 protected:
  struct Message {
    int index;
    bool read;
    std::string text;  // in the EH-60's character set
    std::string time;  // "yy/MM/dd,hh:mm:ss+zz"
  };
  struct KnownAlarm {
    std::string id;
    std::string message;  // UTF-8, as the EH-60 sent it: sending it back acknowledges the alarm
    uint32_t reported{0};
  };

  // modem emulation
  void handle_line_(const std::string &line);
  void finish_sms_(bool send);
  void deliver_(const std::string &utf8_text);
  void send_(const std::string &s);
  std::string timestamp_();
  std::string to_utf8_(const std::string &raw) const;
  std::string from_utf8_(const std::string &utf8) const;
  std::string list_entry_(const Message &m, bool cmgr);
  int new_message_mode_() const;

  // what the EH-60 says
  void process_message_(const std::string &utf8);
  bool remember_alarm_(const std::string &id, const std::string &message);
  void update_connected_();
  void check_clock_sync_();
  std::string clock_message_();

  // configuration
  std::string device_id_{"EH01"};
  std::string service_code_{"0000"};
  std::string sender_;
  std::string smsc_;
  time::RealTimeClock *time_{nullptr};
  uint32_t poll_interval_{0};
  uint32_t settings_interval_{0};
  bool clock_sync_{false};
  sensor::Sensor *temperature_[10]{};
  binary_sensor::BinarySensor *channel_[10]{};
  binary_sensor::BinarySensor *connected_{nullptr};
  binary_sensor::BinarySensor *armed_{nullptr};
  text_sensor::TextSensor *last_message_{nullptr};
  text_sensor::TextSensor *last_command_{nullptr};
  text_sensor::TextSensor *last_alarm_{nullptr};
  CallbackManager<void(std::string, std::string)> message_callback_;
  CallbackManager<void(std::string, std::string, std::string)> alarm_callback_;
  CallbackManager<void()> state_callback_;

  // modem state. The EH-60 sets new-message indications (CNMI) to 2,2 before every message it
  // sends; starting there means it hears from us even when this device restarted since.
  std::string line_;
  bool echo_{true};
  bool text_mode_{true};
  std::string charset_{"GSM"};
  std::string cnmi_{"2,2,0,0,0"};
  bool in_sms_{false};
  std::string sms_to_;
  std::string sms_body_;
  uint32_t sms_started_{0};
  int msg_ref_{0};
  std::vector<Message> inbox_;
  std::deque<std::string> outbox_;
  uint32_t last_rx_{0};    // last command line or message byte from the EH-60
  uint32_t last_byte_{0};  // last byte of any kind, for idle detection
  uint32_t last_delivery_{0};
  uint32_t loopback_sent_{0};

  // EH-60 state
  std::optional<bool> home_;
  std::optional<float> temperatures_[10];
  std::optional<float> home_setpoint_;
  std::optional<float> away_setpoint_;
  std::optional<float> hysteresis_;
  std::optional<float> frost_limit_;
  std::optional<float> frost_delay_;
  std::vector<KnownAlarm> alarms_;
  int clock_synced_day_{-1};
};

class MessageTrigger : public Trigger<std::string, std::string> {
 public:
  explicit MessageTrigger(OumanEH60 *parent) {
    parent->add_on_message_callback([this](std::string number, std::string message) { this->trigger(number, message); });
  }
};

class AlarmTrigger : public Trigger<std::string, std::string, std::string> {
 public:
  explicit AlarmTrigger(OumanEH60 *parent) {
    parent->add_on_alarm_callback(
        [this](std::string id, std::string message, std::string summary) { this->trigger(id, message, summary); });
  }
};

template<typename... Ts> class SendMessageAction : public Action<Ts...>, public Parented<OumanEH60> {
 public:
  TEMPLATABLE_VALUE(std::string, message)
  void play(const Ts &...x) override { this->parent_->send_message(this->message_.value(x...)); }
};

template<typename... Ts> class AcknowledgeAlarmAction : public Action<Ts...>, public Parented<OumanEH60> {
 public:
  TEMPLATABLE_VALUE(std::string, alarm_id)
  void play(const Ts &...x) override { this->parent_->acknowledge_alarm(this->alarm_id_.value(x...)); }
};

template<typename... Ts> class RefreshAction : public Action<Ts...>, public Parented<OumanEH60> {
 public:
  void play(const Ts &...x) override {
    this->parent_->request_measurements();
    this->parent_->request_settings();
  }
};

template<typename... Ts> class ArmAction : public Action<Ts...>, public Parented<OumanEH60> {
 public:
  void play(const Ts &...x) override { this->parent_->arm(); }
};

template<typename... Ts> class SyncClockAction : public Action<Ts...>, public Parented<OumanEH60> {
 public:
  void play(const Ts &...x) override { this->parent_->sync_clock(); }
};

template<typename... Ts> class LoopbackTestAction : public Action<Ts...>, public Parented<OumanEH60> {
 public:
  void play(const Ts &...x) override { this->parent_->loopback_test(); }
};

}  // namespace ouman_eh60
}  // namespace esphome
