#include "ouman_eh60.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace esphome;
using namespace esphome::ouman_eh60;
static std::string show(const std::string &s) { std::string o; for (unsigned char c : s) { if (c == '\r') o += "\\r"; else if (c == '\n') o += "\\n"; else if (c < 0x20 || c > 0x7e) { char b[6]; snprintf(b, 6, "<%02X>", c); o += b; } else o += c; } return o; }
static std::string gsm(std::string s) {  // UTF-8 -> the EH-60's GSM alphabet
  const char *from[] = {"\xC3\xA4", "\xC3\xB6", "\xC3\x84", "\xC3\x96"}; const char *to[] = {"{", "|", "[", "\\"};
  for (int i = 0; i < 4; i++) for (size_t p; (p = s.find(from[i])) != std::string::npos;) s.replace(p, 2, to[i]);
  return s; }
struct T : OumanEH60 {
  std::string io(const std::string &in) { rx = in; tx.clear(); if (!in.empty()) fake_ms() += 10; loop(); return tx; }
  // the EH-60 sends a text message
  void eh60_sends(const std::string &utf8) { io("AT+CMGS=\"+358400000000\"\r"); io(gsm(utf8) + "\x1A"); }
  // let time pass with the EH-60 quiet, return what was handed to it
  std::string idle(uint32_t ms) { fake_ms() += ms; tx.clear(); loop(); return tx; }
  size_t queued() const { return outbox_.size(); }
};
static void check(const char *name, bool ok, const std::string &detail = "") {
  std::cout << (ok ? "ok   " : "FAIL ") << name << (detail.empty() ? "" : ": ") << show(detail) << "\n"; if (!ok) std::exit(1); }
