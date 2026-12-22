#include "deck_bridge.h"
#include "workers.h"
#include "standalone.h"
#include "pipeline.h"
#include "framing.h"
#include "transport.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esphome/components/network/util.h"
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
static std::atomic<unsigned> input_epoch{};
unsigned current_input_epoch() { return input_epoch.load(); }
static std::atomic<TaskHandle_t> network_task{};
void wake_network() {
  if (auto task = network_task.load()) xTaskNotifyGive(task);
}
namespace {
constexpr int KEY_COUNT = deckwire::KEY_COUNT;
enum Setting : unsigned { SAT = KEY_COUNT, MQTT, FORMAT, PREVIEW, VIRTUAL, NOTICE, SLOTS };
static_assert(SLOTS < 32);
static const char* TAG = "deck.net";
// Events queued on one screen must not turn into actions on the next.
struct Command {
  enum class Kind : uint8_t { Tap, PreviousPage, NextPage };
  unsigned epoch;
  uint32_t queued;
  Kind kind;
  uint8_t key;
};
QueueHandle_t commands;
std::atomic<bool> net{};
std::mutex cfg_lock;
std::array<std::string, SLOTS> settings;
std::atomic<unsigned> updates{(1u << SLOTS) - 1};
std::string value(int i) {
  std::lock_guard<std::mutex> g(cfg_lock);
  return settings[i];
}
bool enqueue(Command::Kind kind, uint8_t key = 0) {
  if (!commands) return false;
  Command command{current_input_epoch(), static_cast<uint32_t>(esp_timer_get_time()), kind, key};
  if (!xQueueSend(commands, &command, 0)) {
    ++stats.dropped;
    ESP_LOGW(TAG, "Event queue full");
    return false;
  }
  wake_network();
  return true;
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
  std::array<std::string, KEY_COUNT> override_label;
  std::string host;
  uint32_t opened = 0, last_rx = 0, last_ping = 0, last_stats = 0, last_sample = 0;
  int64_t retry_us = 0;
  uint16_t held = 0;
  bool valid_host = false, keep_online = false, broken = false, was_attached = false;
  bool showing_offline = false, ever_registered = false;
  explicit Runtime(std::string id) : proto(std::move(id)) {}

  void tile(int i, const KeySetting& config) {
    canvas.tile(i, override_label[i].empty() ? config.label : override_label[i], held & (1u << i));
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
    stats.clear_session();
    clear = {};
    pipeline.reset_session();
    proto.reset();
    preferences = {};
    held = 0;
    ++input_epoch;
    retry_us = intentional ? 0 : esp_timer_get_time() + 4000000;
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
  void publish_diagnostics() {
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
  bool control(const deckwire::Control& command) {
    using Kind = deckwire::Control::Kind;
    switch (command.kind) {
      case Kind::Evict:
      case Kind::EvictAll:
        return pipeline.evict(command.kind == Kind::EvictAll, command.data);
      case Kind::Clear:
        stats.page_render_us = stats.page_usb_us = 0;
        stats.clear_at = esp_timer_get_time();
        pipeline.cancel_pending();
        clear.begin(millis());
        showing_offline = false;
        break;
      case Kind::Brightness: preferences.brightness = command.level; break;
      case Kind::DeviceConfig: preferences.configure_device(command.data); break;
      case Kind::Limit: preferences.configure_limit(command.data); break;
    }
    return true;
  }
  bool bitmap(int key, std::string_view data, std::string_view tag, bool paint) {
    if (paint) clear.replace(key);
    if (paint && showing_offline) {
      showing_offline = false;
      if (!pipeline.clear_grid()) return false;
    }
    return pipeline.schedule(key, data, tag, paint);
  }
  bool apply_pad_transition(const deckwire::PinPad& previous) {
    const auto& pad = proto.pad;
    if (pad.locked != previous.locked || pad.rotation != previous.rotation) {
      ++input_epoch;
      clear = {};
      pipeline.cancel_pending();
      showing_offline = false;
      if (pad.locked) {
        for (int i = 0; i < KEY_COUNT; i++) canvas.pin_key(i, pad);
      } else if (!pipeline.clear_grid()) return false;
      stats.lock = pad.locked;
    } else if (pad.locked && pad.dots != previous.dots) {
      for (int i = 0; i < KEY_COUNT; i++)
        if (pad.symbol(i) == deckwire::PinPad::STATUS) canvas.pin_key(i, pad);
    }
    return true;
  }
  bool on_registered() {
    ++input_epoch;
    if (ever_registered) ++stats.reconnects;
    ever_registered = true;
    if (showing_offline && !pipeline.clear_grid()) return false;
    showing_offline = false;
    stats.report_link(deckwire::api_minor(proto.version), proto.format, proto.cached);
    publish_diagnostics();
    advertise_update();
    ESP_LOGI(TAG, "Satellite registered, %s, bitmap IDs %s", deckwire::format_name(proto.format),
             proto.cached ? "enabled" : "disabled");
    return true;
  }
  bool packet(std::string_view line) {
    const auto previous = proto.pad;
    const bool registered = proto.registered;
    if (!proto.line(
            line, [this](const std::string& s) { return write(s); },
            [this](int i, std::string_view data, std::string_view tag, bool paint) {
              return bitmap(i, data, tag, paint);
            },
            [this](const deckwire::Control& command) { return control(command); })) {
      // Re-register without IDs on loss of cache synchronization. Never
      // resolve a missing reference to a different picture.
      if (proto.cached || proto.cache_pending) proto.preview = false;
      return false;
    }
    if (!apply_pad_transition(previous)) return false;
    if (!registered && proto.registered && !on_registered()) return false;
    last_rx = millis();
    return !broken;
  }
  bool ensure_link() {
    if (!valid_host || (!net && endpoint.hostname != "127.0.0.1") ||
        !presence.wanted(connected, keep_online, link.active(), millis())) {
      if (link.active()) reset_link(true);
      return false;
    }
    if (!link.active()) {
      if (esp_timer_get_time() < retry_us) return false;
      if (!link.open(endpoint)) {
        retry_us = esp_timer_get_time() + 5000000;
        return false;
      }
      opened = last_rx = last_ping = millis();
    }
    return true;
  }
  bool read_packets() {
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
    return busy;
  }
  void maintain_display(uint32_t now) {
    if (stats.clear_at && now - clear.started >= 5000) stats.clear_at = 0;
    auto blank = clear.due(now);
    for (int i = 0; i < KEY_COUNT; ++i)
      if ((blank & (1u << i)) && !pipeline.schedule(i, {}, {}, true)) broken = true;
    if (pipeline.take_decode_failure()) {
      // A server may send artwork that doesn't fit the decoder's limits.
      // Request raw images on the next connection to this server.
      proto.preference = deckwire::Format::RGB;
      proto.preview = false;
      broken = true;
    }
  }
  void maintain_link(uint32_t now) {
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
      publish_diagnostics();
    if (broken || now - last_rx > 30000) reset_link();
  }
  void key_event(int key, bool down, bool physical) {
    if (!host.empty()) {
      auto message = proto.input(key, down, physical);
      if (!message.empty()) write(message);
      return;
    }
    const auto bit = 1u << key;
    if (down) held |= bit;
    else if (held & bit) held &= ~bit;
    else return;  // A release from the previous mode has no local press.
    const auto config = parse_key_setting(value(key));
    tile(key, config);
    standalone_key(key, down, config.webhook);
  }
  void update_display() {
    using Stage = deckwire::IdleDisplay::Stage;
    const uint64_t now = esp_timer_get_time() / 1000;
    const auto count = attachments.load();
    const bool attached = connected.load();
    if (count != seen_attach) {
      seen_attach = count;
      display.restart(now);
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
      if (snapshot.epoch != current_input_epoch() || !changes) continue;
      stats.record_delay(esp_timer_get_time(), snapshot.queued);
      for (int i = 0; i < KEY_COUNT; ++i)
        if (changes & (1u << i)) key_event(i, snapshot.mask & (1u << i), true);
    }
    Command command;
    while (xQueueReceive(commands, &command, 0)) {
      if (command.epoch != current_input_epoch()) continue;
      stats.record_delay(esp_timer_get_time(), command.queued);
      if (command.kind != Command::Kind::Tap) {
        auto message = proto.navigate(command.kind == Command::Kind::NextPage);
        if (!message.empty()) write(message);
      } else if (!display.held(command.key)) {
        // A virtual tap cannot release a key still held on the physical Deck.
        key_event(command.key, true, false);
        key_event(command.key, false, false);
      }
    }
  }

  bool apply_companion_settings() {
    auto next_host = value(SAT);
    if (next_host != host) {
      if (host.empty()) {
        for (int i = 0; i < KEY_COUNT; ++i)
          if (held & (1u << i)) standalone_key(i, false, {});
      } else set_brightness(100);
      display.restart(esp_timer_get_time() / 1000);
      display_base = -1;
      host = next_host;
    }
    valid_host = endpoint.parse(host);
    reset_link(true);
    proto.preference = deckwire::parse_format(value(FORMAT)).value_or(deckwire::Format::AUTO);
    proto.preview = value(PREVIEW) == "1";
    if (!host.empty() && !valid_host) ESP_LOGW(TAG, "Invalid Companion endpoint");
    if (host.empty()) showing_offline = false;
    return host.empty();
  }
  void apply_settings(unsigned dirty) {
    constexpr unsigned all_keys = (1u << KEY_COUNT) - 1;
    const bool changed = (dirty & (1u << SAT)) ||
                         (!host.empty() && (dirty & ((1u << FORMAT) | (1u << PREVIEW))));
    if (changed && apply_companion_settings()) dirty |= all_keys;
    if (dirty & (1u << VIRTUAL)) keep_online = value(VIRTUAL) == "1";
    if (dirty & (1u << NOTICE)) advertise_update();
    if (dirty & (1u << MQTT)) {
      configure_mqtt(value(MQTT));
      dirty |= all_keys;  // Labels belong to the previous broker.
    }
    if (host.empty())
      for (int i = 0; i < KEY_COUNT; i++)
        if (dirty & (1u << i)) {
          override_label[i].clear();
          tile(i, parse_key_setting(value(i)));
        }
  }
  void drain_labels() {
    Label l;
    while (read_label(l))
      if (host.empty()) {
        override_label[l.key] = l.text;
        tile(l.key, parse_key_setting(value(l.key)));
      }
  }
  ~Runtime() { heap_caps_free(lines.data); }
  static void task(void* arg) { static_cast<Runtime*>(arg)->run(); }
  bool prepare(Startup& startup) {
    lines.data = static_cast<char*>(heap_caps_malloc(deckwire::MAX_LINE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return lines.data && canvas.init() && pipeline.prepare(startup) &&
           startup.create_task<task>("deck_net", 12288, 2, this);
  }
  void run() {
    network_task = xTaskGetCurrentTaskHandle();
    for (;;) {
      auto dirty = updates.exchange(0);
      if (dirty) apply_settings(dirty);
      drain_labels();
      drain_keys();
      bool busy = false;
      if (ensure_link()) {
        busy = read_packets();
        uint32_t now = millis();
        maintain_display(now);
        maintain_link(now);
      }
      update_display();
      if (millis() - last_sample >= 1000) {
        stats.min_free_internal = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        stats.min_free_external = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
        stats.net_stack = uxTaskGetStackHighWaterMark(nullptr);
        last_sample = millis();
      }
      if (busy) taskYIELD();
      else ulTaskNotifyTake(pdTRUE, std::max<TickType_t>(1, pdMS_TO_TICKS(5)));
    }
  }
};
}  // namespace
bool network_available() { return net.load(); }
void DeckBridge::setup() {
  uint8_t mac[6]{};
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
    ESP_LOGE(TAG, "Cannot identify surface");
    mark_failed();
    return;
  }
  char id[32];
  snprintf(id, sizeof id, "deckz-%02x%02x%02x", mac[3], mac[4], mac[5]);
  static std::optional<Runtime> runtime;
  Startup startup;
  commands = xQueueCreate(64, sizeof(Command));
  if (commands && runtime.emplace(id).prepare(startup) &&
      prepare_standalone(startup) && prepare_usb(startup)) {
    startup.launch();
    return;
  }
  ESP_LOGE(TAG, "Cannot start bridge workers");
  discard_standalone();
  runtime.reset();
  if (commands) vQueueDelete(commands);
  commands = nullptr;
  mark_failed();
}
static bool configure(unsigned slot, const std::string& v) {
  if (slot >= settings.size() || v.size() > 255 || v.find('\0') != v.npos) return false;
  std::lock_guard<std::mutex> g(cfg_lock);
  if (settings[slot] == v) return true;
  settings[slot] = v;
  updates.fetch_or(1u << slot);
  wake_network();
  return true;
}
bool DeckBridge::set_key(unsigned key, const std::string& text) {
  return key < KEY_COUNT && configure(key, text);
}
bool DeckBridge::set_companion_host(const std::string& host) { return configure(SAT, host); }
bool DeckBridge::set_mqtt_host(const std::string& host) { return configure(MQTT, host); }
bool DeckBridge::set_bitmap_format(const std::string& format) {
  return deckwire::parse_format(format) && configure(FORMAT, format);
}
void DeckBridge::set_cache_preview(bool enabled) { configure(PREVIEW, enabled ? "1" : "0"); }
void DeckBridge::set_keep_online(bool enabled) { configure(VIRTUAL, enabled ? "1" : "0"); }
bool DeckBridge::set_notice_url(const std::string& url) { return configure(NOTICE, url); }
bool DeckBridge::online() const { return connected; }
const Diagnostics& DeckBridge::diagnostics() const { return stats; }
int DeckBridge::brightness() const { return applied_level; }
unsigned DeckBridge::level_errors() const { return brightness_errors; }
unsigned DeckBridge::drops() const { return snapshot_drops + stats.dropped; }
unsigned DeckBridge::count() const { return attachments; }
unsigned DeckBridge::images() const { return rendered; }
void DeckBridge::reconnect() { request_reset(); }
bool DeckBridge::tap(unsigned k) {
  return k < KEY_COUNT && enqueue(Command::Kind::Tap, k);
}
bool DeckBridge::navigate(bool forward) {
  return enqueue(forward ? Command::Kind::NextPage : Command::Kind::PreviousPage);
}
std::string DeckBridge::image_format() const {
  if (!stats.registered) return "offline";
  return deckwire::format_name(stats.format.load());
}
std::string DeckBridge::session() const { return stats.session(); }
bool DeckBridge::satellite() const { return stats.registered; }
bool DeckBridge::broker() const { return broker_online(); }
void DeckBridge::loop() {
  net = network::is_connected();
}
}  // namespace esphome::deck_bridge
