#pragma once
// Run one firmware worker until it would block. The test drives time,
// task ordering and failure injection, with no background threads.
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

using TickType_t = uint32_t;
using esp_err_t = int;
inline const char* esp_err_to_name(int) { return "test error"; }
using TaskHandle_t = void*;
using SemaphoreHandle_t = bool*;
using esp_event_base_t = const char*;
constexpr int ESP_OK = 0, ESP_ERR_NO_MEM = -1, pdPASS = 1, pdTRUE = 1;
constexpr int MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2, MALLOC_CAP_INTERNAL = 4;
constexpr TickType_t portMAX_DELAY = UINT32_MAX;
struct Queue {
  size_t depth = 0, width = 0;
  std::deque<std::vector<uint8_t>> items;
};
using QueueHandle_t = Queue*;

namespace host {
inline int64_t now = 1000000;
inline std::string fail;
inline int resources = 0;
inline std::vector<std::string> log;
struct Idle {};
struct Task {
  void (*entry)(void*) = nullptr;
  void* arg = nullptr;
  bool released = false;
};
inline std::map<std::string, Task> tasks;
inline bool entering;
inline void run(const char* name) {
  auto task = tasks.at(name);
  assert(task.released);
  entering = true;
  try {
    task.entry(task.arg);
    assert(false && "worker returned unexpectedly");
  } catch (const Idle&) {
    return;  // A blocking wait gives control back to the test scheduler.
  }
}
}  // namespace host

template<class... Args>
void log_event(const char*, const char* message, Args...) { host::log.emplace_back(message); }
#define ESP_LOGE log_event
#define ESP_LOGI log_event
#define ESP_LOGW log_event
#define ESP_ERROR_CHECK(call) assert((call) == ESP_OK)
inline int64_t esp_timer_get_time() { return host::now; }
inline uint32_t millis() { return host::now / 1000; }
inline TickType_t pdMS_TO_TICKS(unsigned ms) { return ms; }
inline TickType_t xTaskGetTickCount() { return millis(); }
inline void vTaskDelay(TickType_t ticks) { host::now += ticks * 1000; }
inline void taskYIELD() {}
inline TaskHandle_t xTaskGetCurrentTaskHandle() { return &host::now; }
inline void xTaskNotifyGive(TaskHandle_t handle) {
  if (handle != xTaskGetCurrentTaskHandle()) static_cast<host::Task*>(handle)->released = true;
}
inline void vTaskDelete(TaskHandle_t handle) {
  for (auto it = host::tasks.begin(); it != host::tasks.end(); ++it) {
    if (&it->second != handle) continue;
    assert(!it->second.released);
    host::tasks.erase(it);
    return;
  }
  assert(false && "unknown task");
}
inline int uxTaskGetStackHighWaterMark(TaskHandle_t) { return 64; }
inline void ulTaskNotifyTake(int, TickType_t) {
  if (!host::entering) throw host::Idle{};
  host::entering = false;
}
inline int xTaskCreate(void (*entry)(void*), const char* name, int, void* arg, int, TaskHandle_t* task) {
  if (host::fail == name) return 0;
  auto& slot = host::tasks[name];
  slot = {entry, arg};
  if (task) *task = &slot;
  return pdPASS;
}
inline QueueHandle_t xQueueCreate(size_t count, size_t width) {
  if (host::fail == "queue" || host::fail == "queue" + std::to_string(count)) return nullptr;
  ++host::resources;
  return new Queue{count, width, {}};
}
inline void vQueueDelete(QueueHandle_t q) { delete q; --host::resources; }
inline void xQueueReset(QueueHandle_t q) { q->items.clear(); }
inline bool xQueueSend(QueueHandle_t q, const void* src, TickType_t) {
  if (q->items.size() >= q->depth) return false;
  auto* bytes = static_cast<const uint8_t*>(src);
  q->items.emplace_back(bytes, bytes + q->width);
  return true;
}
inline bool xQueueReceive(QueueHandle_t q, void* dst, TickType_t timeout) {
  if (q->items.empty() && timeout == portMAX_DELAY) throw host::Idle{};
  if (q->items.empty()) return false;
  memcpy(dst, q->items.front().data(), q->width);
  q->items.pop_front();
  return true;
}
inline SemaphoreHandle_t xSemaphoreCreateMutex() {
  if (host::fail == "mutex") return nullptr;
  ++host::resources;
  return new bool(false);
}
inline void vSemaphoreDelete(SemaphoreHandle_t m) { delete m; --host::resources; }
inline bool xSemaphoreTake(SemaphoreHandle_t m, TickType_t wait) {
  if (*m && !wait) return false;
  assert(!*m);
  *m = true;
  return true;
}
inline void xSemaphoreGive(SemaphoreHandle_t m) { assert(*m); *m = false; }
inline void* heap_caps_malloc(size_t size, int) {
  if (host::fail == "heap") return nullptr;
  ++host::resources;
  return std::malloc(size);
}
inline void* heap_caps_calloc(size_t count, size_t size, int caps) {
  if (host::fail == "pool") return nullptr;
  auto* p = heap_caps_malloc(count * size, caps);
  if (p) memset(p, 0, count * size);
  return p;
}
inline void* heap_caps_aligned_alloc(size_t alignment, size_t size, int caps) {
  auto* p = heap_caps_malloc(size, caps);
  assert(reinterpret_cast<uintptr_t>(p) % alignment == 0);
  return p;
}
inline void heap_caps_free(void* p) { if (p) --host::resources; std::free(p); }
inline unsigned heap_caps_get_minimum_free_size(int) { return 1024; }
constexpr auto ESP_MAC_WIFI_STA = 0;
inline int esp_read_mac(uint8_t*, int) { return host::fail == "mac" ? -1 : ESP_OK; }
namespace esphome {
struct Component {
  virtual void setup() = 0;
  virtual void loop() = 0;
  bool failed = false;
  void mark_failed() { failed = true; }
};
namespace network {
inline bool is_connected() { return true; }
}
}  // namespace esphome
