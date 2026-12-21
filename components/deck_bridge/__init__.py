import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32
from esphome.const import CONF_ID

DeckBridge = cg.esphome_ns.namespace("deck_bridge").class_("DeckBridge", cg.Component)
CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(DeckBridge)}).extend(cv.COMPONENT_SCHEMA)

async def to_code(config):
    for name in ("usb", "mqtt", "esp_http_client", "mbedtls"):
        esp32.include_builtin_idf_component(name)
    esp32.add_idf_component(name="espressif/esp_new_jpeg", ref="1.0.2")
    await cg.register_component(cg.new_Pvariable(config[CONF_ID]), config)
