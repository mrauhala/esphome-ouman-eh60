import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import CONF_TYPE

from . import CONF_OUMAN_EH60_ID, HUB_SCHEMA, OumanEH60, ouman_eh60_ns

DEPENDENCIES = ["ouman_eh60"]

OumanHomeSwitch = ouman_eh60_ns.class_(
    "OumanHomeSwitch", switch.Switch, cg.Component, cg.Parented.template(OumanEH60)
)

# type: home is on at home (KOTONA) and off away (POISSA). Its state always comes from the
# EH-60, never from a restore: a restart must not change home/away.
CONFIG_SCHEMA = (
    switch.switch_schema(OumanHomeSwitch, icon="mdi:home-account")
    .extend(HUB_SCHEMA)
    .extend({cv.Required(CONF_TYPE): cv.one_of("home", lower=True)})
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await switch.new_switch(config)
    cg.add(var.set_restore_mode(switch.SwitchRestoreMode.SWITCH_RESTORE_DISABLED))
    await cg.register_component(var, config)
    await cg.register_parented(var, config[CONF_OUMAN_EH60_ID])
