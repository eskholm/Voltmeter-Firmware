import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.components.esp32 import include_builtin_idf_component
from esphome.const import (
    DEVICE_CLASS_TEMPERATURE, ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT, UNIT_CELSIUS,
)
DEPENDENCIES = ["esp32"]
ns = cg.esphome_ns.namespace("chip_temperature")
ChipTemperature = ns.class_("ChipTemperature", cg.PollingComponent, sensor.Sensor)
CONFIG_SCHEMA = sensor.sensor_schema(
    ChipTemperature, unit_of_measurement=UNIT_CELSIUS, accuracy_decimals=1,
    device_class=DEVICE_CLASS_TEMPERATURE, state_class=STATE_CLASS_MEASUREMENT,
    entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
).extend(cv.polling_component_schema("never"))
async def to_code(config):
    include_builtin_idf_component("esp_driver_tsens")
    var = await sensor.new_sensor(config)
    await cg.register_component(var, config)
