# Ouman EH-60 for ESPHome and Home Assistant

An [ESPHome](https://esphome.io) external component that connects an **Ouman EH-60**
(the GSM remote control and alarm unit for cottages and houses) to Home Assistant through
its modem port.

The EH-60 normally talks to a GSM modem and is controlled by text messages. This component
lets an ESP32 stand in for that modem. The EH-60 keeps working exactly as before, but its
"text messages" go to Home Assistant instead of the mobile network. No SIM card, no mobile
network and no SMS costs are involved, and it works after the original modem is gone.

![The EH-60 in Home Assistant: thermostat with home/away presets, frost alarm limit, inputs, last message and buttons](docs/home-assistant.png)

What you get in Home Assistant:

- **Measurements**: room and outdoor temperature (M5/M6) and the ON/OFF inputs: alarm
  bypass, leak, fire, doors and windows, motion and power cut (M2–M4, M7–M9). The EH-60 is
  polled every 15 minutes.
- **Home/away** (KOTONA/POISSA) as a switch, and the **room thermostat** (TERMO) as a
  climate entity, with presets home and away and their setpoints.
- **Alarms** as Home Assistant events, which can become phone notifications with a
  one-tap acknowledgement (see below).
- **Burglar alarm arming** (MURTO) and its armed state. The EH-60 cannot be disarmed by
  message, only on site (keypad or bypass switch).
- **Frost alarm limit** (JÄÄTV ALARAJAHÄL), readable and adjustable.
- **Clock sync**: the EH-60's clock is set after start and every night at 03:30.
- Any other EH-60 command through an action, for example `EH01 HÄLYTYKSET` (the alarm
  history), with the reply as an event.

> Not affiliated with or endorsed by Ouman. Tested on one EH-60 with Finnish-language
> texts. Changing settings on your EH-60 is at your own risk: read its manual first.

## Hardware

- An ESP32 board (any classic ESP32 works; tested on an ESP32-D0WD-V3 devkit).
- A **MAX3232 RS-232 module** for 3.3 V (the small boards with a DB9 connector). The EH-60's
  serial port uses RS-232 levels; never connect it straight to the ESP32's pins.
- 3–4 jumper wires. Power the ESP32 with a USB power supply.

### Wiring

| From | To |
|---|---|
| MAX3232 VCC | ESP32 3V3 |
| MAX3232 GND | ESP32 GND |
| MAX3232 TXD / RXD (TTL side) | ESP32 GPIO16 / GPIO17 (`tx_pin` / `rx_pin`) |
| EH-60 terminal **A** (the EH-60 transmits) | the module's RS-232 input, DB9 **pin 3** on common modules |
| EH-60 terminal **C** (the EH-60 receives) | the module's RS-232 output, DB9 **pin 2** |
| EH-60 terminal **⊥** next to them | DB9 **pin 5** (ground) |

**If you have Ouman's original serial cable** (a DB9 connector at one end, and leads
coloured like the modem cable's at the other), use it: wire its leads to A, C and ⊥ by colour,
then plug the DB9 into the MAX3232 module.

A, C and ⊥ are the modem terminals on the EH-60's top terminal row, where the original
modem cable was connected (on the unit this was tested on: yellow to A, green to C, brown
to ⊥). Check your manual's terminal diagram. The DB9 pin numbers are those of the module's
female connector. If you are unsure which EH-60 line transmits: with the EH-60 on, measure
both against ⊥. The transmit line idles at about −5 to −12 V.

If the ESPHome log shows nothing from the EH-60, swap `rx_pin` and `tx_pin`. A
floating receive pin shows up as random 0x00/0xFF bytes in the log.

Line settings are 9600 baud, 8N1, no handshake.

**Loopback test** (installation aid): with the EH-60 disconnected, bridge pins 2 and 3 of the
module's DB9 connector and run `ouman_eh60.loopback_test`. The `last_command` text sensor shows
whether the test marker came back.

## Configuration

A complete example is in [`example/ouman-eh60.yaml`](example/ouman-eh60.yaml).

```yaml
external_components:
  - source: github://mrauhala/esphome-ouman-eh60
    components: [ouman_eh60]

uart:
  tx_pin: GPIO17
  rx_pin: GPIO16
  baud_rate: 9600

time:
  - platform: homeassistant
    id: ha_time

ouman_eh60:
  id: eh60
  time_id: ha_time
```

| Option | Default | |
|---|---|---|
| `unit_id` | `EH01` | The EH-60's name (LAITETUNNUS), the first word of every message. |
| `service_code` | `0000` | Service code (HUOLTOKOODI), needed for reading and changing settings. |
| `poll_interval` | `15min` | How often to ask for the measurements (MITTAUKSET). `never` turns it off. |
| `settings_interval` | `6h` | How often to read the thermostat and frost alarm settings (ASETUSARVOT TERMO, JÄÄTV). |
| `time_id` | – | A time source. Needed for the clock sync and for message timestamps. |
| `clock_sync` | `true` | Set the EH-60's clock after start and every night at 03:30. |
| `sender` | `+358400000000` | The phone number the EH-60 sees as the sender of messages handed to it. Its replies go to this number. It does not need to exist. |
| `smsc` | `+358000000000` | Message centre number reported to the EH-60 until it sets its own. |
| `on_message` | – | Automation for every message the EH-60 sends: `number`, `message` (UTF-8). |
| `on_alarm` | – | Automation for each new alarm: `alarm_id` (the `# 42` number), `message` (the whole text), `summary` (the text without the instructions). |

### Platforms

| Platform | Options | |
|---|---|---|
| `sensor` | `channel: 1–9` | A temperature input, usually M5 (outdoor) or M6 (room). An open or shorted input (−50 °C / 130 °C, no sensor) reads as unknown. |
| `binary_sensor` | `channel: 1–9` | Channel 1 is the home/away state (on = home). Channels 2–9 are the ON/OFF inputs: M2 bypass (Ohisulkija: on = burglar alarm bypassed), M3 leak, M4 fire, M7 doors and windows, M8 motion, M9 power cut. |
| `binary_sensor` | `type: connected` | On while the EH-60 answers (off after two missed polls). |
| `binary_sensor` | `type: armed` | On while the burglar alarm is armed (the bypass M2 is OFF). |
| `number` | `type: frost_limit` | The frost alarm limit (JÄÄTV ALARAJAHÄL), −50…50 °C, read with the thermostat settings. |
| `button` | `type: arm`, `refresh`, `sync_clock` or `loopback_test` | Arm the burglar alarm; read everything now; set the clock now; see [Wiring](#wiring). |
| `switch` | `type: home` | On = KOTONA (home), off = POISSA (away). Its state always comes from the EH-60; a restart never changes home/away. |
| `climate` | `temperature_channel` (default 6) | The room thermostat. Presets home and away switch KOTONA/POISSA; the target temperature is PÄIVÄASARVO at home and YÖASARVO away. |
| `text_sensor` | `type: last_message`, `last_alarm` or `last_command` | The latest message (first 255 bytes), the latest alarm's summary, and the latest AT command (diagnostics). |

### Actions

| Action | |
|---|---|
| `ouman_eh60.send_message` (`message`) | Hand the EH-60 any text message, as if it came by SMS. |
| `ouman_eh60.acknowledge_alarm` (`alarm_id`) | Acknowledge an alarm received since start by sending it back. |
| `ouman_eh60.refresh` | Ask for the measurements and the thermostat and frost settings now. |
| `ouman_eh60.arm` | Arm the burglar alarm (`EH01 MURTO`). Disarming is only possible on site. |
| `ouman_eh60.sync_clock` | Set the EH-60's clock now. |
| `ouman_eh60.loopback_test` | See [Wiring](#wiring). |

Messages for the EH-60 are queued. They are handed over one at a time, only after the EH-60
has been quiet for 2.5 seconds, so a message never lands in the middle of a reply.

## Home Assistant

The example config exposes two Home Assistant actions, `esphome.ouman_eh60_send_message` and
`esphome.ouman_eh60_acknowledge_alarm`, and fires two events: `esphome.ouman_sms` (every
message) and `esphome.ouman_alarm` (new alarms).

For the events, allow the device to perform Home Assistant actions: **Settings → Devices &
services → ESPHome → the device → Configure**.

### Alarm notifications with acknowledgement

This automation sends each alarm to an iPhone with the Home Assistant app. Fire, leak and
frost alarms are critical, which overrides Do Not Disturb. The **Kuittaa** (acknowledge)
button sends the alarm back to the EH-60, which is how the EH-60 acknowledges alarms. The
alarm text travels with the notification, so the button works even after Home Assistant or
the ESP32 has restarted.

```yaml
alias: Ouman alarm to phone
mode: parallel
triggers:
  - trigger: event
    event_type: esphome.ouman_alarm
    id: alarm
  - trigger: event
    event_type: mobile_app_notification_action
    event_data:
      action: OUMAN_ACK
    id: ack
actions:
  - choose:
      - conditions:
          - condition: trigger
            id: alarm
        sequence:
          - variables:
              serious: "{{ trigger.event.data.summary is search('palo|vuoto|jäät', ignorecase=true) }}"
          - action: notify.mobile_app_your_phone
            data:
              title: Ouman alarm
              message: "{{ trigger.event.data.summary }}"
              data:
                tag: "ouman_{{ trigger.event.data.alarm_id }}"
                push:
                  interruption-level: "{{ 'critical' if serious else 'time-sensitive' }}"
                  sound:
                    name: default
                    critical: "{{ 1 if serious else 0 }}"
                    volume: 1.0
                actions:
                  - action: OUMAN_ACK
                    title: Kuittaa
                action_data:
                  message: "{{ trigger.event.data.message }}"
      - conditions:
          - condition: trigger
            id: ack
        sequence:
          - action: esphome.ouman_eh60_send_message
            data:
              message: "{{ trigger.event.data.action_data.message }}"
```

## How it works

The EH-60 drives a GSM modem with standard AT commands (GSM 07.07 / 07.05) in text mode. Before
each message it sends `AT`, `AT+CPIN?`, `ATE0+CSCS="GSM"`, `AT+CSMS=1`, `AT+CNMI=2,2`,
`AT+CMGF=1`, `AT+CSCA=...` and then `AT+CMGS="<number>"` with the text. The component answers
like a modem that is registered on a network, with a good signal. Incoming messages are
delivered as `+CMT` indications; the EH-60 acknowledges each with `AT+CNMA`.

Texts use the GSM 03.38 alphabet (`Ä` is `[`, `ä` is `{`, and so on). The component converts
to and from UTF-8. Long replies come in several messages marked `...jatkuu...`. Each part is
parsed on its own.

Commands that were tested:

| Message | Reply |
|---|---|
| `EH01 MITTAUKSET` | All measurements, in three parts. |
| `EH01 TILATIETO` | Home/away and bypass. |
| `EH01 KOTONA` / `EH01 POISSA` | `EH01 Muutettu: KOTONA: M1 K-P kytkimen tila= *Kotona Poissa` |
| `EH01 0000 ASETUSARVOT TERMO` | `... PÄIVÄASARVO=21.0C YÖASARVO=18.0C EROALUE=1.0C` |
| `EH01 0000 ASETUSARVOT: TERMO Termostaattitoiminta: PÄIVÄASARVO=21.0C YÖASARVO=18.0C EROALUE=1.0C` | `EH01 0000 Muutettu: ASETUSARVOT: TERMO: PÄIVÄASARVO=21 YÖASARVO=18 EROALUE=1` |
| `EH01 KELLONAIKA: 20.12.2026 09:53` | `EH01 Muutettu: KELLONAIKA: 20.12.2026 09:53` |
| `EH01 HÄLYTYKSET` | The latest five alarms and their states. |
| `EH01 0000 ASETUSARVOT JÄÄTV` | `EH01 0000 ASETUSARVOT: JÄÄTV Jäätymisvaara: HÄL.VIIVE=30s ALARAJAHÄL=5.0C` |
| `EH01 0000 ASETUSARVOT: JÄÄTV Jäätymisvaara: HÄL.VIIVE=30s ALARAJAHÄL=5.0C` | `EH01 0000 Muutettu: ASETUSARVOT: JÄÄTV: HÄL.VIIVE=30 ALARAJAHÄL=5` |
| `EH01 0000 ASETUSARVOT TILAV` / `KUORI` | `... TULOVIIVE=30s POISTVIIVE=30s HÄLYAIKA=10min` (entry/exit delay, siren time) |
| `EH01 MURTO` | `EH01 Muutettu: MURTO: M2 Ohisulkija=ON *OFF` (armed; from the manual) |
| `EH01 0000 MITTAUKSET` | Alarm resistance thresholds only, e.g. `M3 Vuotovahti: RESISTANSSI=10kohm/` |
| (an alarm sent back) | No reply; the history then shows `AKTIIVINEN KUITATTU`. |

In replies, a `*` marks the active option. Settings are changed by sending the edited
reply back.

### Things to know

- **Configure only the inputs that are wired.** The EH-60 can't tell an empty ON/OFF input
  from a quiet sensor. Its manual has installers terminate unused inputs so they read as
  normal: M3 (leak) left open reads *dry*, M2 and M4 are shorted, and M7/M8 get a ~5 kΩ
  resistor. `EH01 0000 MITTAUKSET` (with the service code) shows only the alarm thresholds,
  not measured values. Temperature inputs are the exception: an open input reads −50 °C and a
  shorted one +130 °C, and both show as unknown. Check the terminals, or look for past
  alarms from an input in `EH01 HÄLYTYKSET`.
- **Home/away is more than a thermostat preset.** Depending on how the EH-60 is wired,
  POISSA (away) can also close a water valve or drive other relays.
- The away setpoint (YÖASARVO) is used only while the EH-60's own timer (Q1) is on and the
  unit is away. Check your manual.
- The EH-60 sends at most five alarms a day from one source. Setting its clock resets
  this counter.
- Alarms that the EH-60 stored while it had no working modem are sent when the
  component first starts answering.
- The EH-60 sends each alarm to every number on its list. The component reports each
  alarm once.

## Development

```sh
make -C tests                         # unit tests against real EH-60 messages (desktop compiler)
esphome compile tests/ci.yaml         # compile check with every platform
```

## License

MIT, see [LICENSE](LICENSE).
