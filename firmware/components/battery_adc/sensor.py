import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.components.esp32 import include_builtin_idf_component
from esphome.const import CONF_ID
DEPENDENCIES = ["esp32"]
ns = cg.esphome_ns.namespace("battery_adc")
BatteryADC = ns.class_("BatteryADC", sensor.Sensor, cg.PollingComponent)
CONFIG_SCHEMA = sensor.sensor_schema(BatteryADC, unit_of_measurement="V", accuracy_decimals=3).extend(cv.polling_component_schema("never"))
async def to_code(config):
    include_builtin_idf_component("esp_adc")
    var = await sensor.new_sensor(config)
    await cg.register_component(var, config)
