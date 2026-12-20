#include "ouman_eh60.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "esphome/core/log.h"

namespace esphome {
namespace ouman_eh60 {

static const char *const TAG = "ouman_eh60";
static const size_t MAX_LINE = 600;
static const int MAX_MESSAGES = 20;
static const uint32_t SMS_BODY_TIMEOUT_MS = 120000;
static const char *const LOOPBACK_MARK = "OUMAN-LOOPBACK";
static const uint32_t LOOPBACK_WAIT_MS = 1500;
// A message is handed to the EH-60 only after it has been quiet for IDLE_MS, and no sooner than
// DELIVERY_GAP_MS after the previous one, so it never lands in the middle of a reply.
static const uint32_t IDLE_MS = 2500;
static const uint32_t DELIVERY_GAP_MS = 5000;
static const size_t MAX_OUTBOX = 16;
static const size_t MAX_ALARMS = 20;
// The EH-60 sends one alarm to several numbers in a row: report it once.
static const uint32_t DUPLICATE_ALARM_MS = 120000;
// Stands for "the current time" in the outbox: filled in when the message is handed over.
static const char *const CLOCK_PLACEHOLDER = "\x01clock";
static const size_t MAX_STATE_LENGTH = 255;  // longest text sensor state Home Assistant keeps

// The letters Finnish texts need, in the GSM 03.38 default alphabet and in ISO-8859-1.
struct CharMap {
  uint8_t gsm;
  uint8_t latin1;
  const char *utf8;
};
static const CharMap CHARS[] = {
    {0x7B, 0xE4, "\xC3\xA4"},  // ä
    {0x7C, 0xF6, "\xC3\xB6"},  // ö
    {0x5B, 0xC4, "\xC3\x84"},  // Ä
    {0x5C, 0xD6, "\xC3\x96"},  // Ö
    {0x0F, 0xE5, "\xC3\xA5"},  // å
    {0x0E, 0xC5, "\xC3\x85"},  // Å
    {0x7E, 0xFC, "\xC3\xBC"},  // ü
    {0x5E, 0xDC, "\xC3\x9C"},  // Ü
};

static std::string printable(const std::string &s) {
  std::string o;
  for (unsigned char c : s) {
    if (c == '\r') {
      o += "\\r";
    } else if (c == '\n') {
      o += "\\n";
    } else if (c < 0x20 || c >= 0x7F) {
      char b[6];
      snprintf(b, sizeof(b), "\\x%02X", c);
      o += b;
    } else {
      o += static_cast<char>(c);
    }
  }
  return o;
}

static std::string upper(std::string s) {
  for (auto &c : s)
    c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
  return s;
}

// Comma-separated arguments, quotes removed ("a",1 -> [a, 1]).
static std::vector<std::string> split_args(const std::string &s) {
  std::vector<std::string> out;
  std::string cur;
  bool quoted = false;
  for (char c : s) {
    if (c == '"') {
      quoted = !quoted;
    } else if (c == ',' && !quoted) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

void OumanEH60::setup() {
  // Intervals also run once a few seconds after start.
  if (this->poll_interval_ > 0)
    this->set_interval("poll", this->poll_interval_, [this]() { this->request_measurements(); });
  if (this->settings_interval_ > 0)
    this->set_interval("settings", this->settings_interval_, [this]() { this->request_settings(); });
  this->set_interval("status", 30000, [this]() {
    this->update_connected_();
    this->check_clock_sync_();
  });
}

void OumanEH60::dump_config() {
  ESP_LOGCONFIG(TAG, "Ouman EH-60 modem emulator:");
  ESP_LOGCONFIG(TAG, "  Sender for messages to the EH-60: %s", this->sender_.c_str());
  ESP_LOGCONFIG(TAG, "  SMS centre reported: %s", this->smsc_.c_str());
  ESP_LOGCONFIG(TAG, "  EH-60 device id: %s", this->device_id_.c_str());
  ESP_LOGCONFIG(TAG, "  Poll interval: %u s, settings interval: %u s, clock sync: %s", this->poll_interval_ / 1000,
                this->settings_interval_ / 1000, YESNO(this->clock_sync_ && this->time_ != nullptr));
  for (int ch = 1; ch <= 9; ch++) {
    if (this->temperature_[ch] != nullptr)
      ESP_LOGCONFIG(TAG, "  Temperature M%d: %s", ch, this->temperature_[ch]->get_name().c_str());
    if (this->channel_[ch] != nullptr)
      ESP_LOGCONFIG(TAG, "  Channel M%d: %s", ch, this->channel_[ch]->get_name().c_str());
  }
  LOG_TEXT_SENSOR("  ", "Last message", this->last_message_);
  LOG_TEXT_SENSOR("  ", "Last command", this->last_command_);
  LOG_TEXT_SENSOR("  ", "Last alarm", this->last_alarm_);
}

void OumanEH60::loop() {
  uint8_t c;
  while (this->available() && this->read_byte(&c)) {
    this->last_byte_ = millis();
    if (this->in_sms_) {
      this->last_rx_ = millis();
      if (c == 0x1A) {  // Ctrl-Z: send
        this->finish_sms_(true);
      } else if (c == 0x1B) {  // Esc: cancel
        this->finish_sms_(false);
      } else if (c == '\r') {  // a line break inside the message: new prompt
        this->sms_body_ += '\n';
        this->send_("\r\n> ");
      } else if (c != '\n') {
        this->sms_body_ += static_cast<char>(c);
        if (this->echo_)
          this->write_byte(c);
      }
      continue;
    }
    if (c == '\r' || c == '\n') {
      if (!this->line_.empty()) {
        std::string line;
        line.swap(this->line_);
        this->handle_line_(line);
      }
      continue;
    }
    if (c == 0x08) {  // backspace
      if (!this->line_.empty())
        this->line_.pop_back();
      continue;
    }
    if (c < 0x20 || c >= 0x7F)  // line noise: command lines are printable ASCII
      continue;
    if (this->line_.size() >= MAX_LINE)  // no line end in sight: garbage, start over
      this->line_.clear();
    this->line_ += static_cast<char>(c);
  }
  const uint32_t now = millis();
  if (!this->line_.empty() && now - this->last_byte_ > IDLE_MS)  // a line that never ended
    this->line_.clear();
  if (!this->outbox_.empty() && !this->in_sms_ && this->loopback_sent_ == 0 && now - this->last_byte_ > IDLE_MS &&
      (this->last_delivery_ == 0 || now - this->last_delivery_ > DELIVERY_GAP_MS)) {
    std::string text = this->outbox_.front();
    this->outbox_.pop_front();
    this->last_delivery_ = now;
    if (text == CLOCK_PLACEHOLDER)
      text = this->clock_message_();
    if (!text.empty())
      this->deliver_(text);
  }
  if (this->loopback_sent_ != 0 && millis() - this->loopback_sent_ > LOOPBACK_WAIT_MS) {
    ESP_LOGW(TAG, "Loopback test: nothing came back");
    if (this->last_command_ != nullptr)
      this->last_command_->publish_state("Silmukkatesti: ei paluuta");
    this->loopback_sent_ = 0;
  }
  if (this->in_sms_ && millis() - this->sms_started_ > SMS_BODY_TIMEOUT_MS) {
    ESP_LOGW(TAG, "SMS to %s never ended with Ctrl-Z, dropped: %s", this->sms_to_.c_str(),
             printable(this->sms_body_).c_str());
    this->in_sms_ = false;
    this->sms_body_.clear();
  }
}

void OumanEH60::send_(const std::string &s) {
  this->write_array(reinterpret_cast<const uint8_t *>(s.data()), s.size());
  ESP_LOGV(TAG, ">> %s", printable(s).c_str());
}

void OumanEH60::loopback_test() {
  this->line_.clear();
  this->loopback_sent_ = millis() != 0 ? millis() : 1;  // 0 means no test running
  ESP_LOGI(TAG, "Loopback test: sending %s", LOOPBACK_MARK);
  this->send_(std::string("\r") + LOOPBACK_MARK + "\r");
}

void OumanEH60::handle_line_(const std::string &raw) {
  if (this->loopback_sent_ != 0) {  // nothing is echoed or answered while the test runs
    if (raw.find(LOOPBACK_MARK) != std::string::npos) {
      ESP_LOGI(TAG, "Loopback test OK: came back after %u ms", (unsigned) (millis() - this->loopback_sent_));
      if (this->last_command_ != nullptr)
        this->last_command_->publish_state("Silmukkatesti OK");
      this->loopback_sent_ = 0;
    }
    return;
  }
  this->last_rx_ = millis();
  ESP_LOGV(TAG, "<< %s", printable(raw).c_str());
  if (this->last_command_ != nullptr)
    this->last_command_->publish_state(printable(raw));
  if (this->echo_)
    this->send_(raw + "\r");

  const std::string up = upper(raw);
  const size_t at = up.find("AT");
  if (at == std::string::npos) {
    ESP_LOGW(TAG, "Not an AT command, ignored: %s", printable(raw).c_str());
    return;
  }
  const std::string cmd = raw.substr(at + 2);  // original case, for arguments
  const std::string u = up.substr(at + 2);
  std::string resp;  // information responses, each "\r\n...\r\n"
  std::string err;
  auto info = [&resp](const std::string &s) { resp += "\r\n" + s + "\r\n"; };

  size_t i = 0;
  while (i < u.size() && err.empty()) {
    const char ch = u[i];
    if (ch == ';' || ch == ' ') {
      i++;
      continue;
    }
    if (ch == '+' || ch == '^' || ch == '%' || ch == '$' || ch == '*' || ch == '#') {
      // extended command: name, then "?", "=?" or "=args" up to ';' outside quotes
      size_t j = i + 1;
      while (j < u.size() && (isalnum(static_cast<unsigned char>(u[j])) || u[j] == '_'))
        j++;
      const std::string name = u.substr(i, j - i);
      size_t k = j;
      bool quoted = false;
      while (k < u.size() && (quoted || u[k] != ';')) {
        if (u[k] == '"')
          quoted = !quoted;
        k++;
      }
      const std::string tail = cmd.substr(j, k - j);
      i = k;
      const bool test = tail.size() >= 2 && tail[0] == '=' && tail[1] == '?';
      const bool query = !tail.empty() && tail[0] == '?';
      const std::string args = (!tail.empty() && tail[0] == '=' && !test) ? tail.substr(1) : "";
      if (test)
        continue;

      if (name == "+CMGS") {  // start of an outgoing SMS: prompt and collect until Ctrl-Z
        auto a = split_args(args);
        this->sms_to_ = a.empty() ? "" : a[0];
        this->sms_body_.clear();
        this->in_sms_ = true;
        this->sms_started_ = millis();
        this->send_("\r\n> ");
        return;
      } else if (name == "+CSMS") {  // phase 2+ SMS services: everything supported
        info(query ? "+CSMS: 1,1,1,1" : "+CSMS: 1,1,1");
      } else if (name == "+CNMA") {  // acknowledges a +CMT we delivered: nothing to do
      } else if (name == "+CPIN") {
        if (query)
          info("+CPIN: READY");
      } else if (name == "+CSQ") {
        info("+CSQ: 24,99");
      } else if (name == "+CREG" || name == "+CGREG") {
        if (query)
          info(name + ": 0,1");
      } else if (name == "+COPS") {
        if (query)
          info("+COPS: 0,0,\"FI DNA\"");
      } else if (name == "+CMGF") {
        if (query) {
          info(std::string("+CMGF: ") + (this->text_mode_ ? "1" : "0"));
        } else {
          this->text_mode_ = args != "0";
          if (!this->text_mode_)
            ESP_LOGW(TAG, "EH-60 chose PDU mode: message bodies will be hex PDUs");
        }
      } else if (name == "+CSCS") {
        if (query) {
          info("+CSCS: \"" + this->charset_ + "\"");
        } else {
          auto a = split_args(args);
          if (!a.empty() && !a[0].empty())
            this->charset_ = upper(a[0]);
        }
      } else if (name == "+CSCA") {
        if (query) {
          info("+CSCA: \"" + this->smsc_ + "\",145");
        } else {
          auto a = split_args(args);
          if (!a.empty() && !a[0].empty())
            this->smsc_ = a[0];
        }
      } else if (name == "+CNMI") {
        if (query)
          info("+CNMI: " + this->cnmi_);
        else
          this->cnmi_ = args;
      } else if (name == "+CPMS") {
        char b[80];
        const int n = this->inbox_.size();
        if (query) {
          snprintf(b, sizeof(b), "+CPMS: \"SM\",%d,%d,\"SM\",%d,%d,\"SM\",%d,%d", n, MAX_MESSAGES, n, MAX_MESSAGES, n,
                   MAX_MESSAGES);
        } else {
          snprintf(b, sizeof(b), "+CPMS: %d,%d,%d,%d,%d,%d", n, MAX_MESSAGES, n, MAX_MESSAGES, n, MAX_MESSAGES);
        }
        info(b);
      } else if (name == "+CMGR") {
        const int idx = atoi(args.c_str());
        bool found = false;
        for (auto &m : this->inbox_) {
          if (m.index == idx) {
            resp += this->list_entry_(m, true);
            m.read = true;
            found = true;
            break;
          }
        }
        if (!found)
          err = "+CMS ERROR: 321";  // invalid memory index
      } else if (name == "+CMGL") {
        auto a = split_args(args);
        const std::string st = (a.empty() || a[0].empty()) ? "REC UNREAD" : upper(a[0]);
        for (auto &m : this->inbox_) {
          const bool want = st == "ALL" || st == "4" || ((st == "REC UNREAD" || st == "0") && !m.read) ||
                            ((st == "REC READ" || st == "1") && m.read);
          if (want) {
            resp += this->list_entry_(m, false);
            m.read = true;
          }
        }
      } else if (name == "+CMGD") {
        auto a = split_args(args);
        const int idx = a.empty() ? 0 : atoi(a[0].c_str());
        const int flag = a.size() > 1 ? atoi(a[1].c_str()) : 0;
        for (auto it = this->inbox_.begin(); it != this->inbox_.end();) {
          const bool del = flag == 4 || (flag == 0 && it->index == idx) || (flag >= 1 && flag <= 3 && it->read);
          if (del)
            it = this->inbox_.erase(it);
          else
            ++it;
        }
      } else if (name == "+CGMI") {
        info("WAVECOM MODEM");
      } else if (name == "+CGMM") {
        info("MULTIBAND  900E  1800");
      } else if (name == "+CGMR") {
        info("ESPHome ouman_eh60");
      } else if (name == "+CGSN") {
        info("350000000000000");
      } else if (name == "+CIMI") {
        info("244120000000000");
      } else if (name == "+CCLK") {
        if (query)
          info("+CCLK: \"" + this->timestamp_() + "\"");
      } else if (name == "+CBC") {
        info("+CBC: 0,100");
      } else {
        ESP_LOGW(TAG, "Unknown command %s%s%s%s, answered OK", name.c_str(), query ? "?" : "", args.empty() ? "" : "=",
                 args.c_str());
      }
      continue;
    }
    if (ch == '&') {  // &F, &W, &D2 ...
      i += 2;
      while (i < u.size() && isdigit(static_cast<unsigned char>(u[i])))
        i++;
      continue;
    }
    // basic command: a letter and an optional number
    const size_t start = i;
    i++;
    std::string num;
    while (i < u.size() && isdigit(static_cast<unsigned char>(u[i])))
      num += u[i++];
    switch (ch) {
      case 'E':
        this->echo_ = num != "0";
        break;
      case 'Z':
        this->echo_ = true;
        break;
      case 'I':
        info("Fargo Maestro 20 (ESPHome emulation)");
        break;
      case 'D':
        ESP_LOGW(TAG, "EH-60 tried to call (AT%s): answered NO CARRIER", cmd.substr(start).c_str());
        this->send_("\r\nNO CARRIER\r\n");
        return;
      case 'S':
        if (i < u.size() && u[i] == '?') {
          i++;
          info("000");
        } else if (i < u.size() && u[i] == '=') {
          i++;
          while (i < u.size() && isdigit(static_cast<unsigned char>(u[i])))
            i++;
        }
        break;
      default:  // V, Q, X, H, A, L, M ...
        break;
    }
  }
  if (!err.empty()) {
    this->send_("\r\n" + err + "\r\n");
    return;
  }
  this->send_(resp + "\r\nOK\r\n");
}

std::string OumanEH60::list_entry_(const Message &m, bool cmgr) {
  const char *st = m.read ? "REC READ" : "REC UNREAD";
  char head[48];
  if (cmgr)
    snprintf(head, sizeof(head), "+CMGR: \"%s\",", st);
  else
    snprintf(head, sizeof(head), "+CMGL: %d,\"%s\",", m.index, st);
  return "\r\n" + std::string(head) + "\"" + this->sender_ + "\",,\"" + m.time + "\"\r\n" + m.text + "\r\n";
}

int OumanEH60::new_message_mode_() const {
  // AT+CNMI=<mode>,<mt>,...: mt 1 = store and announce with +CMTI, 2 = deliver with +CMT
  auto a = split_args(this->cnmi_);
  return a.size() > 1 ? atoi(a[1].c_str()) : 0;
}

void OumanEH60::deliver_(const std::string &utf8_text) {
  if (!this->text_mode_) {
    ESP_LOGE(TAG, "EH-60 is in PDU mode; handing it text messages is not supported");
    return;
  }
  int idx = 1;
  for (; idx <= MAX_MESSAGES; idx++) {
    bool used = false;
    for (auto &m : this->inbox_)
      used |= m.index == idx;
    if (!used)
      break;
  }
  if (idx > MAX_MESSAGES) {  // full: drop the oldest
    idx = this->inbox_.front().index;
    this->inbox_.erase(this->inbox_.begin());
  }
  Message m{idx, false, this->from_utf8_(utf8_text), this->timestamp_()};
  ESP_LOGI(TAG, "SMS to the EH-60 (slot %d): %s", idx, utf8_text.c_str());
  const int mt = this->new_message_mode_();
  if (mt == 2 || mt == 3) {
    this->send_("\r\n+CMT: \"" + this->sender_ + "\",,\"" + m.time + "\"\r\n" + m.text + "\r\n");
    return;
  }
  this->inbox_.push_back(m);
  if (mt == 1) {
    char b[32];
    snprintf(b, sizeof(b), "\r\n+CMTI: \"SM\",%d\r\n", idx);
    this->send_(b);
  }
}

void OumanEH60::finish_sms_(bool send) {
  this->in_sms_ = false;
  if (!send) {
    ESP_LOGW(TAG, "EH-60 cancelled its SMS to %s", this->sms_to_.c_str());
    this->sms_body_.clear();
    this->send_("\r\nOK\r\n");
    return;
  }
  this->msg_ref_ = (this->msg_ref_ + 1) % 256;
  char b[40];
  snprintf(b, sizeof(b), "\r\n+CMGS: %d\r\n\r\nOK\r\n", this->msg_ref_);
  this->send_(b);
  const std::string text = this->text_mode_ ? this->to_utf8_(this->sms_body_) : this->sms_body_;
  this->sms_body_.clear();
  ESP_LOGI(TAG, "SMS from the EH-60 to %s: %s", this->sms_to_.c_str(), text.c_str());
  this->message_callback_.call(this->sms_to_, text);
  this->process_message_(text);
}

std::string OumanEH60::timestamp_() {
  if (this->time_ != nullptr) {
    ESPTime t = this->time_->now();
    if (t.is_valid()) {
      const int q = ESPTime::timezone_offset() / 900;  // quarter hours east of UTC
      char b[32];
      snprintf(b, sizeof(b), "%02d/%02d/%02d,%02d:%02d:%02d%c%02d", t.year % 100, t.month, t.day_of_month, t.hour,
               t.minute, t.second, q < 0 ? '-' : '+', abs(q));
      return b;
    }
  }
  return "70/01/01,00:00:00+00";
}

std::string OumanEH60::to_utf8_(const std::string &raw) const {
  const bool gsm = this->charset_ == "GSM";
  std::string o;
  for (unsigned char c : raw) {
    const char *mapped = nullptr;
    for (const auto &m : CHARS) {
      if ((gsm && c == m.gsm) || (c >= 0x80 && c == m.latin1)) {
        mapped = m.utf8;
        break;
      }
    }
    if (mapped != nullptr) {
      o += mapped;
    } else if (gsm && c == 0x00) {
      o += '@';
    } else if (gsm && c == 0x02) {
      o += '$';
    } else if (gsm && c == 0x11) {
      o += '_';
    } else if (c == '\n' || (c >= 0x20 && c < 0x7F)) {
      o += static_cast<char>(c);
    } else {
      char b[8];
      snprintf(b, sizeof(b), "\\x%02X", c);
      o += b;
    }
  }
  return o;
}

std::string OumanEH60::from_utf8_(const std::string &utf8) const {
  const bool gsm = this->charset_ == "GSM";
  std::string o;
  for (size_t i = 0; i < utf8.size(); i++) {
    const unsigned char c = utf8[i];
    if (c < 0x80) {
      if (gsm && c == '@')
        o += '\x00';
      else if (gsm && c == '$')
        o += '\x02';
      else if (gsm && c == '_')
        o += '\x11';
      else
        o += static_cast<char>(c);
      continue;
    }
    bool done = false;
    if (i + 1 < utf8.size()) {
      for (const auto &m : CHARS) {
        if (utf8.compare(i, 2, m.utf8) == 0) {
          o += static_cast<char>(gsm ? m.gsm : m.latin1);
          i++;
          done = true;
          break;
        }
      }
    }
    if (!done) {
      o += '?';
      while (i + 1 < utf8.size() && (static_cast<unsigned char>(utf8[i + 1]) & 0xC0) == 0x80)
        i++;  // skip the rest of an unknown UTF-8 sequence
    }
  }
  return o;
}


// ---- talking to the EH-60 ----

void OumanEH60::send_message(const std::string &utf8_text) {
  for (auto &queued : this->outbox_) {
    if (queued == utf8_text)  // the same request is already waiting
      return;
  }
  if (this->outbox_.size() >= MAX_OUTBOX) {
    ESP_LOGW(TAG, "Too many messages waiting for the EH-60, dropped: %s", utf8_text.c_str());
    return;
  }
  this->outbox_.push_back(utf8_text);
}

void OumanEH60::request_measurements() { this->send_message(this->device_id_ + " MITTAUKSET"); }

void OumanEH60::request_settings() {
  this->send_message(this->device_id_ + " " + this->service_code_ + " ASETUSARVOT TERMO");
  this->send_message(this->device_id_ + " " + this->service_code_ + " ASETUSARVOT JÄÄTV");
}

void OumanEH60::arm() {
  ESP_LOGI(TAG, "Arming the burglar alarm");
  this->send_message(this->device_id_ + " MURTO");  // confirmed with "Muutettu: MURTO: M2 Ohisulkija=ON *OFF"
}

bool OumanEH60::set_frost_limit(float celsius) {
  if (!this->frost_limit_.has_value() || !this->frost_delay_.has_value()) {
    ESP_LOGW(TAG, "Frost alarm settings not read from the EH-60 yet; asking for them, try again in a minute");
    this->request_settings();
    return false;
  }
  celsius = std::max(-50.0f, std::min(50.0f, roundf(celsius * 10.0f) / 10.0f));
  this->frost_limit_ = celsius;
  char b[120];
  // The order and spelling of the EH-60's own reply (the manual's example differs).
  snprintf(b, sizeof(b), " %s ASETUSARVOT: JÄÄTV Jäätymisvaara: HÄL.VIIVE=%.0fs ALARAJAHÄL=%.1fC",
           this->service_code_.c_str(), *this->frost_delay_, celsius);
  this->send_message(this->device_id_ + b);
  this->state_callback_.call();
  return true;
}

void OumanEH60::set_home(bool home) {
  this->send_message(this->device_id_ + (home ? " KOTONA" : " POISSA"));
  this->home_ = home;  // optimistic: the EH-60 confirms with "Muutettu: KOTONA: M1 ..."
  if (this->channel_[1] != nullptr)
    this->channel_[1]->publish_state(home);
  this->state_callback_.call();
}

bool OumanEH60::set_setpoint(bool for_home, float celsius) {
  if (!this->home_setpoint_.has_value() || !this->away_setpoint_.has_value() || !this->hysteresis_.has_value()) {
    ESP_LOGW(TAG, "Thermostat setpoints not read from the EH-60 yet; asking for them, try again in a minute");
    this->request_settings();
    return false;
  }
  celsius = std::max(0.0f, std::min(50.0f, roundf(celsius * 10.0f) / 10.0f));
  (for_home ? this->home_setpoint_ : this->away_setpoint_) = celsius;
  char b[160];
  snprintf(b, sizeof(b), " %s ASETUSARVOT: TERMO Termostaattitoiminta: PÄIVÄASARVO=%.1fC YÖASARVO=%.1fC EROALUE=%.1fC",
           this->service_code_.c_str(), *this->home_setpoint_, *this->away_setpoint_, *this->hysteresis_);
  this->send_message(this->device_id_ + b);
  this->state_callback_.call();
  return true;
}

void OumanEH60::sync_clock() {
  if (this->time_ == nullptr) {
    ESP_LOGW(TAG, "Clock sync needs time_id");
    return;
  }
  this->send_message(CLOCK_PLACEHOLDER);
}

std::string OumanEH60::clock_message_() {
  ESPTime now = this->time_->now();
  if (!now.is_valid()) {
    ESP_LOGW(TAG, "Clock sync skipped: the time is not known yet");
    return "";
  }
  // The EH-60 takes hours and minutes and starts the minute from zero seconds: round to the nearest.
  if (now.second >= 30) {
    now = ESPTime::from_epoch_local(now.timestamp + 60);
  }
  char b[40];
  snprintf(b, sizeof(b), " KELLONAIKA: %02d.%02d.%04d %02d:%02d", now.day_of_month, now.month, now.year, now.hour,
           now.minute);
  return this->device_id_ + b;
}

void OumanEH60::check_clock_sync_() {
  if (!this->clock_sync_ || this->time_ == nullptr)
    return;
  ESPTime now = this->time_->now();
  if (!now.is_valid() || this->last_rx_ == 0)
    return;
  // Once soon after start (the EH-60's clock may have stopped in the same power cut), then nightly.
  if (this->clock_synced_day_ == -1 || (now.day_of_year != this->clock_synced_day_ && now.hour == 3 && now.minute >= 30)) {
    this->clock_synced_day_ = now.day_of_year;
    ESP_LOGI(TAG, "Setting the EH-60's clock");
    this->sync_clock();
  }
}

bool OumanEH60::acknowledge_alarm(const std::string &alarm_id) {
  for (auto &a : this->alarms_) {
    if (a.id == alarm_id) {
      ESP_LOGI(TAG, "Acknowledging alarm #%s", alarm_id.c_str());
      this->send_message(a.message);
      return true;
    }
  }
  ESP_LOGW(TAG, "Alarm #%s is not known (only alarms received since start can be acknowledged by id)",
           alarm_id.c_str());
  return false;
}

// ---- what the EH-60 says ----

static std::string truncate_utf8(const std::string &s, size_t max) {
  if (s.size() <= max)
    return s;
  size_t n = max;
  while (n > 0 && (static_cast<uint8_t>(s[n]) & 0xC0) == 0x80)  // not inside a character
    n--;
  return s.substr(0, n);
}

void OumanEH60::update_connected_() {
  if (this->connected_ == nullptr)
    return;
  // Every poll gets a reply within seconds: two missed polls (or 10 min unpolled) is a broken link.
  const uint32_t limit = std::max<uint32_t>(600000, 2 * this->poll_interval_ + 60000);
  this->connected_->publish_state(this->last_rx_ != 0 && millis() - this->last_rx_ < limit);
}

bool OumanEH60::remember_alarm_(const std::string &id, const std::string &message) {
  const uint32_t now = millis();
  for (auto &a : this->alarms_) {
    if (a.id == id) {
      const bool repeat = a.reported != 0 && now - a.reported < DUPLICATE_ALARM_MS;
      a.message = message;
      if (!repeat)
        a.reported = now;
      return !repeat;
    }
  }
  if (this->alarms_.size() >= MAX_ALARMS)
    this->alarms_.erase(this->alarms_.begin());
  this->alarms_.push_back({id, message, now});
  return true;
}

void OumanEH60::process_message_(const std::string &utf8) {
  this->update_connected_();
  if (this->last_message_ != nullptr)
    this->last_message_->publish_state(truncate_utf8(utf8, MAX_STATE_LENGTH));
  const Report r = parse_report(utf8);

  if (r.alarm || r.history_entry) {
    const std::string key = r.alarm_id.empty() ? r.alarm_summary : r.alarm_id;
    if (r.history_entry) {  // can be acknowledged by sending it back, but is not news
      for (auto &a : this->alarms_) {
        if (a.id == key)
          return;
      }
      if (this->alarms_.size() >= MAX_ALARMS)
        this->alarms_.erase(this->alarms_.begin());
      this->alarms_.push_back({key, utf8, 0});
      return;
    }
    if (!this->remember_alarm_(key, utf8)) {
      ESP_LOGD(TAG, "Alarm #%s again (sent to another number), already reported", key.c_str());
      return;
    }
    ESP_LOGW(TAG, "Alarm #%s: %s", key.c_str(), r.alarm_summary.c_str());
    if (this->last_alarm_ != nullptr)
      this->last_alarm_->publish_state(truncate_utf8(r.alarm_summary, MAX_STATE_LENGTH));
    this->alarm_callback_.call(r.alarm_id, utf8, r.alarm_summary);
    return;
  }

  bool changed = false;
  if (r.home.has_value()) {
    changed |= this->home_ != r.home;
    this->home_ = r.home;
    if (this->channel_[1] != nullptr)
      this->channel_[1]->publish_state(*r.home);
  }
  if (r.on_off[2].has_value() && this->armed_ != nullptr)
    this->armed_->publish_state(!*r.on_off[2]);
  for (int ch = 2; ch <= 9; ch++) {
    if (r.on_off[ch].has_value() && this->channel_[ch] != nullptr)
      this->channel_[ch]->publish_state(*r.on_off[ch]);
    if (r.temperature[ch].has_value()) {
      const float t = *r.temperature[ch];
      const std::optional<float> v = temperature_is_valid(t) ? std::optional<float>(t) : std::nullopt;
      changed |= this->temperatures_[ch] != v;
      this->temperatures_[ch] = v;
      if (this->temperature_[ch] != nullptr)
        this->temperature_[ch]->publish_state(v.has_value() ? *v : NAN);
    }
  }
  if (r.frost_limit.has_value() || r.frost_delay.has_value()) {
    if (r.frost_limit.has_value())
      this->frost_limit_ = r.frost_limit;
    if (r.frost_delay.has_value())
      this->frost_delay_ = r.frost_delay;
    changed = true;
  }
  if (r.home_setpoint.has_value() || r.away_setpoint.has_value() || r.hysteresis.has_value()) {
    if (r.home_setpoint.has_value())
      this->home_setpoint_ = r.home_setpoint;
    if (r.away_setpoint.has_value())
      this->away_setpoint_ = r.away_setpoint;
    if (r.hysteresis.has_value())
      this->hysteresis_ = r.hysteresis;
    changed = true;
  }
  if (r.clock.has_value() && this->time_ != nullptr) {
    ESPTime now = this->time_->now();
    if (now.is_valid())
      ESP_LOGI(TAG, "EH-60 clock %s, here %02d.%02d.%04d %02d:%02d", r.clock->c_str(), now.day_of_month, now.month,
               now.year, now.hour, now.minute);
  }
  if (changed)
    this->state_callback_.call();
}

}  // namespace ouman_eh60
}  // namespace esphome
