#include "deck_bridge.h"
#include "pipeline.h"
#include "framing.h"
#include "transport.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "mbedtls/base64.h"
#include <ArduinoJson.h>
#include "esphome/components/network/util.h"
#include "esp_http_client.h"
#include "mqtt_client.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <algorithm>
#include <mutex>
#include <array>
namespace esphome::deck_bridge {
Diagnostics stats;
std::atomic<unsigned> input_epoch{};
static std::atomic<TaskHandle_t> network_task{};
void wake_network() {
  if (auto task = network_task.load()) xTaskNotifyGive(task);
}
namespace {
constexpr int N = 15;
constexpr int SAT = N, MQTT = N + 1, FORMAT = N + 2, PREVIEW = N + 3, VIRTUAL = N + 4,
              NOTICE = N + 5, SLOTS = N + 6;
static const char* TAG = "deck.net";
// Events queued on one screen must not turn into actions on the next.
struct Event {
  unsigned epoch;
  uint32_t queued;
  uint8_t key;
  bool down, physical;
};
QueueHandle_t keys_out, posts, labels;
std::atomic<bool> net{}, satellite_ok{}, mqtt_ok{};
std::mutex cfg_lock;
std::array<std::string, SLOTS> settings;
std::atomic<unsigned> updates{(1u << SLOTS) - 1};
std::string value(int i) {
  std::lock_guard<std::mutex> g(cfg_lock);
  return settings[i];
}
void enqueue(int key, bool down, bool physical) {
  Event e{input_epoch.load(), static_cast<uint32_t>(esp_timer_get_time()), (uint8_t)key, down, physical};
  if (keys_out && !xQueueSend(keys_out, &e, 0)) {
    ++stats.dropped;
    ESP_LOGW(TAG, "Event queue full");
  }
  wake_network();
}
struct Post {
  char url[256];
  int index;
};
void webhook(void*) {
  Post p;
  for (;;) {
    if (!xQueueReceive(posts, &p, portMAX_DELAY)) continue;
    if (!net && strncmp(p.url, "http://127.0.0.1:", 17)) continue;
    esp_http_client_config_t config{};
    config.url = p.url;
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 2500;
    config.disable_auto_redirect = true;
    auto h = esp_http_client_init(&config);
    if (!h) continue;
    char data[64];
    int n = snprintf(data, sizeof data, "{\"key\":%d,\"pressed\":true}", p.index + 1);
    esp_http_client_set_header(h, "Content-Type", "application/json");
    esp_http_client_set_post_field(h, data, n);
    auto err = esp_http_client_perform(h);
    ESP_LOGI(TAG, "Webhook key %d status %d", p.index + 1,
             err == ESP_OK ? esp_http_client_get_status_code(h) : -1);
    esp_http_client_cleanup(h);
  }
}
struct Label {
  int key;
  char text[11];
};
void mqtt_event(void*, esp_event_base_t, int32_t id, void* ptr) {
  auto e = (esp_mqtt_event_handle_t)ptr;
  if (id == MQTT_EVENT_CONNECTED) {
    mqtt_ok = true;
    esp_mqtt_client_subscribe(e->client, "deckz/label/+", 1);
  } else if (id == MQTT_EVENT_DISCONNECTED)
    mqtt_ok = false;
  else if (id == MQTT_EVENT_DATA && e->topic && e->data_len >= 0 && e->data_len <= 10 &&
           e->total_data_len == e->data_len) {
    std::string topic(e->topic, e->topic_len);
    for (int i = 0; i < N; i++)
      if (topic == "deckz/label/" + std::to_string(i + 1)) {
        Label l{};
        l.key = i;
        memcpy(l.text, e->data, e->data_len);
        xQueueSend(labels, &l, 0);
      }
  }
}
struct Runtime {
  Canvas canvas;
  Pipeline pipeline;
  Transport link;
  deckwire::Lines lines;
  deckwire::PageClear clear;
  deckwire::Protocol proto;
  deckwire::Preferences preferences;
  deckwire::IdleDisplay display;
  deckwire::IdleSettings idle;
  unsigned seen_attach = 0;
  int display_base = -1;
  bool blackout = false;
  deckwire::Presence presence;
  deckwire::Endpoint endpoint;
  std::array<std::string, N> override_label;
  std::string host, broker;
  esp_mqtt_client_handle_t mqtt = nullptr;
  uint32_t opened = 0, last_rx = 0, last_ping = 0, retry = 0, last_stats = 0, last_sample = 0;
  uint16_t held = 0;
  bool valid_host = false, keep_online = false, broken = false, was_attached = false;
  bool showing_offline = false, ever_registered = false;
  explicit Runtime(std::string id) : proto(id) {}

