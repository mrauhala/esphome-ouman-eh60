import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import CONF_TYPE, DEVICE_CLASS_TEMPERATURE, UNIT_CELSIUS

from . import CONF_OUMAN_EH60_ID, HUB_SCHEMA, OumanEH60, ouman_eh60_ns

DEPENDENCIES = ["ouman_eh60"]

OumanFrostLimitNumber = ouman_eh60_ns.class_(
    "OumanFrostLimitNumber", number.Number, cg.Component, cg.Parented.template(OumanEH60)
)

# type: frost_limit is the frost alarm limit (JÄÄTV ALARAJAHÄL), -50...50 °C: the EH-60
# alarms when the room temperature stays below it. Read with the thermostat settings.
CONFIG_SCHEMA = (
    number.number_schema(
        OumanFrostLimitNumber,
        icon="mdi:snowflake-thermometer",
        device_class=DEVICE_CLASS_TEMPERATURE,
        unit_of_measurement=UNIT_CELSIUS,
    )
    .extend(HUB_SCHEMA)
    .extend({cv.Required(CONF_TYPE): cv.one_of("frost_limit", lower=True)})
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await number.new_number(config, min_value=-50, max_value=50, step=0.5)
    await cg.register_component(var, config)
    await cg.register_parented(var, config[CONF_OUMAN_EH60_ID])
