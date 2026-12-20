import esphome.codegen as cg
from esphome.components import climate
import esphome.config_validation as cv

from . import CONF_OUMAN_EH60_ID, HUB_SCHEMA, OumanEH60, ouman_eh60_ns

DEPENDENCIES = ["ouman_eh60"]

CONF_TEMPERATURE_CHANNEL = "temperature_channel"

OumanClimate = ouman_eh60_ns.class_(
    "OumanClimate", climate.Climate, cg.Component, cg.Parented.template(OumanEH60)
)

# The room thermostat (TERMO). Presets home and away switch the EH-60 between KOTONA and
# POISSA, which can also drive its other functions, such as a water valve. The target is
# PÄIVÄASARVO at home and YÖASARVO away.
CONFIG_SCHEMA = (
    climate.climate_schema(OumanClimate)
    .extend(HUB_SCHEMA)
    .extend({cv.Optional(CONF_TEMPERATURE_CHANNEL, default=6): cv.int_range(min=1, max=9)})
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await climate.new_climate(config)
    await cg.register_component(var, config)
    await cg.register_parented(var, config[CONF_OUMAN_EH60_ID])
    cg.add(var.set_temperature_channel(config[CONF_TEMPERATURE_CHANNEL]))