  void tile(int i) {
    canvas.tile(i, override_label[i].empty() ? value(i) : override_label[i], held & (1u << i));
  }
  void offline() {
    if (!showing_offline && !host.empty()) {
      canvas.offline();
      showing_offline = true;
    }
  }
  void reset_link(bool intentional = false) {
    if (intentional && proto.registered && link.ready())
      link.write("REMOVE-DEVICE DEVICEID=" + proto.id + "\n");
    link.close();
    lines.used = 0;
    broken = false;
    satellite_ok = stats.preview = stats.lock = false;
    stats.version = stats.format = 0;
    stats.clear_at = 0;
    clear = {};
    pipeline.cancel(true);
    proto.reset();
    preferences = {};
    held = 0;
    ++input_epoch;
    retry = millis() + (intentional ? 0 : 4000);
    offline();
  }
  bool write(const std::string& s) {
    if (broken || !link.write(s)) broken = true;
    return !broken;
  }

  void advertise_update() {
    if (!proto.registered || !proto.modern) return;
    auto url = value(NOTICE);
    if (deckwire::notice_url(url))
      write("FIRMWARE-UPDATE-INFO DEVICEID=" + proto.id + " UPDATE_URL=\"" + url + "\"\n");
    else ESP_LOGW(TAG, "Invalid firmware notice URL");
  }
  void diagnostics() {
    last_stats = millis();
    was_attached = connected.load();
    if (!proto.modern) return;
    auto publish = [&](const char* name, const std::string& s) {
      write(deckwire::variable(proto.id, name, s));
    };
    publish("usb", was_attached ? "1" : "0");
    publish("uptime", std::to_string(esp_timer_get_time() / 1000000));
    publish("images", std::to_string(rendered.load()));
    publish("format", deckwire::format_name(proto.format));
    publish("hits", std::to_string(stats.hits.load()));
    publish("brightness", std::to_string(applied_level.load()));
  }
  void configure_device(std::string_view encoded) {
    // Limit both Base64 input and ArduinoJson allocation. Ignore unrelated
    // surface fields such as rotation and custom variable bindings.
    uint8_t bytes[1536];
    size_t n = 0;
    if (encoded.empty() || encoded.size() > sizeof(bytes) * 4 / 3 ||
        mbedtls_base64_decode(bytes, sizeof(bytes), &n, (const uint8_t*)encoded.data(), encoded.size()))
      return;
    JsonDocument filter, doc;
    for (auto key : {"lockDim", "lockLevel", "statsSeconds", "idleDimAfter", "idleDimLevel",
                     "idleSleepAfter", "idleSleepLevel", "idleWakeOnly", "idleFadeMs"})
      filter[key] = true;
    if (deserializeJson(doc, bytes, n, DeserializationOption::Filter(filter)) || !doc.is<JsonObject>()) return;
    auto number = [&](const char* key, int low, int high, int fallback) {
      if (!doc[key].is<int>()) return fallback;
      int value = doc[key].as<int>();
      return value >= low && value <= high ? value : fallback;
    };
    preferences.dim = doc["lockDim"] | false;
    preferences.lock_level = number("lockLevel", 1, 100, 25);
    preferences.interval = number("statsSeconds", 5, 300, 30);
    deckwire::IdleSettings cfg;
    cfg.dim_after = number("idleDimAfter", 0, 86400, cfg.dim_after);
    cfg.dim_level = number("idleDimLevel", 1, 100, cfg.dim_level);
    cfg.sleep_after = number("idleSleepAfter", 0, 86400, cfg.sleep_after);
    cfg.sleep_level = number("idleSleepLevel", 0, 100, cfg.sleep_level);
    cfg.wake_only = doc["idleWakeOnly"] | cfg.wake_only;
    cfg.fade_ms = number("idleFadeMs", 0, 10000, cfg.fade_ms);
    preferences.idle = cfg;
  }
  bool control(std::string_view cmd, std::string_view s) {
    using namespace deckwire;
    if (cmd == "BITMAP-EVICT") return pipeline.evict(s);
    if (cmd == "BRIGHTNESS") {
      int level = decimal(field(s, "VALUE"), 100);
      if (level >= 0) preferences.brightness = level;
    } else if (cmd == "DEVICE-CONFIG") {
      configure_device(field(s, "CONFIG"));
    } else if (cmd == "VARIABLE-VALUE" && field(s, "VARIABLE") == "limit") {
      auto data = field(s, "VALUE");
      uint8_t buf[32];
      size_t size = 0;
      if (data.size() <= 44 &&
          !mbedtls_base64_decode(buf, sizeof(buf), &size, (const uint8_t*)data.data(), data.size())) {
        int limit = decimal({reinterpret_cast<char*>(buf), size}, 100);
        preferences.limit = limit > 0 ? limit : 100;
      }
    }
    return true;
  }
  bool bitmap(int key, std::string_view data, std::string_view tag, bool paint) {
    if (key < 0 && paint) {
      stats.page_render_us = stats.page_usb_us = 0;
      stats.clear_at = esp_timer_get_time();
      pipeline.cancel(false);
      clear.begin(millis());
      showing_offline = false;
      return true;
    }
    if (paint) clear.replace(key);
    if (paint && showing_offline) {
      showing_offline = false;
      if (!pipeline.schedule(-1, {}, {}, true)) return false;
    }
    return pipeline.schedule(key, data, tag, paint);
  }
  bool packet(std::string_view line) {
    const auto previous = proto.pad;
    const bool registered = proto.registered;
    if (!proto.line(
            line, [this](const std::string& s) { return write(s); },
            [this](int i, std::string_view data, std::string_view tag, bool paint) {
              return bitmap(i, data, tag, paint);
            },
            [this](auto command, auto s) { return control(command, s); })) {
      // Re-register without IDs on loss of cache synchronization. Never
      // resolve a missing reference to a different picture.
      if (proto.cached || proto.cache_pending) proto.preview = false;
      return false;
    }
    const auto& pad = proto.pad;
    if (pad.locked != previous.locked || pad.rotation != previous.rotation) {
      ++input_epoch;
      clear = {};
      pipeline.cancel(false);
      showing_offline = false;
      if (pad.locked) {
        for (int i = 0; i < N; i++) canvas.pin_key(i, pad);
      } else if (!pipeline.schedule(-1, {}, {}, true)) return false;
      stats.lock = pad.locked;
    } else if (pad.locked && pad.dots != previous.dots) {
      for (int i = 0; i < N; i++)
        if (pad.symbol(i) == deckwire::PinPad::STATUS) canvas.pin_key(i, pad);
    }
    if (!registered && proto.registered) {
      ++input_epoch;
      if (ever_registered) ++stats.reconnects;
      ever_registered = true;
      if (showing_offline && !pipeline.schedule(-1, {}, {}, true)) return false;
      showing_offline = false;
      stats.format = static_cast<unsigned>(proto.format);
      int minor = deckwire::api_minor(proto.version);
      if (minor >= 0) stats.version = 1000 + minor;
      stats.preview = proto.cached;
      satellite_ok = true;
      diagnostics();
      advertise_update();
      ESP_LOGI(TAG, "Satellite registered, %s, bitmap IDs %s", deckwire::format_name(proto.format),
               proto.cached ? "enabled" : "disabled");
    }
    last_rx = millis();
    return !broken;
  }
  bool receive() {
    uint32_t now = millis();
    if (!valid_host || (!net && endpoint.hostname != "127.0.0.1") ||
        !presence.wanted(connected, keep_online, link.active(), now)) {
      if (link.active()) reset_link(true);
      return false;
    }
    if (!link.active()) {
      if ((int32_t)(now - retry) < 0) return false;
      if (!link.open(endpoint)) {
        retry = millis() + 5000;
        return false;
      }
      opened = last_rx = last_ping = millis();
    }
    // Reads are bounded by elapsed time as well as bytes. Service key edges
    // between chunks even under a continuous stream of image updates.
    char buf[1536];
    bool busy = false;
    auto start = esp_timer_get_time();
    for (int i = 0; i < 32 && !broken; i++) {
      int n = link.read(buf, sizeof buf);
      if (n <= 0) {
        if (n < 0) broken = true;
        break;
      }
      stats.bytes += n;
      busy = true;
      if (!lines.push({buf, (size_t)n}, [this](auto line) { return packet(line); })) broken = true;
      drain_keys();
      if (esp_timer_get_time() - start >= 3000) break;
    }
    now = millis();
    if (stats.clear_at && now - clear.started >= 5000) stats.clear_at = 0;
    auto blank = clear.due(now);
    for (int i = 0; i < N; ++i)
      if ((blank & (1u << i)) && !pipeline.schedule(i, {}, {}, true)) broken = true;
    if (pipeline.unhealthy()) {
      // A server may send artwork that doesn't fit the decoder's limits.
      // Request raw images on the next connection to this server.
      proto.preference = deckwire::Format::RGB;
      proto.preview = false;
      broken = true;
    }
    if (proto.registration_expired(opened, now)) {
      ESP_LOGW(TAG, "Satellite registration timed out");
      broken = true;
    }
    // Companion 5.1.5 expires idle TCP clients after five seconds.
    if (!broken && link.ready() && now - last_ping >= 1500) {
      write("PING deck\n");
      last_ping = now;
    }
    if (!broken && proto.registered &&
        (was_attached != connected || now - last_stats >= preferences.interval * 1000))
      diagnostics();
    if (broken || now - last_rx > 30000) reset_link();
    return busy;
  }
  void configure_mqtt() {
    if (mqtt) {
      esp_mqtt_client_stop(mqtt);
      esp_mqtt_client_destroy(mqtt);
      mqtt = nullptr;
    }
    mqtt_ok = false;
    broker = value(MQTT);
    if (broker.empty()) return;
    esp_mqtt_client_config_t cfg{};
    cfg.broker.address.hostname = broker.c_str();
    cfg.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
    cfg.broker.address.port = 1883;
    mqtt = esp_mqtt_client_init(&cfg);
    if (mqtt) {
      esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, mqtt_event, nullptr);
      esp_mqtt_client_start(mqtt);
    }
  }
  void process(Event e) {
    if (e.epoch != input_epoch.load()) return;
    if (e.down || e.physical) {
      auto wait = static_cast<uint32_t>(esp_timer_get_time()) - e.queued;
      if (wait > stats.key_wait_us) stats.key_wait_us = wait;
    }
    int i = e.key;
    if (i == N) {
      auto message = proto.navigate(e.down);
      if (!message.empty()) write(message);
      return;
    }
    if (e.down)
      held |= 1u << i;
    else
      held &= ~(1u << i);
    if (!host.empty()) {
      auto message = proto.input(i, e.down, e.physical);
      if (!message.empty()) write(message);
      return;
    }
    tile(i);
    if (mqtt && mqtt_ok) {
      std::string topic = "deckz/key/" + std::to_string(i + 1);
      esp_mqtt_client_enqueue(mqtt, topic.c_str(), e.down ? "DOWN" : "UP", 0, 1, 0, true);
    }
    if (!e.down) return;
    auto cfg = value(i);
    auto sep = cfg.find('|');
    if (sep != std::string::npos && cfg.compare(sep + 1, 7, "http://") == 0) {
      Post p{};
      p.index = i;
      snprintf(p.url, sizeof p.url, "%s", cfg.c_str() + sep + 1);
      if (!xQueueSend(posts, &p, 0)) ESP_LOGW(TAG, "Webhook queue full");
    }
  }
  void update_display() {
    using Stage = deckwire::IdleDisplay::Stage;
    const uint64_t now = esp_timer_get_time() / 1000;
    const auto count = attachments.load();
    const bool attached = connected.load();
    if (count != seen_attach) {
      seen_attach = count;
      display.reset(now);
    }
    // Keep the last surface settings during a transport outage. Redraws,
    // brightness commands and reconnects are not physical activity.
    if (proto.registered && preferences.brightness >= 0) {
      display_base = preferences.level(proto.pad.locked);
      idle = preferences.idle;
      if (!proto.modern) idle.dim_after = idle.sleep_after = 0;
    }
    const bool managed = attached && display_base >= 0;
    if (managed) set_brightness(display.tick(now, display_base, idle));
    const bool blank = managed && display.black();
    if (blank != blackout) {
      blackout = blank;
      size_t size = blank ? canvas.encode_bitmap({}) : 0;
      set_blackout(blank, canvas.image(), size);
    }
    if (!attached) stats.display = "No USB";
    else if (host.empty()) stats.display = "Standalone";
    else if (!managed) stats.display = "Waiting";
    else if (display.stage() == Stage::Sleeping) stats.display = "Sleeping";
    else if (display.stage() == Stage::Dimmed) stats.display = "Dimmed";
    else stats.display = "Active";
  }
  void drain_keys() {
    Snapshot snapshot;
    while (read_event(snapshot)) {
      auto changes = display.physical(snapshot.mask, esp_timer_get_time() / 1000, idle.wake_only);
      if (snapshot.epoch != input_epoch) continue;
      for (int i = 0; i < N; ++i) {
        if (changes & (1u << i))
          process({snapshot.epoch, snapshot.queued, (uint8_t)i, bool(snapshot.mask & (1u << i)), true});
      }
    }
    Event e;
    while (xQueueReceive(keys_out, &e, 0)) {
      process(e);
      if (e.key < N) {
        e.down = false;
        process(e);
      }
    }
  }

