from pathlib import Path

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32
from esphome.const import CONF_ID
from esphome.types import ConfigType

DeckBridge = cg.esphome_ns.namespace("deck_bridge").class_("DeckBridge", cg.Component)
CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(DeckBridge)}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config: ConfigType) -> None:
    for name in ("usb", "mqtt", "esp_http_client", "mbedtls", "esp-tls"):
        esp32.include_builtin_idf_component(name)
    esp32.add_idf_component(name="espressif/esp_new_jpeg", ref="1.0.2")
    esp32.add_idf_component(name="espressif/libpng", ref="1.6.59~1")
    esp32.add_idf_component(name="espressif/esp_websocket_client", ref="1.9.0")
    esp32.add_idf_component(
        name="deckz_webp", path=str(Path(__file__).resolve().parent / "deckz_webp")
    )
    await cg.register_component(cg.new_Pvariable(config[CONF_ID]), config)
