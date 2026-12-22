#pragma once
#include "platform.h"

constexpr int WEBSOCKET_EVENT_ANY = -1, WEBSOCKET_EVENT_DATA = 1, WEBSOCKET_EVENT_ERROR = 2,
              WEBSOCKET_EVENT_DISCONNECTED = 3, WEBSOCKET_EVENT_CLOSED = 4;
struct esp_websocket_client_config_t {
  const char* uri;
  bool disable_auto_reconnect;
  int network_timeout_ms, buffer_size, task_stack;
};
struct esp_websocket_event_data_t { int op_code, data_len; const char* data_ptr; };
using esp_websocket_client_handle_t = void*;
using Callback = void (*)(void*, esp_event_base_t, int32_t, void*);

namespace host {
inline std::string sent;
inline Callback event;
inline void* client;
inline void feed(const std::string& data, int opcode = 1) {
  esp_websocket_event_data_t chunk{opcode, static_cast<int>(data.size()), data.data()};
  event(client, nullptr, WEBSOCKET_EVENT_DATA, &chunk);
}
}  // namespace host

inline void* esp_websocket_client_init(const esp_websocket_client_config_t* cfg) {
  assert(std::string(cfg->uri).find("ws://") == 0 && cfg->disable_auto_reconnect);
  assert(cfg->network_timeout_ms > 0 && cfg->buffer_size > 0 && cfg->task_stack > 0);
  if (host::fail == "init") return nullptr;
  return &host::sent;
}
inline int esp_websocket_register_events(void*, int, Callback cb, void* arg) {
  if (host::fail == "register") return -1;
  host::event = cb;
  host::client = arg;
  return ESP_OK;
}
inline int esp_websocket_client_start(void*) { return host::fail == "start" ? -1 : ESP_OK; }
inline bool esp_websocket_client_is_connected(void*) { return host::fail != "offline"; }
inline int esp_websocket_client_send_text(void*, const char* data, int length, int) {
  host::sent.append(data, length);
  return host::fail == "partial" ? length - 1 : length;
}
inline void esp_websocket_client_destroy(void*) { host::client = nullptr; }