  void run() {
    using namespace deckwire;
    lines.data = static_cast<char*>(heap_caps_malloc(MAX_LINE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!lines.data || !canvas.init() || !pipeline.start()) {
      ESP_LOGE(TAG, "Cannot start image pipeline");
      return;
    }
    network_task = xTaskGetCurrentTaskHandle();
    for (;;) {
      unsigned dirty = updates.exchange(0);
      if ((dirty & (1u << SAT)) ||
          (!host.empty() && (dirty & ((1u << FORMAT) | (1u << PREVIEW))))) {
        auto next_host = value(SAT);
        if (next_host != host) {
          if (!host.empty()) set_brightness(100);
          display.reset(esp_timer_get_time() / 1000);
          display_base = -1;
          host = next_host;
        }
        valid_host = endpoint.parse(host);
        reset_link(true);
        auto format = value(FORMAT);
        proto.preference = format == "RGB" ? Format::RGB : format == "PNG" ? Format::PNG :
                           format == "WebP" ? Format::WEBP : Format::AUTO;
        proto.preview = value(PREVIEW) == "1";
        if (host.empty()) {
          showing_offline = false;
          dirty |= (1u << N) - 1;
        } else if (!valid_host) ESP_LOGW(TAG, "Invalid Companion endpoint");
      }
      if (dirty & (1u << VIRTUAL)) keep_online = value(VIRTUAL) == "1";
      if (dirty & (1u << NOTICE)) advertise_update();
      if (dirty & (1u << MQTT)) configure_mqtt();
      if (host.empty())
        for (int i = 0; i < N; i++)
          if (dirty & (1u << i)) {
            override_label[i].clear();
            tile(i);
          }
      Label l;
      while (xQueueReceive(labels, &l, 0))
        if (host.empty()) {
          override_label[l.key] = l.text;
          tile(l.key);
        }
      drain_keys();
      bool busy = receive();
      update_display();
      if (millis() - last_sample >= 1000) {
        stats.free_internal = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        stats.free_external = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
        stats.net_stack = uxTaskGetStackHighWaterMark(nullptr);
        last_sample = millis();
      }
      if (busy) taskYIELD();
      else ulTaskNotifyTake(pdTRUE, std::max<TickType_t>(1, pdMS_TO_TICKS(5)));
    }
  }
};
void run_network(void*) {
  uint8_t mac[6]{};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char id[32];
  snprintf(id, sizeof id, "deckz-%02x%02x%02x", mac[3], mac[4], mac[5]);
  static Runtime runtime(id);
  runtime.run();
  vTaskDelete(nullptr);
}
}  // namespace
void DeckBridge::setup() {
  start_usb();
  keys_out = xQueueCreate(64, sizeof(Event));
  posts = xQueueCreate(6, sizeof(Post));
  labels = xQueueCreate(24, sizeof(Label));
  if (!keys_out || !posts || !labels ||
      xTaskCreate(webhook, "deck_http", 6144, nullptr, 1, nullptr) != pdPASS ||
      xTaskCreate(run_network, "deck_net", 12288, nullptr, 2, nullptr) != pdPASS)
    mark_failed();
}
void DeckBridge::configure(unsigned slot, const std::string& v) {
  if (slot >= settings.size() || v.size() > 255) return;
  std::lock_guard<std::mutex> g(cfg_lock);
  if (settings[slot] == v) return;
  settings[slot] = v;
  updates.fetch_or(1u << slot);
  wake_network();
}
void DeckBridge::tap(unsigned k) {
  if (k < N) enqueue(k, true, false);
}
void DeckBridge::navigate(bool forward) { enqueue(N, forward, false); }
std::string DeckBridge::image_format() const {
  if (!satellite_ok) return "offline";
  return deckwire::format_name(static_cast<deckwire::Format>(stats.format.load()));
}
std::string DeckBridge::session() const {
  unsigned n = stats.version.load();
  return n ? "1." + std::to_string(n - 1000) : (satellite_ok ? "legacy" : "offline");
}
bool DeckBridge::satellite() const { return satellite_ok; }
bool DeckBridge::broker() const { return mqtt_ok; }
void DeckBridge::loop() {
  net = network::is_connected();
}
}  // namespace esphome::deck_bridge
