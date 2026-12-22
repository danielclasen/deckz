#include "capabilities.h"
#include "mbedtls/base64.h"
#include <ArduinoJson.h>

namespace deckwire {
void Preferences::configure_device(std::string_view encoded) {
  // Limit both Base64 input and ArduinoJson allocation. Ignore unrelated
  // surface fields such as rotation and custom variable bindings.
  uint8_t bytes[1536];
  size_t n = 0;
  if (encoded.empty() || encoded.size() > sizeof(bytes) * 4 / 3 ||
      mbedtls_base64_decode(bytes, sizeof(bytes), &n, reinterpret_cast<const uint8_t*>(encoded.data()), encoded.size()))
    return;
  JsonDocument filter, doc;
  for (auto name : {"lockDim", "lockLevel", "statsSeconds", "idleDimAfter", "idleDimLevel",
                    "idleSleepAfter", "idleSleepLevel", "idleWakeOnly", "idleFadeMs"})
    filter[name] = true;
  if (deserializeJson(doc, bytes, n, DeserializationOption::Filter(filter)) || !doc.is<JsonObject>()) return;
  auto number = [&](const char* name, int low, int high, int fallback) {
    if (!doc[name].is<int>()) return fallback;
    int value = doc[name].as<int>();
    return value >= low && value <= high ? value : fallback;
  };
  dim = doc["lockDim"].is<bool>() && doc["lockDim"].as<bool>();
  lock_level = number("lockLevel", 1, 100, 25);
  interval = number("statsSeconds", 5, 300, 30);
  IdleSettings cfg;
  cfg.dim_after = number("idleDimAfter", 0, 86400, cfg.dim_after);
  cfg.dim_level = number("idleDimLevel", 1, 100, cfg.dim_level);
  cfg.sleep_after = number("idleSleepAfter", 0, 86400, cfg.sleep_after);
  cfg.sleep_level = number("idleSleepLevel", 0, 100, cfg.sleep_level);
  cfg.wake_only = doc["idleWakeOnly"] | cfg.wake_only;
  cfg.fade_ms = number("idleFadeMs", 0, 10000, cfg.fade_ms);
  idle = cfg;
}

void Preferences::configure_limit(std::string_view data) {
  uint8_t buf[32];
  size_t size = 0;
  if (data.size() <= 44 &&
      !mbedtls_base64_decode(buf, sizeof(buf), &size, reinterpret_cast<const uint8_t*>(data.data()), data.size())) {
    int value = decimal({reinterpret_cast<char*>(buf), size}, 100);
    limit = value > 0 ? value : 100;
  }
}
}  // namespace deckwire
