#include "deck_bridge.h"
#include "render.h"
#include "esphome/components/network/util.h"
#include "esp_http_client.h"
#include "mqtt_client.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <mutex>
#include <array>
namespace esphome::deck_bridge {
namespace {
constexpr int N = 15;
constexpr int SAT = N, MQTT = N + 1;
static const char* TAG = "deck.net";
// Events queued on one screen must not turn into actions on the next.
std::atomic<unsigned> input_epoch{};
struct Event {
  unsigned epoch;
  uint8_t key;
  bool down, physical;
};
QueueHandle_t keys_out, posts, labels;
std::atomic<bool> net{}, satellite_ok{}, mqtt_ok{};
std::mutex cfg_lock;
std::array<std::string, N + 2> settings;
std::atomic<unsigned> updates{(1u << (N + 2)) - 1};
std::string value(int i) {
  std::lock_guard<std::mutex> g(cfg_lock);
  return settings[i];
}
void enqueue(int key, bool down, bool physical) {
  Event e{input_epoch.load(), (uint8_t)key, down, physical};
  if (keys_out && !xQueueSend(keys_out, &e, 0)) ESP_LOGW(TAG, "Event queue full");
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
int dial(const std::string& host) {
  addrinfo hint{}, *list = nullptr;
  hint.ai_family = AF_INET;
  hint.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), "16622", &hint, &list) != 0) return -1;
  int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock >= 0) {
    timeval timeout = {1, 0};
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
    if (connect(sock, list->ai_addr, list->ai_addrlen) < 0) {
      close(sock);
      sock = -1;
    }
  }
  freeaddrinfo(list);
  return sock;
}
struct Runtime {
  Canvas canvas;
  deckwire::Protocol proto;
  std::array<std::string, N> override_label;
  std::string host, broker, line;
  esp_mqtt_client_handle_t mqtt = nullptr;
  int sock = -1;
  uint32_t opened = 0, last_rx = 0, last_ping = 0, retry = 0;
  uint16_t held = 0;
  bool broken = false;
  explicit Runtime(std::string id) : proto(id) {}
  void tile(int i) {
    canvas.tile(i, override_label[i].empty() ? value(i) : override_label[i], held & (1u << i));
  }
  void reset_link() {
    if (sock >= 0) close(sock);
    sock = -1;
    line.clear();
    broken = false;
    satellite_ok = false;
    if (proto.pad.locked)
      for (int i = 0; i < N; i++) canvas.bitmap(i, {});
    proto.reset();
    ++input_epoch;
    retry = millis() + 4000;
  }
  bool write(const std::string& s) {
    size_t n = 0;
    while (n < s.size()) {
      int sent = send(sock, s.data() + n, s.size() - n, 0);
      if (sent <= 0) {
        broken = true;
        return false;
      }
      n += sent;
    }
    return true;
  }
  void packet() {
    const auto previous = proto.pad;
    if (!proto.line(
            line, [this](const std::string& s) { return write(s); },
            [this](int i, std::string_view data) {
              if (i < 0) {
                for (int k = 0; k < N; k++) canvas.bitmap(k, {});
              } else if (!canvas.bitmap(i, data))
                ESP_LOGW(TAG, "Invalid bitmap key %d", i);
            }))
      broken = true;
    const auto& pad = proto.pad;
    if (pad.locked != previous.locked || pad.rotation != previous.rotation) {
      // Companion redraws the page after unlock. Remove every cached
      // digit first, including on keys that have no page assignment.
      for (int i = 0; i < N; i++) {
        if (pad.locked) canvas.pin_key(i, pad);
        else canvas.bitmap(i, {});
      }
      ++input_epoch;
    } else if (pad.locked && pad.dots != previous.dots) {
      for (int i = 0; i < N; i++)
        if (pad.symbol(i) == deckwire::PinPad::STATUS) canvas.pin_key(i, pad);
    }
    satellite_ok = proto.registered;
    last_rx = millis();
    line.clear();
  }
  void receive() {
    if ((!net && host != "127.0.0.1") || host.empty()) {
      if (sock >= 0) reset_link();
      return;
    }
    uint32_t now = millis();
    if (sock < 0) {
      if ((int32_t)(now - retry) < 0) return;
      sock = dial(host);
      retry = now + 5000;
      if (sock < 0) return;
      opened = last_rx = last_ping = millis();
    }
    char buf[1536];
    for (int i = 0; i < 16 && !broken; i++) {
      int n = recv(sock, buf, sizeof buf, MSG_DONTWAIT);
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
      if (n <= 0) {
        broken = true;
        break;
      }
      for (int j = 0; j < n && !broken; j++) {
        if (buf[j] == '\n')
          packet();
        else if (line.size() >= deckwire::MAX_LINE)
          broken = true;
        else
          line += buf[j];
      }
    }
    now = millis();
    if (proto.registration_expired(opened, now)) {
      ESP_LOGW(TAG, "Satellite registration timed out, reconnecting");
      reset_link();
      return;
    }
    // Companion 5.1.5 expires idle TCP clients after five seconds.
    if (now - last_ping >= 1500) {
      write("PING deck\n");
      last_ping = now;
    }
    if (broken || now - last_rx > 30000) reset_link();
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
    int i = e.key;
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
  void run() {
    if (!canvas.init()) {
      ESP_LOGE(TAG, "No PSRAM for canvas");
      return;
    }
    for (;;) {
      unsigned dirty = updates.exchange(0);
      if (dirty & (1u << SAT)) {
        reset_link();
        host = value(SAT);
        if (host.empty())
          dirty |= (1u << N) - 1;
        else
          for (int i = 0; i < N; i++) canvas.bitmap(i, {});
      }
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
      Event e;
      while (xQueueReceive(keys_out, &e, 0)) process(e);
      receive();
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
};
void run_network(void*) {
  uint8_t mac[6]{};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char id[32];
  snprintf(id, sizeof id, "deckz-%02x%02x%02x", mac[3], mac[4], mac[5]);
  Runtime runtime(id);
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
}
void DeckBridge::tap(unsigned k) {
  if (k < N) {
    enqueue(k, true, false);
    enqueue(k, false, false);
  }
}
bool DeckBridge::satellite() const { return satellite_ok; }
bool DeckBridge::broker() const { return mqtt_ok; }
void DeckBridge::loop() {
  net = network::is_connected();
  uint16_t next;
  while (read_event(next)) {
    for (int i = 0; i < N; i++)
      if ((next ^ mask_) & (1u << i)) enqueue(i, next & (1u << i), true);
    mask_ = next;
  }
}
}  // namespace esphome::deck_bridge
