"""Use ESPHome's serialized BLE event queue without an always-on server."""

import esphome.codegen as cg
from esphome.components import esp32_ble
from esphome.components.esp32 import add_idf_sdkconfig_option
import esphome.config_validation as cv

DEPENDENCIES = ["esp32_ble"]
CONFLICTS_WITH = ["esp32_ble_server"]
CONFIG_SCHEMA = cv.Schema({
    cv.GenerateID(esp32_ble.CONF_BLE_ID): cv.use_id(esp32_ble.ESP32BLE),
})


async def to_code(config):
    parent = await cg.get_variable(config[esp32_ble.CONF_BLE_ID])
    # The built-in server would register listeners on every radio startup.
    # This application only registers after a physical CFG request.
    add_idf_sdkconfig_option("CONFIG_BT_GATTS_ENABLE", True)
    add_idf_sdkconfig_option("CONFIG_BT_BLE_SMP_BOND_NVS_FLASH", False)
    cg.add_define("USE_ESP32_BLE_SERVER")
    handler = cg.RawExpression("&voltmeter::vm_ble")
    esp32_ble.register_gap_event_handler(parent, handler)
    esp32_ble.register_gatts_event_handler(parent, handler)
    esp32_ble.register_ble_status_event_handler(parent, handler)
