import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import CONF_TYPE

from . import CONF_CHANNEL, CONF_OUMAN_EH60_ID, HUB_SCHEMA

DEPENDENCIES = ["ouman_eh60"]

# channel: 1 is the home/away switch (on = home); 2-9 are the ON/OFF inputs, e.g. M2 bypass
# (Ohisulkija), M3 leak, M4 fire, M7 doors and windows, M8 motion, M9 power cut.
# type: connected is on while the EH-60 answers; type: armed is on while the burglar alarm is
# armed (the bypass M2 is OFF).
CONFIG_SCHEMA = cv.All(
    binary_sensor.binary_sensor_schema()
    .extend(HUB_SCHEMA)
    .extend(
        {
            cv.Optional(CONF_CHANNEL): cv.int_range(min=1, max=9),
            cv.Optional(CONF_TYPE): cv.one_of("connected", "armed", lower=True),
        }
    ),
    cv.has_exactly_one_key(CONF_CHANNEL, CONF_TYPE),
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_OUMAN_EH60_ID])
    var = await binary_sensor.new_binary_sensor(config)
    if CONF_CHANNEL in config:
        cg.add(hub.set_channel_sensor(config[CONF_CHANNEL], var))
    elif config[CONF_TYPE] == "armed":
        cg.add(hub.set_armed_sensor(var))
    else:
        cg.add(hub.set_connected_sensor(var))