int main() {
  T m; m.set_sender("+358400000000"); m.set_smsc("+358000000000"); time::RealTimeClock clk; m.set_time(&clk); m.set_clock_sync(true);
  m.set_poll_interval(900000); m.set_settings_interval(21600000);
  sensor::Sensor room, outdoor; binary_sensor::BinarySensor home, bypass, leak, motion, power, conn; text_sensor::TextSensor last, alarm_txt;
  m.set_temperature_sensor(6, &room); m.set_temperature_sensor(5, &outdoor);
  m.set_channel_sensor(1, &home); m.set_channel_sensor(2, &bypass); m.set_channel_sensor(3, &leak); m.set_channel_sensor(8, &motion); m.set_channel_sensor(9, &power);
  binary_sensor::BinarySensor armed; m.set_armed_sensor(&armed);
  m.set_connected_sensor(&conn); m.set_last_message_sensor(&last); m.set_last_alarm_sensor(&alarm_txt);
  int alarms = 0, states = 0; std::string alarm_id, alarm_msg, alarm_sum;
  m.add_on_alarm_callback([&](std::string id, std::string msg, std::string sum) { alarms++; alarm_id = id; alarm_msg = msg; alarm_sum = sum; });
  m.add_on_state_callback([&]() { states++; });
  m.setup();

  // modem basics
  check("echo on, plain AT", m.io("AT\r") == "AT\r\r\nOK\r\n");
  check("ATE0", m.io("ATE0+CSCS=\"GSM\"\r").find("\r\nOK\r\n") != std::string::npos && m.io("AT\r") == "\r\nOK\r\n");
  check("CSMS set", m.io("AT+CSMS=1\r").find("+CSMS: 1,1,1\r\n\r\nOK") != std::string::npos, m.tx);
  check("CNMA accepted", m.io("AT+CNMA\r") == "\r\nOK\r\n", m.tx);
  check("CNMI default 2,2", m.io("AT+CNMI?\r").find("+CNMI: 2,2,0,0,0") != std::string::npos, m.tx);

  // queue: nothing is handed over while the EH-60 talks, then one message at a time
  m.send_message("EH01 TILATIETO"); m.request_measurements(); m.request_measurements();
  check("duplicate request queued once", m.queued() == 2);
  check("not while busy", m.io("AT\r") == "\r\nOK\r\n" && m.queued() == 2);
  check("not before idle", m.idle(1000).empty());
  std::string out = m.idle(2000);
  check("delivered when idle", out.find("+CMT: \"+358400000000\",,\"") != std::string::npos && out.find("EH01 TILATIETO\r\n") != std::string::npos, out);
  check("second waits for the gap", m.idle(3000).empty());
  out = m.idle(2100); check("second delivered", out.find("EH01 MITTAUKSET") != std::string::npos, out);
  check("queue empty", m.queued() == 0);

  // the real MITTAUKSET reply, in three parts
  m.eh60_sends("EH01 MITTAUKSET: M1 K-P kytkimen tila= Kotona *Poissa/ M2 Ohisulkija= *ON OFF/ M3 Vuotovahti=OFF/ M4 Palovaroitin=OFF/ ...jatkuu...");
  check("M1 away", home.n == 1 && !home.state);
  check("M2 bypass on", bypass.n == 1 && bypass.state);
  check("M3 leak off", leak.n == 1 && !leak.state);
  check("connected", conn.state);
  m.eh60_sends("EH01 MITTAUKSET: ...jatkuu... M5 Ulkolämpötila=-50.0C/ M6 Huonelämpötila=23.0C/ M7 Ovi- ja ikkunatunn.=OFF/ M8 Liiketunnistin=ON/ ...jatkuu...");
  check("M6 23.0", room.n == 1 && std::fabs(room.state - 23.0f) < 0.01f);
  check("M5 no sensor -> NaN", outdoor.n == 1 && std::isnan(outdoor.state));
  check("M8 motion on", motion.state);
  check("last message text", last.state.find("Huonel\xC3\xA4mp\xC3\xB6tila=23.0C") != std::string::npos, last.state);
  m.eh60_sends("EH01 MITTAUKSET: ...jatkuu... M9 Sähkökatko=OFF");
  check("M9 power ok", power.n == 1 && !power.state);
  check("room temperature for the climate", m.temperature(6).has_value() && *m.temperature(6) == 23.0f);

  // thermostat settings
  check("setpoint change refused before settings known", !m.set_setpoint(true, 22.0f));
  m.idle(10000); m.idle(10000);
  m.eh60_sends("EH01 0000 ASETUSARVOT: TERMO Termostaattitoiminta: PÄIVÄASARVO=21.0C YÖASARVO=18.0C EROALUE=1.0C");
  check("home setpoint", m.setpoint(true).has_value() && *m.setpoint(true) == 21.0f);
  check("away setpoint", m.setpoint(false).has_value() && *m.setpoint(false) == 18.0f);
  check("setpoint change", m.set_setpoint(false, 16.04f));
  out = m.idle(10000);
  check("setpoint message", out.find(gsm("EH01 0000 ASETUSARVOT: TERMO Termostaattitoiminta: PÄIVÄASARVO=21.0C YÖASARVO=16.0C EROALUE=1.0C")) != std::string::npos, out);

  m.eh60_sends("EH01 0000 Muutettu: ASETUSARVOT: TERMO: PÄIVÄASARVO=21 YÖASARVO=16 EROALUE=1");  // real reply format
  check("confirmation parsed", *m.setpoint(true) == 21.0f && *m.setpoint(false) == 16.0f);

  // frost alarm limit: the real reply, then a change keeps the delay
  check("frost limit change refused before settings known", !m.set_frost_limit(6.0f));
  m.idle(10000); m.idle(10000); m.idle(10000);
  m.eh60_sends("EH01 0000 ASETUSARVOT: JÄÄTV Jäätymisvaara: HÄL.VIIVE=30s ALARAJAHÄL=5.0C");
  check("frost limit read", m.frost_limit().has_value() && *m.frost_limit() == 5.0f);
  check("frost limit change", m.set_frost_limit(7.0f));
  out = m.idle(10000);
  check("frost limit message", out.find(gsm("EH01 0000 ASETUSARVOT: JÄÄTV Jäätymisvaara: HÄL.VIIVE=30s ALARAJAHÄL=7.0C")) != std::string::npos, out);
  m.eh60_sends("EH01 0000 ASETUSARVOT: JÄÄTV Jäätymisvaara: ALARAJAHÄL=5C HÄLVIIVE=2s");  // the manual's format
  check("manual's format read too", *m.frost_limit() == 5.0f);
  m.eh60_sends("EH01 0000 Muutettu: ASETUSARVOT: JÄÄTV: HÄL.VIIVE=30 ALARAJAHÄL=6");  // real confirmation
  check("confirmation read", *m.frost_limit() == 6.0f);
  m.eh60_sends("EH01 0000 ASETUSARVOT: PALOH Palohälytys: HÄL.VIIVE=9s");
  out = m.idle(10000); m.set_frost_limit(7.0f); out = m.idle(10000);
  check("fire alarm delay is not the frost delay", out.find(gsm("HÄL.VIIVE=30s")) != std::string::npos && out.find("=9s") == std::string::npos, out);
  m.timers["settings"](); out = m.idle(10000); out += m.idle(10000);
  check("settings poll reads TERMO and JÄÄTV", out.find("ASETUSARVOT TERMO") != std::string::npos && out.find(gsm("ASETUSARVOT JÄÄTV")) != std::string::npos, out);

  // arming: only by message, confirmed by the bypass going OFF
  check("bypass on = not armed", !armed.state);
  m.arm(); out = m.idle(10000);
  check("MURTO sent", out.find("EH01 MURTO\r\n") != std::string::npos, out);
  m.eh60_sends("EH01 Muutettu: MURTO: M2 Ohisulkija=ON *OFF");
  check("armed after confirmation", armed.state && !bypass.state);

  // home/away
  m.set_home(true); out = m.idle(10000);
  check("KOTONA sent", out.find("EH01 KOTONA\r\n") != std::string::npos, out);
  m.eh60_sends("EH01 Muutettu: KOTONA: M1 K-P kytkimen tila= *Kotona Poissa");
  check("home confirmed", home.state && m.home().has_value() && *m.home());

  // alarms: reported once although the EH-60 sends it to several numbers, acknowledged by id
  const std::string a42 = "EH01 HÄLYTYS!: TILAV Tilavalvonta Murtohälytys M8 Liiketunnistin 20.11.2024 18:01 KUITTAA HÄLYTYS LÄHETTÄMÄLLÄ VIESTI TAKAISIN (# 42)";
  m.eh60_sends(a42);
  check("alarm reported", alarms == 1 && alarm_id == "42", alarm_sum);
  check("alarm summary", alarm_sum == "TILAV Tilavalvonta Murtoh\xC3\xA4lytys M8 Liiketunnistin 20.11.2024 18:01", alarm_sum);
  check("alarm message kept whole", alarm_msg == a42);
  check("last alarm sensor", alarm_txt.state == alarm_sum);
  check("alarm did not touch motion sensor", motion.n == 1);
  m.eh60_sends(a42); check("same alarm to the next number not reported again", alarms == 1);
  check("acknowledge by id", m.acknowledge_alarm("42"));
  out = m.idle(10000); check("acknowledgement is the alarm sent back", out.find(gsm(a42)) != std::string::npos, out);
  check("unknown alarm id", !m.acknowledge_alarm("99"));
  m.eh60_sends("EH01 HÄLYTYKSET:  ...jatkuu...  TILAV Tilavalvonta Murtohälytys  M8 Liiketunnistin 26.12.2025 16:09 AKTIIVINEN KUITATTU ...jatkuu...");
  check("history entry is not a new alarm", alarms == 1);
  fake_ms() += 200000; m.eh60_sends(a42); check("same id much later is reported again", alarms == 2);

  // clock: rounded to the nearest minute, sent soon after start and nightly at 03:30
  clk.now_epoch = 1797766287;  // 2026-12-20 11:31:27 (as local time in this stub)
  m.timers["status"](); out = m.idle(10000);
  check("clock sync after start", out.find("EH01 KELLONAIKA: 20.12.2026 11:31\r\n") != std::string::npos, out);
  m.timers["status"](); check("no second sync the same day", m.idle(10000).empty());
  clk.now_epoch = 1797766287 + 15 * 3600 + 59 * 60 + 40;  // 2026-12-21 03:31:07
  m.timers["status"](); out = m.idle(10000);
  check("nightly sync", out.find("EH01 KELLONAIKA: 21.12.2026 03:31\r\n") != std::string::npos, out);
  clk.now_epoch += 50; m.sync_clock(); out = m.idle(10000);  // 03:31:57 -> 03:32
  check("rounded up from :57", out.find("EH01 KELLONAIKA: 21.12.2026 03:32\r\n") != std::string::npos, out);
  m.eh60_sends("EH01 Muutettu: KELLONAIKA: 21.12.2026 03:32");

  // polling timers queue the requests
  m.timers["poll"](); m.timers["settings"](); check("poll + settings queued", m.queued() == 3);
  out = m.idle(10000); check("poll", out.find("EH01 MITTAUKSET") != std::string::npos, out);
  out = m.idle(10000); check("settings", out.find("EH01 0000 ASETUSARVOT TERMO") != std::string::npos, out);
  out = m.idle(10000); check("frost settings", out.find(gsm("EH01 0000 ASETUSARVOT JÄÄTV")) != std::string::npos, out);

  // connection drops after two missed polls
  fake_ms() += 2000000; m.timers["status"](); check("disconnected", !conn.state);

  // a half line of noise does not block the queue forever
  m.io("XYZ"); m.send_message("EH01 TILATIETO"); out = m.idle(10000);
  check("stale partial line dropped", out.find("EH01 TILATIETO") != std::string::npos, out);
  // SMS mode blocks delivery
  m.io("AT+CMGS=\"+358400000000\"\r"); m.send_message("EH01 KELLONAIKA"); check("not during SMS", m.idle(10000).find("KELLONAIKA") == std::string::npos);
  m.io("x\x1A"); out = m.idle(10000); check("after SMS", out.find("EH01 KELLONAIKA") != std::string::npos, out);
  // loopback still works
  m.tx.clear(); m.loopback_test(); { std::string mark = m.tx; check("loopback sends mark", mark.find("OUMAN-LOOPBACK") != std::string::npos); m.io(mark); }
  std::cout << "all passed (" << states << " state callbacks)\n";
}
