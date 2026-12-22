#include "standalone.h"
#include "workers.h"
#include "capabilities.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "mqtt_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <cstring>
#include <utility>

namespace esphome::deck_bridge {
namespace {
constexpr auto TAG = "deck.standalone";
QueueHandle_t posts, labels;
esp_mqtt_client_handle_t mqtt;
std::atomic<bool> mqtt_ok{};

struct Post {
  char url[256];
  int index;
  unsigned epoch;
};
void webhook(void*) {
  Post p;
  for (;;) {
    if (!xQueueReceive(posts, &p, portMAX_DELAY)) continue;
    if (p.epoch != current_input_epoch()) continue;
    if (!network_available() && strncmp(p.url, "http://127.0.0.1:", 17)) continue;
    esp_http_client_config_t config{};
    config.url = p.url;
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 2500;
    config.disable_auto_redirect = true;
    auto h = esp_http_client_init(&config);
    if (!h) {
      ESP_LOGW(TAG, "Cannot initialize webhook for key %d", p.index + 1);
      continue;
    }
    char data[64];
    int n = snprintf(data, sizeof data, "{\"key\":%d,\"pressed\":true}", p.index + 1);
    auto ok = [&](const char* operation, esp_err_t err) {
      if (err == ESP_OK) return true;
      ESP_LOGW(TAG, "Webhook key %d %s failed: %s", p.index + 1, operation, esp_err_to_name(err));
      return false;
    };
    if (ok("header", esp_http_client_set_header(h, "Content-Type", "application/json")) &&
        ok("body", esp_http_client_set_post_field(h, data, n)) &&
        ok("send", esp_http_client_perform(h)))
      ESP_LOGI(TAG, "Webhook key %d status %d", p.index + 1, esp_http_client_get_status_code(h));
    esp_http_client_cleanup(h);
  }
}

void mqtt_event(void*, esp_event_base_t, int32_t id, void* ptr) {
  auto* e = static_cast<esp_mqtt_event_handle_t>(ptr);
  if (id == MQTT_EVENT_CONNECTED) {
    mqtt_ok = esp_mqtt_client_subscribe(e->client, "deckz/label/+", 1) >= 0;
    if (!mqtt_ok) ESP_LOGW(TAG, "Cannot subscribe to label updates");
  } else if (id == MQTT_EVENT_DISCONNECTED)
    mqtt_ok = false;
  else if (id == MQTT_EVENT_DATA && e->topic && e->topic_len > 0 &&
           e->data_len >= 0 && e->data_len <= 10 && e->total_data_len == e->data_len) {
    constexpr std::string_view prefix = "deckz/label/";
    std::string_view topic(e->topic, e->topic_len);
    if (topic.substr(0, prefix.size()) != prefix) return;
    auto suffix = topic.substr(prefix.size());
    const int key = deckwire::decimal(suffix, deckwire::KEY_COUNT);
    if (key < 1 || suffix.front() == '0') return;
    Label label{};
    label.key = key - 1;
    if (e->data_len) memcpy(label.text, e->data, e->data_len);
    if (!xQueueSend(labels, &label, 0)) ESP_LOGW(TAG, "Label queue full");
    wake_network();
  }
}
}  // namespace

bool prepare_standalone(Startup& startup) {
  posts = xQueueCreate(6, sizeof(Post));
  labels = xQueueCreate(24, sizeof(Label));
  return posts && labels && startup.create_task<webhook>("deck_http", 6144, 1);
}
void discard_standalone() {
  if (posts) vQueueDelete(posts);
  if (labels) vQueueDelete(labels);
  posts = labels = nullptr;
}

bool broker_online() { return mqtt_ok; }
bool read_label(Label& label) { return xQueueReceive(labels, &label, 0) == pdTRUE; }

void configure_mqtt(const std::string& hostname) {
  if (mqtt) {
    esp_mqtt_client_stop(mqtt);
    esp_mqtt_client_destroy(mqtt);
    mqtt = nullptr;
  }
  mqtt_ok = false;
  xQueueReset(labels);
  if (hostname.empty()) return;
  esp_mqtt_client_config_t cfg{};
  cfg.broker.address.hostname = hostname.c_str();
  cfg.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
  cfg.broker.address.port = 1883;
  mqtt = esp_mqtt_client_init(&cfg);
  if (!mqtt) {
    ESP_LOGW(TAG, "Cannot initialize MQTT client");
    return;
  }
  const char* step = "event registration";
  auto result = esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, mqtt_event, nullptr);
  if (result == ESP_OK) {
    step = "start";
    result = esp_mqtt_client_start(mqtt);
  }
  if (result != ESP_OK) {
    ESP_LOGW(TAG, "MQTT %s failed: %s", step, esp_err_to_name(result));
    esp_mqtt_client_destroy(mqtt);
    mqtt = nullptr;
  }
}

KeySetting parse_key_setting(std::string text) {
  const auto sep = text.find('|');
  std::string url;
  if (sep != text.npos) {
    if (text.compare(sep + 1, 7, "http://") == 0 && text.size() > sep + 8 &&
        text.find_first_of("\r\n", sep + 1) == text.npos)
      url = text.substr(sep + 1);
    text.resize(sep);
  }
  return {std::move(text), std::move(url)};
}

void standalone_key(int i, bool down, const std::string& webhook_url) {
  if (mqtt && mqtt_ok) {
    std::string topic = "deckz/key/" + std::to_string(i + 1);
    if (esp_mqtt_client_enqueue(mqtt, topic.c_str(), down ? "DOWN" : "UP", 0, 1, 0, true) < 0)
      ESP_LOGW(TAG, "Cannot queue MQTT event for key %d", i + 1);
  }
  if (down && !webhook_url.empty()) {
    Post p{};
    p.index = i;
    p.epoch = current_input_epoch();
    snprintf(p.url, sizeof p.url, "%s", webhook_url.c_str());
    if (!xQueueSend(posts, &p, 0)) ESP_LOGW(TAG, "Webhook queue full");
  }
}
}  // namespace esphome::deck_bridge
