import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv

from . import CONF_CHANNEL, CONF_OUMAN_EH60_ID, HUB_SCHEMA

DEPENDENCIES = ["ouman_eh60"]

# A temperature input, M5 (outdoor) or M6 (room) on a standard EH-60. An open or shorted
# input (no sensor: -50 °C / 130 °C) reads as unknown.
CONFIG_SCHEMA = sensor.sensor_schema(
    kind=sensor.TEMPERATURE, state_class="measurement"
).extend(HUB_SCHEMA).extend({cv.Required(CONF_CHANNEL): cv.int_range(min=1, max=9)})


async def to_code(config):
    hub = await cg.get_variable(config[CONF_OUMAN_EH60_ID])
    var = await sensor.new_sensor(config)
    cg.add(hub.set_temperature_sensor(config[CONF_CHANNEL], var))
