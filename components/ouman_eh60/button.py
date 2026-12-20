import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import CONF_TYPE

from . import CONF_OUMAN_EH60_ID, HUB_SCHEMA, OumanEH60, ouman_eh60_ns

DEPENDENCIES = ["ouman_eh60"]

OumanButton = ouman_eh60_ns.class_(
    "OumanButton", button.Button, cg.Component, cg.Parented.template(OumanEH60)
)
ButtonType = ouman_eh60_ns.enum("ButtonType")

# arm: arm the burglar alarm (MURTO). The EH-60 cannot be disarmed by message, only on site.
# refresh: read the measurements and settings now. sync_clock: set the EH-60's clock now.
# loopback_test: installation aid, see the README.
TYPES = {
    "arm": ButtonType.BUTTON_ARM,
    "refresh": ButtonType.BUTTON_REFRESH,
    "sync_clock": ButtonType.BUTTON_SYNC_CLOCK,
    "loopback_test": ButtonType.BUTTON_LOOPBACK_TEST,
}

CONFIG_SCHEMA = (
    button.button_schema(OumanButton)
    .extend(HUB_SCHEMA)
    .extend({cv.Required(CONF_TYPE): cv.enum(TYPES, lower=True)})
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await button.new_button(config)
    await cg.register_component(var, config)
    await cg.register_parented(var, config[CONF_OUMAN_EH60_ID])
    cg.add(var.set_type(config[CONF_TYPE]))
