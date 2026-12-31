import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import i2c, sensor
from esphome.const import DEVICE_CLASS_TEMPERATURE, STATE_CLASS_MEASUREMENT, UNIT_CELSIUS
DEPENDENCIES = ["i2c"]
ns = cg.esphome_ns.namespace("tmp112_sensor")
TMP112Sensor = ns.class_("TMP112Sensor", cg.PollingComponent, sensor.Sensor, i2c.I2CDevice)
CONFIG_SCHEMA = sensor.sensor_schema(TMP112Sensor, unit_of_measurement=UNIT_CELSIUS,
    accuracy_decimals=2, device_class=DEVICE_CLASS_TEMPERATURE, state_class=STATE_CLASS_MEASUREMENT
).extend(cv.polling_component_schema("never")).extend(i2c.i2c_device_schema(0x48))
async def to_code(config):
    var = await sensor.new_sensor(config)
    await cg.register_component(var, config)
    await i2c.register_i2c_device(var, config)
