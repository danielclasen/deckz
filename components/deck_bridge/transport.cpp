#include "transport.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <unistd.h>

namespace esphome::deck_bridge {
void Transport::event(void* arg, esp_event_base_t, int32_t event_id, void* payload) {
  auto& self = *static_cast<Transport*>(arg);
  if (event_id == WEBSOCKET_EVENT_ERROR || event_id == WEBSOCKET_EVENT_DISCONNECTED ||
      event_id == WEBSOCKET_EVENT_CLOSED) self.failed_ = true;
  if (event_id != WEBSOCKET_EVENT_DATA || self.failed_) return;
  const auto* p = static_cast<const esp_websocket_event_data_t*>(payload);
  if (p->op_code > 2 || p->data_len <= 0) return;  // ignore control frames
  const unsigned length = p->data_len, tail = self.used_.load(), offset = tail % CAPACITY;
  if (length > CAPACITY - (tail - self.read_.load())) {
    self.failed_ = true;  // never resume a stream after losing framing
    return;
  }
  auto first = std::min(length, CAPACITY - offset);
  memcpy(self.data_ + offset, p->data_ptr, first);
  memcpy(self.data_, p->data_ptr + first, length - first);
  self.used_ = tail + length;
}

bool Transport::open(const deckwire::Endpoint& ep) {
  if (ep.websocket) {
    if (!data_) data_ = static_cast<char*>(heap_caps_malloc(CAPACITY, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!data_) {
      ESP_LOGW("deck.net", "Cannot allocate WebSocket receive buffer");
      return false;
    }
    used_ = 0;
    read_ = 0;
    failed_ = false;
    esp_websocket_client_config_t config{};
    std::string uri = "ws://" + ep.hostname + ":" + ep.port + ep.path;
    config.uri = uri.c_str();
    config.disable_auto_reconnect = true;
    config.network_timeout_ms = 2500;
    config.buffer_size = 4096;
    config.task_stack = 5120;
    ws_ = esp_websocket_client_init(&config);
    if (!ws_) {
      ESP_LOGW("deck.net", "Cannot initialize WebSocket client");
      return false;
    }
    const char* step = "event registration";
    auto result = esp_websocket_register_events(ws_, WEBSOCKET_EVENT_ANY, event, this);
    if (result == ESP_OK) {
      step = "start";
      result = esp_websocket_client_start(ws_);
    }
    if (result != ESP_OK) {
      ESP_LOGW("deck.net", "WebSocket %s failed: %s", step, esp_err_to_name(result));
      close();
      return false;
    }
    return true;
  }

  addrinfo hint{}, *list = nullptr;
  hint.ai_family = AF_INET;
  hint.ai_socktype = SOCK_STREAM;
  const int result = getaddrinfo(ep.hostname.c_str(), ep.port.c_str(), &hint, &list);
  if (result != 0) {
    ESP_LOGW("deck.net", "TCP name resolution failed (%d)", result);
    return false;
  }
  auto fail = [&](const char* operation) {
    int error = errno;
    close();
    ESP_LOGW("deck.net", "TCP %s failed (errno %d)", operation, error);
  };
  socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (socket_ < 0) fail("socket");
  else {
    timeval timeout = {1, 0};
    int on = 1;
    if (setsockopt(socket_, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) < 0) fail("SO_SNDTIMEO");
    else if (setsockopt(socket_, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on) < 0) fail("TCP_NODELAY");
    else if (connect(socket_, list->ai_addr, list->ai_addrlen) < 0) fail("connect");
  }
  freeaddrinfo(list);
  return active();
}

void Transport::close() {
  if (socket_ >= 0) ::close(socket_);
  socket_ = -1;
  if (ws_) esp_websocket_client_destroy(ws_);
  ws_ = nullptr;
}

int Transport::read(char* buffer, size_t capacity) {
  if (ws_) {
    if (failed_) return -1;
    unsigned start = read_.load(), offset = start % CAPACITY;
    size_t n = std::min<size_t>(capacity, std::min(used_.load() - start, CAPACITY - offset));
    if (n) {
      memcpy(buffer, data_ + offset, n);
      read_ = start + n;
    }
    return n;
  }
  const int n = recv(socket_, buffer, capacity, MSG_DONTWAIT);
  if (n > 0) return n;
  if (n == 0) {
    ESP_LOGI("deck.net", "TCP peer closed connection");
    return -1;
  }
  const int error = errno;
  if (error == EAGAIN || error == EWOULDBLOCK || error == EINTR) return 0;
  ESP_LOGW("deck.net", "TCP receive failed (errno %d)", error);
  return -1;
}

bool Transport::write(const std::string& data) {
  if (ws_) return ready() && esp_websocket_client_send_text(ws_, data.data(), data.size(),
                                                             pdMS_TO_TICKS(500)) == (int)data.size();
  for (size_t offset = 0; offset < data.size();) {
    int sent = send(socket_, data.data() + offset, data.size() - offset, 0);
    if (sent < 0) {
      const int error = errno;
      if (error == EINTR) continue;
      ESP_LOGW("deck.net", "TCP send failed (errno %d)", error);
      return false;
    }
    if (sent == 0) {
      ESP_LOGW("deck.net", "TCP send returned zero bytes");
      return false;
    }
    offset += sent;
  }
  return true;
}
}  // namespace esphome::deck_bridge
