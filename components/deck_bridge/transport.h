#pragma once
#include "capabilities.h"
#include "esp_websocket_client.h"
#include <atomic>

namespace esphome::deck_bridge {
// One transport per session. Only the network worker touches the protocol.
// WebSocket callbacks supply a bounded stream of bytes, including fragments.
class Transport {
 public:
  bool open(const deckwire::Endpoint& endpoint);
  void close();
  bool active() const { return socket_ >= 0 || ws_; }
  bool ready() const { return socket_ >= 0 || (ws_ && esp_websocket_client_is_connected(ws_)); }
  bool write(const std::string& data);
  // Both transports read without waiting. A positive count is bytes copied,
  // zero means try again later, and a negative result ends this session.
  int read(char* buffer, size_t capacity);

 private:
  static void event(void* arg, esp_event_base_t, int32_t event_id, void* data);
  int socket_ = -1;
  esp_websocket_client_handle_t ws_ = nullptr;
  static constexpr unsigned CAPACITY = 128 * 1024;
  char* data_ = nullptr;
  std::atomic<unsigned> used_{0}, read_{0};
  std::atomic<bool> failed_{false};
};
}  // namespace esphome::deck_bridge
