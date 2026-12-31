"""Publish the native HTTPS update only through the VoltMeter awake-session gate."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import update
from esphome.components.http_request.update import HttpRequestUpdate

DEPENDENCIES = ["http_request"]
ns = cg.esphome_ns.namespace("voltmeter_update")
ManagedUpdate = ns.class_("ManagedUpdate", update.UpdateEntity, cg.Component)
CONFIG_SCHEMA = update.update_schema(ManagedUpdate, device_class="firmware").extend({
    cv.Required("source_id"): cv.use_id(HttpRequestUpdate),
}).extend(cv.COMPONENT_SCHEMA)

async def to_code(config):
    var = await update.new_update(config)
    await cg.register_component(var, config)
    cg.add(var.set_source(await cg.get_variable(config["source_id"])))
