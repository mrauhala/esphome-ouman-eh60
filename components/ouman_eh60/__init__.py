"""Ouman EH-60 over its modem port.

The EH-60 talks to a GSM modem over 3-wire RS-232, with AT commands and text-mode SMS.
This component answers as that modem would. The EH-60's messages become entities and
events, and messages for the EH-60 are handed to it as if they had arrived by SMS.
No SIM and no mobile network are involved.
"""

import esphome.codegen as cg
from esphome import automation
from esphome.components import time, uart
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    CONF_TIME_ID,
    CONF_TRIGGER_ID,
    SCHEDULER_DONT_RUN,
)

CODEOWNERS = ["@mrauhala"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["sensor", "binary_sensor", "text_sensor"]
MULTI_CONF = True

CONF_OUMAN_EH60_ID = "ouman_eh60_id"
CONF_UNIT_ID = "unit_id"
CONF_SERVICE_CODE = "service_code"
CONF_SENDER = "sender"
CONF_SMSC = "smsc"
CONF_POLL_INTERVAL = "poll_interval"
CONF_SETTINGS_INTERVAL = "settings_interval"
CONF_CLOCK_SYNC = "clock_sync"
CONF_ON_MESSAGE = "on_message"
CONF_ON_ALARM = "on_alarm"
CONF_MESSAGE = "message"
CONF_ALARM_ID = "alarm_id"
CONF_CHANNEL = "channel"

ouman_eh60_ns = cg.esphome_ns.namespace("ouman_eh60")
OumanEH60 = ouman_eh60_ns.class_("OumanEH60", cg.Component, uart.UARTDevice)
MessageTrigger = ouman_eh60_ns.class_(
    "MessageTrigger", automation.Trigger.template(cg.std_string, cg.std_string)
)
AlarmTrigger = ouman_eh60_ns.class_(
    "AlarmTrigger",
    automation.Trigger.template(cg.std_string, cg.std_string, cg.std_string),
)
SendMessageAction = ouman_eh60_ns.class_("SendMessageAction", automation.Action)
AcknowledgeAlarmAction = ouman_eh60_ns.class_("AcknowledgeAlarmAction", automation.Action)
RefreshAction = ouman_eh60_ns.class_("RefreshAction", automation.Action)
SyncClockAction = ouman_eh60_ns.class_("SyncClockAction", automation.Action)
ArmAction = ouman_eh60_ns.class_("ArmAction", automation.Action)
LoopbackTestAction = ouman_eh60_ns.class_("LoopbackTestAction", automation.Action)

HUB_SCHEMA = cv.Schema({cv.GenerateID(CONF_OUMAN_EH60_ID): cv.use_id(OumanEH60)})


def _interval(value):
    value = cv.update_interval(value)
    return 0 if value.total_milliseconds == SCHEDULER_DONT_RUN else value.total_milliseconds


CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(OumanEH60),
            # The EH-60's own name, the first word of every message (LAITETUNNUS).
            cv.Optional(CONF_UNIT_ID, default="EH01"): cv.string_strict,
            # Service code for reading and changing settings (HUOLTOKOODI).
            cv.Optional(CONF_SERVICE_CODE, default="0000"): cv.All(
                cv.string_strict, cv.Length(min=1, max=8)
            ),
            # Number the EH-60 sees as the sender of messages handed to it. Its replies go to
            # this number. It need not exist, and need not be in the EH-60's number list.
            cv.Optional(CONF_SENDER, default="+358400000000"): cv.string_strict,
            # Message centre number reported to AT+CSCA? until the EH-60 sets its own.
            cv.Optional(CONF_SMSC, default="+358000000000"): cv.string_strict,
            cv.Optional(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
            # How often to ask for the measurements (MITTAUKSET), and for the thermostat
            # settings (ASETUSARVOT TERMO). "never" turns either off.
            cv.Optional(CONF_POLL_INTERVAL, default="15min"): _interval,
            cv.Optional(CONF_SETTINGS_INTERVAL, default="6h"): _interval,
            # Set the EH-60's clock soon after start and every night at 03:30 (needs time_id).
            cv.Optional(CONF_CLOCK_SYNC, default=True): cv.boolean,
            cv.Optional(CONF_ON_MESSAGE): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(MessageTrigger)}
            ),
            cv.Optional(CONF_ON_ALARM): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(AlarmTrigger)}
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "ouman_eh60", require_tx=True, require_rx=True
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    cg.add(var.set_device_id(config[CONF_UNIT_ID]))
    cg.add(var.set_service_code(config[CONF_SERVICE_CODE]))
    cg.add(var.set_sender(config[CONF_SENDER]))
    cg.add(var.set_smsc(config[CONF_SMSC]))
    cg.add(var.set_poll_interval(config[CONF_POLL_INTERVAL]))
    cg.add(var.set_settings_interval(config[CONF_SETTINGS_INTERVAL]))
    if CONF_TIME_ID in config:
        clock = await cg.get_variable(config[CONF_TIME_ID])
        cg.add(var.set_time(clock))
        cg.add(var.set_clock_sync(config[CONF_CLOCK_SYNC]))
    for conf in config.get(CONF_ON_MESSAGE, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger, [(cg.std_string, "number"), (cg.std_string, "message")], conf
        )
    for conf in config.get(CONF_ON_ALARM, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger,
            [(cg.std_string, "alarm_id"), (cg.std_string, "message"), (cg.std_string, "summary")],
            conf,
        )


ID_SCHEMA = cv.Schema({cv.GenerateID(): cv.use_id(OumanEH60)})


@automation.register_action(
    "ouman_eh60.send_message",
    SendMessageAction,
    ID_SCHEMA.extend({cv.Required(CONF_MESSAGE): cv.templatable(cv.string)}),
    synchronous=True,
)
async def send_message_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    cg.add(var.set_message(await cg.templatable(config[CONF_MESSAGE], args, cg.std_string)))
    return var


@automation.register_action(
    "ouman_eh60.acknowledge_alarm",
    AcknowledgeAlarmAction,
    ID_SCHEMA.extend({cv.Required(CONF_ALARM_ID): cv.templatable(cv.string)}),
    synchronous=True,
)
async def acknowledge_alarm_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    cg.add(var.set_alarm_id(await cg.templatable(config[CONF_ALARM_ID], args, cg.std_string)))
    return var


async def _simple_action(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var


for _name, _cls in (
    ("ouman_eh60.refresh", RefreshAction),
    ("ouman_eh60.sync_clock", SyncClockAction),
    ("ouman_eh60.arm", ArmAction),
    ("ouman_eh60.loopback_test", LoopbackTestAction),
):
    automation.register_action(
        _name, _cls, automation.maybe_simple_id(ID_SCHEMA), synchronous=True
    )(_simple_action)
