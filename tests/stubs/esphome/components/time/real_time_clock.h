#pragma once
#include <ctime>
#include <cstdint>
namespace esphome {
struct ESPTime {
  int year{2026}, month{12}, day_of_month{19}, hour{23}, minute{45}, second{7}, day_of_year{353};
  time_t timestamp{0};
  bool is_valid() const { return year > 2000; }
  static int timezone_offset() { return 7200; }
  static ESPTime from_epoch_local(time_t e) { struct tm t; gmtime_r(&e, &t); ESPTime r; r.year = t.tm_year + 1900; r.month = t.tm_mon + 1;
    r.day_of_month = t.tm_mday; r.hour = t.tm_hour; r.minute = t.tm_min; r.second = t.tm_sec; r.day_of_year = t.tm_yday + 1; r.timestamp = e; return r; }
};
namespace time { class RealTimeClock { public: time_t now_epoch{0}; ESPTime now() { if (now_epoch) return ESPTime::from_epoch_local(now_epoch); return ESPTime(); } }; } }
