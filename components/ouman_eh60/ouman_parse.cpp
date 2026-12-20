#include "ouman_parse.h"

#include <cctype>
#include <cstdlib>

namespace esphome {
namespace ouman_eh60 {

static const char *const CONTINUES = "...jatkuu...";

static std::string trim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace(static_cast<unsigned char>(s[a])))
    a++;
  while (b > a && isspace(static_cast<unsigned char>(s[b - 1])))
    b--;
  return s.substr(a, b - a);
}

static std::string remove_all(std::string s, const std::string &what) {
  for (size_t p; (p = s.find(what)) != std::string::npos;)
    s.erase(p, what.size());
  return s;
}

static std::optional<float> to_float(const std::string &s) {
  const char *begin = s.c_str();
  char *end = nullptr;
  float v = strtof(begin, &end);
  if (end == begin)
    return std::nullopt;
  return v;
}

// "Kotona *Poissa" -> "Poissa", "*ON OFF" -> "ON"; "" when nothing is starred.
static std::string starred(const std::string &value) {
  size_t p = value.find('*');
  if (p == std::string::npos)
    return "";
  size_t e = p + 1;
  while (e < value.size() && !isspace(static_cast<unsigned char>(value[e])) && value[e] != '/')
    e++;
  return value.substr(p + 1, e - p - 1);
}

// "PÄIVÄASARVO=21.0C" style settings, separated by spaces.
static std::optional<float> setting(const std::string &msg, const std::string &key) {
  size_t p = msg.find(key + "=");
  if (p == std::string::npos)
    return std::nullopt;
  return to_float(msg.substr(p + key.size() + 1));
}

static void parse_alarm(const std::string &msg, size_t start, Report &r) {
  size_t hash = msg.find("(#");
  if (hash != std::string::npos) {
    size_t i = hash + 2;
    while (i < msg.size() && msg[i] == ' ')
      i++;
    while (i < msg.size() && isdigit(static_cast<unsigned char>(msg[i])))
      r.alarm_id += msg[i++];
  }
  std::string body = msg.substr(start);
  for (const char *cut : {" KUITTAA", " AKTIIVINEN", " POISTUNUT", " (#"}) {
    size_t c = body.find(cut);
    if (c != std::string::npos)
      body = body.substr(0, c);
  }
  r.alarm_summary = trim(remove_all(body, CONTINUES));
}

Report parse_report(const std::string &utf8) {
  Report r;
  const std::string msg = utf8;

  // Alarms and the alarm history quote measurements from the past: only their identity is used.
  size_t p;
  if ((p = msg.find("HÄLYTYS!:")) != std::string::npos) {
    r.alarm = true;
    parse_alarm(msg, p + sizeof("HÄLYTYS!:") - 1, r);
    return r;
  }
  if ((p = msg.find("HÄLYTYKSET:")) != std::string::npos) {
    r.history_entry = true;
    r.unacknowledged = msg.find("AKTIIVINEN") != std::string::npos && msg.find("KUITATTU") == std::string::npos;
    parse_alarm(msg, p + sizeof("HÄLYTYKSET:") - 1, r);
    return r;
  }

  if ((p = msg.find("KELLONAIKA:")) != std::string::npos) {
    std::string t = trim(remove_all(msg.substr(p + sizeof("KELLONAIKA:") - 1), CONTINUES));
    if (!t.empty())
      r.clock = t;
  }

  r.home_setpoint = setting(msg, "PÄIVÄASARVO");
  r.away_setpoint = setting(msg, "YÖASARVO");
  r.hysteresis = setting(msg, "EROALUE");
  if (msg.find("JÄÄTV") != std::string::npos) {  // other functions have an alarm delay too
    r.frost_limit = setting(msg, "ALARAJAHÄL");
    r.frost_delay = setting(msg, "HÄL.VIIVE");  // the manual also spells it HÄLVIIVE
    if (!r.frost_delay.has_value())
      r.frost_delay = setting(msg, "HÄLVIIVE");
  }

  // Measurement channels: "M6 Huonelämpötila=23.0C/ M7 Ovi- ja ikkunatunn.=OFF/ ..."
  for (size_t i = 0; i + 2 < msg.size(); i++) {
    if (msg[i] != 'M' || !isdigit(static_cast<unsigned char>(msg[i + 1])) || msg[i + 2] != ' ')
      continue;
    if (i > 0 && msg[i - 1] != ' ' && msg[i - 1] != '/' && msg[i - 1] != ':')
      continue;
    const int ch = msg[i + 1] - '0';
    size_t slash = msg.find('/', i);
    size_t eq = msg.find('=', i);
    if (eq == std::string::npos || (slash != std::string::npos && eq > slash))
      continue;  // "M8 Liiketunnistin" without a value
    std::string value = trim(remove_all(msg.substr(eq + 1, slash == std::string::npos ? std::string::npos : slash - eq - 1), CONTINUES));
    std::string chosen = starred(value);
    const std::string &word = chosen.empty() ? value : chosen;
    if (word == "Kotona") {
      r.home = true;
    } else if (word == "Poissa") {
      r.home = false;
    } else if (word == "ON") {
      r.on_off[ch] = true;
    } else if (word == "OFF") {
      r.on_off[ch] = false;
    } else if (!value.empty() && value.back() == 'C') {
      r.temperature[ch] = to_float(value);
    }
  }
  return r;
}

}  // namespace ouman_eh60
}  // namespace esphome
