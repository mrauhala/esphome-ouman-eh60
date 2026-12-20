import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import CONF_TYPE

from . import CONF_OUMAN_EH60_ID, HUB_SCHEMA

DEPENDENCIES = ["ouman_eh60"]

TYPES = {
    "last_message": "set_last_message_sensor",  # the EH-60's latest message (first 255 bytes)
    "last_alarm": "set_last_alarm_sensor",  # what the latest alarm was about
    "last_command": "set_last_command_sensor",  # the latest AT command (diagnostics)
}

CONFIG_SCHEMA = (
    text_sensor.text_sensor_schema()
    .extend(HUB_SCHEMA)
    .extend({cv.Required(CONF_TYPE): cv.one_of(*TYPES, lower=True)})
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_OUMAN_EH60_ID])
    var = await text_sensor.new_text_sensor(config)
    cg.add(getattr(hub, TYPES[config[CONF_TYPE]])(var))
