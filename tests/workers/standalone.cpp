#include "platform.h"
#include "standalone.h"
#include <string_view>

constexpr int HTTP_METHOD_POST = 1, MQTT_TRANSPORT_OVER_TCP = 2;
constexpr int MQTT_EVENT_ANY = -1, MQTT_EVENT_CONNECTED = 1, MQTT_EVENT_DISCONNECTED = 2, MQTT_EVENT_DATA = 3;
using esp_mqtt_client_handle_t = void*;
struct esp_mqtt_client_config_t {
  struct { struct { const char* hostname; int transport, port; } address; } broker;
};
struct Event { void* client; const char *topic, *data; int topic_len, data_len, total_data_len; };
using esp_mqtt_event_handle_t = Event*;
struct esp_http_client_config_t { const char* url; int method, timeout_ms; bool disable_auto_redirect; };

static std::vector<std::string> messages;
static std::string post_url, body;
static int requests, clients;
static void* esp_mqtt_client_init(esp_mqtt_client_config_t*) {
  return host::fail == "mqtt" ? nullptr : &messages;
}
static int esp_mqtt_client_register_event(void*, int, void (*)(void*, const char*, int32_t, void*), void*) {
  return host::fail == "register" ? -1 : ESP_OK;
}
static int esp_mqtt_client_start(void*) { return host::fail == "start" ? -1 : ESP_OK; }
static void esp_mqtt_client_stop(void*) {}
static void esp_mqtt_client_destroy(void*) {}
static int esp_mqtt_client_subscribe(void*, std::string_view topic, int) {
  assert(topic == "deckz/label/+");
  return host::fail == "subscribe" ? -1 : 0;
}
static int esp_mqtt_client_enqueue(void*, const char* topic, const char* edge, int, int, int, bool) {
  if (host::fail == "enqueue") return -1;
  messages.emplace_back(std::string(topic) + " " + edge);
  return 1;
}
static void* esp_http_client_init(esp_http_client_config_t* cfg) {
  assert(cfg->method == HTTP_METHOD_POST && cfg->disable_auto_redirect);
  if (host::fail == "init") return nullptr;
  ++clients;
  post_url = cfg->url;
  return &post_url;
}
static int esp_http_client_set_header(void*, const char*, const char*) {
  return host::fail == "header" ? -1 : ESP_OK;
}
static int esp_http_client_set_post_field(void*, const char* data, int n) {
  body.assign(data, n);
  return host::fail == "body" ? -1 : ESP_OK;
}
static int esp_http_client_perform(void*) {
  if (host::fail == "send") return -1;
  ++requests;
  return ESP_OK;
}
static int esp_http_client_get_status_code(void*) { return 200; }
static void esp_http_client_cleanup(void*) { --clients; }

#include "../../components/deck_bridge/standalone.cpp"
using namespace esphome::deck_bridge;

void check_broker() {
  for (auto entry : {"label", "label|", "label|https://example.test", "label|http://",
                     "label|http://example.test/\r\n"}) {
    auto key = parse_key_setting(entry);
    assert(key.label == "label" && key.webhook.empty());
  }
  auto setting = parse_key_setting("label|http://button.example.test/action");
  assert(setting.label == "label" && setting.webhook == "http://button.example.test/action");
  for (auto fault : {"init", "header", "body", "send"}) {
    host::fail = fault;
    host::log.clear();
    standalone_key(0, true, setting.webhook);
    host::run("deck_http");
    assert(!requests && !clients && !host::log.empty());
  }
  for (auto fault : {"mqtt", "register", "start", ""}) {
    host::fail = fault;
    host::log.clear();
    configure_mqtt("broker.example.test");
    assert((mqtt != nullptr) == host::fail.empty());
    assert(host::log.empty() == host::fail.empty());
  }
  Event e{mqtt, nullptr, "TEST", 0, 4, 4};
  host::fail = "subscribe";
  mqtt_event(nullptr, nullptr, MQTT_EVENT_CONNECTED, &e);
  assert(!broker_online());
  host::fail.clear();
  mqtt_event(nullptr, nullptr, MQTT_EVENT_CONNECTED, &e);
  assert(broker_online());
  host::fail = "enqueue";
  standalone_key(0, true, {});
  assert(messages.empty());
  host::fail.clear();
  for (auto topic : {"bogus/label/1", "deckz/label/", "deckz/label/0", "deckz/label/01",
                     "deckz/label/16", "deckz/label/15"}) {
    e.topic = topic;
    e.topic_len = strlen(topic);
    mqtt_event(nullptr, nullptr, MQTT_EVENT_DATA, &e);
  }
  Label label{};
  assert(read_label(label) && label.key == 14 && std::string_view(label.text) == "TEST");
  assert(!read_label(label));
}
void check_local_actions(int presses, int webhooks) {
  host::run("deck_http");
  assert(static_cast<int>(messages.size()) == presses * 2);
  for (size_t i = 0; i < messages.size(); i += 2) {
    assert(messages[i] == "deckz/key/1 DOWN" && messages[i + 1] == "deckz/key/1 UP");
  }
  assert(requests == webhooks);
  if (requests) {
    assert(post_url == "http://button.example.test/action");
    assert(body == R"({"key":1,"pressed":true})");
  }
}
